#pragma once
#include "blediagnostic.h"
#include <QtBluetooth/QBluetoothDeviceDiscoveryAgent>
#include <QtBluetooth/QLowEnergyController>
#include <QtBluetooth/QLowEnergyService>
#include <QtCore>

#include "coyote.h"

class BleLink : public QObject {
  CoyoteModel model = CoyoteModel::Unknown;
  V2Frames v2;
  V3Frames v3;
  QLowEnergyCharacteristic pulse[2];
  bool legacy() const { return model == CoyoteModel::V2; }
  QBluetoothUuid uuid(quint16 id) const {
    return legacy() ? V2Frames::uuid(id) : QBluetoothUuid(id);
  }
  QLowEnergyController *controller = nullptr;
  QLowEnergyService *service = nullptr;
  QLowEnergyCharacteristic tx, rx;
  QLowEnergyService::WriteMode writeMode = QLowEnergyService::WriteWithResponse;
  QTimer timeout, ticker;
  int writing = 0;
  bool initialized = false, resetting = false, reading = false;
  QTimer writeGuard, limitGuard;
  int desiredLimit[2] = {};
  bool limitPending = false;
  bool applyLimits();
  void ready();
  void receive(const QByteArray &bytes, bool readBack);
  void send(const QLowEnergyCharacteristic &ch, const QByteArray &bytes);
  void sendLegacyLevels(const QByteArray &bytes);
  void setupBattery();
  void sendLegacyPulses();
  QString stage = "connecting";
  void fail(BleDiagnostic reason);
  void subscribe();
  void tick();
  void initialize();

public:
  explicit BleLink(CoyoteModel deviceModel) : model(deviceModel) {}
  CoyoteFrames &frames() {
    return legacy() ? static_cast<CoyoteFrames &>(v2)
                    : static_cast<CoyoteFrames &>(v3);
  }

  std::function<void(BleDiagnostic)> failed;
  std::function<void()> online, updated;
  std::function<void(int)> battery;
  void open(const QBluetoothDeviceInfo &device);
  void setLimits(int a, int b);
  bool updatingLimits() const { return limitPending; }
  bool stop();
};
