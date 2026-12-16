#include "updater.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QRegularExpression>
#include <qt_windows.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkReply>
#include <QProcess>
#include <QProgressDialog>
#include <QTemporaryFile>
#include <QTimer>
#include <QUuid>

namespace {
const QString repo = "AutumnZeroTwo/DGLabVrcOsc";
const QString releases = "https://github.com/" + repo + "/releases";
const QString api = "https://api.github.com/repos/" + repo + "/releases/latest";
constexpr qint64 maxBinary = 64 * 1024 * 1024;
QString backup;

QVersionNumber version(QString tag) {
  static const QRegularExpression pattern(
      R"(^v?([0-9]{1,6}(?:\.[0-9]{1,6}){1,3})(?:-release)?$)");
  return QVersionNumber::fromString(pattern.match(tag).captured(1)).normalized();
}

QNetworkRequest request(const QUrl &url) {
  QNetworkRequest r(url);
  r.setRawHeader("User-Agent", "DGLabVrcOsc/" DGLAB_VERSION);
  r.setTransferTimeout(20000);
  r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                 QNetworkRequest::NoLessSafeRedirectPolicy);
  return r;
}

// Same-directory renames only. Do not fall back to copying over a live EXE.
bool moveFile(const QString &from, const QString &to) {
  return MoveFileW(reinterpret_cast<LPCWSTR>(from.utf16()),
                   reinterpret_cast<LPCWSTR>(to.utf16()));
}

bool validBinary(const QByteArray &bytes, qint64 size, const QByteArray &digest) {
  return bytes.size() == size && bytes.startsWith("MZ") &&
         QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() == digest;
}

bool install(const QByteArray &bytes) {
  const auto exe = QCoreApplication::applicationFilePath();
  QTemporaryFile file(exe + ".XXXXXX");
  if (!file.open() || file.write(bytes) != bytes.size() || !file.flush())
    return false;
  file.close();
  const auto old = exe + "." + QUuid::createUuid().toString(QUuid::Id128) + ".bak";
  if (!moveFile(exe, old))
    return false;
  if (!file.rename(exe)) {
    moveFile(old, exe);
    return false;
  }
  file.setAutoRemove(false);
  backup = old;
  return true;
}
} // namespace

Updater::Updater(QWidget *parent) : QObject(parent), window(parent) {
  // Windows may keep the previous executable locked until its process exits.
  const auto cleanup = QCoreApplication::arguments().value(1);
  if (QRegularExpression("^--updated=[0-9a-f]{32}$").match(cleanup).hasMatch()) {
    const auto old = QCoreApplication::applicationFilePath() + "." +
                     cleanup.mid(10) + ".bak";
    QTimer::singleShot(3000, this, [old] { QFile::remove(old); });
  }
  QTimer::singleShot(4000, this, [this] { check(false); });
  auto timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, [this] { check(false); });
  timer->start(24 * 60 * 60 * 1000);
}

QString Updater::text(QString key) const {
  return translate("main.update." + key);
}

void Updater::failure() {
  busy = false;
  if (QMessageBox::warning(window, text("title"), text("failed"),
                           QMessageBox::Yes | QMessageBox::No,
                           QMessageBox::No) == QMessageBox::Yes)
    QDesktopServices::openUrl(QUrl(releases));
}

void Updater::check(bool manual) {
  if (busy) {
    if (manual)
      QMessageBox::information(window, text("title"), text("busy"));
    return;
  }
  busy = true;
  auto reply = network.get(request(QUrl(api)));
  connect(reply, &QNetworkReply::readyRead, this, [reply] {
    if (reply->bytesAvailable() > 1024 * 1024)
      reply->abort();
  });
  connect(reply, &QNetworkReply::finished, this, [this, reply, manual] {
    reply->deleteLater();
    busy = false;
    auto release = QJsonDocument::fromJson(reply->readAll()).object();
    const auto latest = version(release["tag_name"].toString());
    if (reply->error() || latest.isNull() || release["draft"].toBool(true) ||
        release["prerelease"].toBool(true)) {
      if (manual)
        failure();
      return;
    }
    if (latest <= version(DGLAB_VERSION)) {
      if (manual)
        QMessageBox::information(window, text("title"), text("latest"));
      return;
    }
    pending = release;
    showPending();
  });
}

void Updater::showPending() {
  if (busy || pending.isEmpty() || !window->isVisible() || window->isMinimized())
    return;
  const auto release = pending;
  pending = {};
  busy = true;
  offer(release);
}

void Updater::offer(const QJsonObject &release) {
  const QString tag = release["tag_name"].toString();
  const QString name = "DGLabVrcOsc-Qt" QT_VERSION_STR "-Windows-x64.exe";
  const QString url = releases + "/download/" + tag + "/" + name;
  for (const auto &entry : release["assets"].toArray()) {
    const auto asset = entry.toObject();
    const auto digest = asset["digest"].toString();
    const auto size = asset["size"].toInteger();
    if (asset["name"] != name || asset["browser_download_url"] != url ||
        size <= 0 || size > maxBinary ||
        !QRegularExpression("^sha256:[0-9a-f]{64}$").match(digest).hasMatch())
      continue;
    if (QMessageBox::question(window, text("title"),
                              text("offer").arg(DGLAB_VERSION, tag),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) == QMessageBox::Yes) {
      download(QUrl(url), digest.mid(7).toLatin1(), size);
      return;
    }
    busy = false;
    return;
  }
  if (QMessageBox::question(window, text("title"), text("manual").arg(tag),
                            QMessageBox::Yes | QMessageBox::No,
                            QMessageBox::No) == QMessageBox::Yes)
    QDesktopServices::openUrl(QUrl(releases + "/tag/" + tag));
  busy = false;
}

void Updater::download(QUrl url, QByteArray digest, qint64 size) {
  auto progress = new QProgressDialog(text("download"), text("cancel"), 0,
                                      int(size), window);
  progress->setWindowTitle(text("title"));
  progress->setWindowModality(Qt::WindowModal);
  progress->setAutoClose(false);
  progress->setAutoReset(false);
  progress->show();
  auto reply = network.get(request(url));
  connect(progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
  connect(reply, &QNetworkReply::readyRead, this, [reply, progress, size] {
    const auto received = reply->bytesAvailable();
    if (received > size)
      reply->abort();
    else
      progress->setValue(int(received));
  });
  connect(reply, &QNetworkReply::finished, this, [=] {
    progress->deleteLater();
    reply->deleteLater();
    if (progress->wasCanceled()) {
      busy = false;
      return;
    }
    const auto bytes = reply->readAll();
    if (reply->error() || !validBinary(bytes, size, digest) ||
        !install(bytes)) {
      failure();
      return;
    }
    QApplication::quit();
  });
}

// Called after the window and single-instance lock have been destroyed.
int Updater::restart() {
  if (backup.isEmpty())
    return 0;
  const auto exe = QCoreApplication::applicationFilePath();
  const QString token = backup.section('.', -2, -2);
  if (QProcess::startDetached(exe, {"--updated=" + token},
                              QCoreApplication::applicationDirPath())) {
    QFile::remove(backup);
    return 0;
  }
  if (QFile::remove(exe))
    QFile::rename(backup, exe);
  QMessageBox::critical(nullptr, "DGLabVrcOsc",
                        "Restart failed. Please reopen DGLabVrcOsc.\n" + exe);
  return 1;
}
