#pragma once
#include "bluetooth/blediagnostic.h"
#include "pulsetray.h"
#include <QtBluetooth/QBluetoothDeviceInfo>
#include <QtBluetooth/QLowEnergyController>
#include <QtBluetooth/QLowEnergyService>

class HeartChart final : public QWidget {
  QElapsedTimer clock;

public:
  QList<QPointF> samples;
  QString past, now;
  HeartChart() {
    clock.start();
    setMinimumHeight(145);
  }
  double seconds() const { return clock.elapsed() / 1000.; }
  void prune(double at);
  void paintEvent(QPaintEvent *) override;
};

// Only fresh notifications produce BPM events. -1 means the reading expired.
class HeartPage final : public QWidget {
  QJsonObject words;
  BleDiagnostic lastFailure;
  QLabel *diagnostic = new QLabel;
  QString stage;
  QString state = "idle", lastTime;
  QLabel *header = new QLabel, *hint = new QLabel, *unit = new QLabel,
         *trend = new QLabel;
  QTimer watchdog, retry, refresh;
  QLowEnergyController *controller = nullptr;
  QLowEnergyService *service = nullptr;
  std::unique_ptr<PulseTray> tray;
  void closeLink();
  void connectDevice(QBluetoothDeviceInfo device);
  void subscribe();
  void display(QString text);
  void setState(QString key);
  QString t(const QString &key) const { return words.value(key).toString(); }

public:
  QCheckBox *automatic = new QCheckBox, *overlay = new QCheckBox;
  QComboBox *devices = new QComboBox;
  QPushButton *button = new QPushButton;
  QLabel *status = new QLabel, *value = new QLabel("—");
  HeartChart *chart = new HeartChart;
  QString target;
  bool active = false, waiting = false;
  std::function<void()> requestScan;
  std::function<void(int)> reading;
  QCheckBox *oscEnabled = new QCheckBox, *chatEnabled = new QCheckBox;
  QLineEdit *oscName = new QLineEdit;
  QLabel *oscHint = new QLabel;
  static QString address(QString name);
  void showAddress();
  HeartPage(QWidget *window, std::function<void()> restore,
            const QJsonObject &styles);
  ~HeartPage() override { stop(); }
  bool trayAvailable() const { return tray->available(); }
  void translate(const QJsonObject &dict);
  void start();
  void scan();
  void scanned(const QList<QBluetoothDeviceInfo> &found);
  void failure(BleDiagnostic issue);
  void stop();
  void measurement(const QByteArray &data);
  static int decode(const QByteArray &data);
};
