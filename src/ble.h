#pragma once
#include "blediagnostic.h"
#include <QtBluetooth/QBluetoothDeviceDiscoveryAgent>
#include <QtBluetooth/QLowEnergyController>
#include <QtBluetooth/QLowEnergyService>
#include <QtCore>

// V3 wire format. A pending update never alters the other channel's wheel.
struct V3Frames {
  int limit[2] = {}, actual[2] = {}, wanted[2] = {}, index[2] = {};
  QList<QByteArray> waves[2];
  int pending = 0, serial = 0, dirty = 0;
  QByteArray config() const;
  QByteArray next();
  void request(int channel, int level);
  bool report(const QByteArray &bytes);
  static QByteArray zero();
};
class BleLink : public QObject {
  QLowEnergyController *controller = nullptr;
  QLowEnergyService *service = nullptr;
  QLowEnergyCharacteristic tx, rx;
  QLowEnergyService::WriteMode writeMode = QLowEnergyService::WriteWithResponse;
  QTimer timeout, ticker;
  bool writing = false, initialized = false;
  QString stage = "connecting";
  void fail(BleDiagnostic reason);
  void subscribe();
  void write(const QByteArray &data);
  void tick();
  void initialize();

public:
  V3Frames frames;

  std::function<void(BleDiagnostic)> failed;
  std::function<void()> online, updated;
  std::function<void(int)> battery;
  void open(const QBluetoothDeviceInfo &device);
  void stop();
};
