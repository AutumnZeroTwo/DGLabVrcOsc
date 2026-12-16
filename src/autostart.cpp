#include "autostart.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <qt_windows.h>
#include <shlobj.h>
#include <wrl/client.h>

namespace AutoStart {
namespace {
using Microsoft::WRL::ComPtr;

QString program() {
  return QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
}
QString detail(const QString &step, HRESULT hr) {
  wchar_t message[512] = {};
  FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                 nullptr, DWORD(hr), 0, message, 512, nullptr);
  return QString("%1 (0x%2) %3")
      .arg(step, QString::number(quint32(hr), 16),
           QString::fromWCharArray(message).trimmed());
}

struct Apartment {
  HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  ~Apartment() {
    if (SUCCEEDED(result))
      CoUninitialize();
  }
};

QString shortcutPath(QString &error) {
  PWSTR folder = nullptr;
  auto hr =
      SHGetKnownFolderPath(FOLDERID_Startup, KF_FLAG_DEFAULT, nullptr, &folder);
  if (FAILED(hr)) {
    error = detail("Startup", hr);
    CoTaskMemFree(folder);
    return {};
  }
  auto dir = QString::fromWCharArray(folder);
  CoTaskMemFree(folder);
  if (dir.isEmpty()) {
    error = "Startup directory unavailable";
    return {};
  }
  return QDir::toNativeSeparators(QDir(dir).filePath("DGLabVrcOsc.lnk"));
}

// Recognize the previous release's exact command only. Never modify BandPulse.
bool legacy(bool remove = false) {
  QSettings key(
      R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)",
      QSettings::NativeFormat);
  const QString expected = QStringLiteral("\"%1\" --tray").arg(program());
  if (key.value("DGLabVrcOsc").toString().compare(expected, Qt::CaseInsensitive) !=
      0)
    return false;
  if (remove) {
    key.remove("DGLabVrcOsc");
    key.sync();
  }
  return true;
}

enum class Link { Missing, Current, Moved, Unknown };
Link inspect(const QString &path, QString &error) {
  if (!QFileInfo::exists(path))
    return Link::Missing;
  ComPtr<IShellLinkW> link;
  ComPtr<IPersistFile> file;
  HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link));
  if (SUCCEEDED(hr))
    hr = link.As(&file);
  if (SUCCEEDED(hr))
    hr = file->Load(path.toStdWString().c_str(), STGM_READ);
  wchar_t target[32768] = {}, args[1024] = {};
  if (SUCCEEDED(hr))
    hr = link->GetPath(target, 32768, nullptr, SLGP_RAWPATH);
  if (SUCCEEDED(hr))
    hr = link->GetArguments(args, 1024);
  if (FAILED(hr)) {
    error = detail("Load shortcut", hr);
    return Link::Unknown;
  }
  const QString exe = QString::fromWCharArray(target);
  if (QString::fromWCharArray(args) == "--tray") {
    if (exe.compare(program(), Qt::CaseInsensitive) == 0)
      return Link::Current;
    if (QFileInfo(exe).fileName().compare("DGLabVrcOsc.exe", Qt::CaseInsensitive) ==
        0)
      return Link::Moved;
  }
  error = "Existing shortcut belongs to another command: " + path;
  return Link::Unknown;
}

QString createLink(const QString &path) {
  ComPtr<IShellLinkW> link;
  ComPtr<IPersistFile> file;
  HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link));
  if (SUCCEEDED(hr))
    hr = link->SetPath(program().toStdWString().c_str());
  if (SUCCEEDED(hr))
    hr = link->SetArguments(L"--tray");
  auto work = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
  if (SUCCEEDED(hr))
    hr = link->SetWorkingDirectory(work.toStdWString().c_str());
  if (SUCCEEDED(hr))
    hr = link.As(&file);
  if (SUCCEEDED(hr))
    hr = file->Save(path.toStdWString().c_str(), TRUE);
  return FAILED(hr) ? detail(path, hr) : QString();
}
} // namespace

State read() {
  Apartment apartment;
  State state;
  const auto path = shortcutPath(state.error);
  state.enabled = legacy() || (!path.isEmpty() &&
                               inspect(path, state.error) == Link::Current);
  return state;
}
State setEnabled(bool on) {
  Apartment apartment;
  QString error;
  const auto path = shortcutPath(error);
  if (path.isEmpty())
    return {legacy(), error};
  const auto kind = inspect(path, error);
  if (kind == Link::Unknown)
    return {legacy(), error};
  if (on) {
    if (!legacy() && kind != Link::Current)
      error = createLink(path);
  } else {
    if (kind == Link::Current || kind == Link::Moved) {
      QFile file(path);
      if (!file.remove())
        error = path + "\n" + file.errorString();
    }
    if (error.isEmpty())
      legacy(true);
  }
  State actual = read();
  if (!error.isEmpty())
    actual.error = error;
  if (actual.enabled != on && actual.error.isEmpty())
    actual.error = "Verification failed: " + path;
  return actual;
}
} // namespace AutoStart
