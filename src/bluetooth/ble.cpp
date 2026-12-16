#include "ble.h"

void BleLink::open(const QBluetoothDeviceInfo &device) {
  if (model == CoyoteModel::Unknown || identifyCoyote(device.name()) != model) {
    failed({stage, "model"});
    return;
  }
  limitGuard.setSingleShot(true);
  connect(&limitGuard, &QTimer::timeout, this, [this] {
    fail({stage, "timeout"});
  });
  writeGuard.setSingleShot(true);
  connect(&writeGuard, &QTimer::timeout, this, [this] {
    fail({stage, "timeout"});
  });
  timeout.setSingleShot(true);
  connect(&timeout, &QTimer::timeout, this, [this] {
    fail({stage, "timeout"});
  });
  timeout.start(20000);
  ticker.setTimerType(Qt::PreciseTimer);
  connect(&ticker, &QTimer::timeout, this, &BleLink::tick);
  controller = QLowEnergyController::createCentral(device, this);
  auto ctl = controller;
  connect(ctl, &QLowEnergyController::errorOccurred, this, [this, ctl](auto e) {
    fail(BleDiagnostic::connection(stage, e, ctl->errorString()));
  });
  connect(ctl, &QLowEnergyController::disconnected, this, [this] {
    fail({stage, "disconnected"});
  });
  connect(ctl, &QLowEnergyController::connected, this, [this, ctl] {
    stage = "discovery";
    ctl->discoverServices();
  });
  connect(ctl, &QLowEnergyController::discoveryFinished, this, [this, ctl] {
    service = ctl->createServiceObject(uuid(legacy() ? 0x180b : 0x180c), this);
    if (!service) {
      fail({stage, "model", legacy() ? "180B" : "180C"});
      return;
    }
    connect(service, &QLowEnergyService::errorOccurred, this,
            [this](auto e) { fail(BleDiagnostic::service(stage, e)); });
    connect(service, &QLowEnergyService::stateChanged, this,
            [this](auto state) {
              if (state == QLowEnergyService::RemoteServiceDiscovered)
                subscribe();
            });
    if (service->state() == QLowEnergyService::RemoteServiceDiscovered)
      subscribe();
    else
      service->discoverDetails(QLowEnergyService::SkipValueDiscovery);
  });
  ctl->connectToDevice();
}
void BleLink::setupBattery() {
  auto bat = controller->createServiceObject(uuid(0x180a), this);
  if (!bat)
    return;
  auto read = [this, bat] {
    auto ch = bat->characteristic(uuid(0x1500));
    if (ch.isValid() && (ch.properties() & QLowEnergyCharacteristic::Read))
      bat->readCharacteristic(ch);
  };
  connect(bat, &QLowEnergyService::characteristicRead, this,
          [this](auto ch, QByteArray b) {
            if (ch.uuid() == uuid(0x1500) && b.size() == 1 &&
                quint8(b[0]) <= 100)
              battery(quint8(b[0]));
          });
  connect(bat, &QLowEnergyService::stateChanged, this, [read](auto s) {
    if (s == QLowEnergyService::RemoteServiceDiscovered)
      read();
  });
  if (bat->state() == QLowEnergyService::RemoteServiceDiscovered)
    read();
  else
    bat->discoverDetails(QLowEnergyService::SkipValueDiscovery);
  auto timer = new QTimer(bat);
  connect(timer, &QTimer::timeout, bat, read);
  timer->start(30000);
}

using Characteristic = QLowEnergyCharacteristic;
using Service = QLowEnergyService;

void BleLink::subscribe() {
  if (stage != "discovery")
    return;
  stage = "subscribe";
  tx = service->characteristic(uuid(legacy() ? 0x1504 : 0x150a));
  rx = legacy() ? tx : service->characteristic(uuid(0x150b));
  auto cccd = rx.clientCharacteristicConfiguration();
  if (!tx.isValid() || !rx.isValid() || !cccd.isValid() ||
      !(rx.properties() & Characteristic::Notify)) {
    fail({stage, "model", legacy() ? "1504" : "150A/150B"});
    return;
  }
  if (legacy()) {
    // V2 protocol table labels PWM_B34 as channel A, PWM_A34 as B.
    pulse[0] = service->characteristic(uuid(0x1506));
    pulse[1] = service->characteristic(uuid(0x1505));
    if (!(tx.properties() & Characteristic::Read) ||
        !(tx.properties() & Characteristic::Write) ||
        !(pulse[0].properties() & Characteristic::Write) ||
        !(pulse[1].properties() & Characteristic::Write)) {
      fail({stage, "model", "1504/1505/1506"});
      return;
    }
  } else if (!(tx.properties() & Characteristic::Write)) {
    if (!(tx.properties() & Characteristic::WriteNoResponse)) {
      fail({stage, "readOnly", "150A"});
      return;
    }
    writeMode = Service::WriteWithoutResponse;
  }
  connect(service, &Service::descriptorWritten, this,
          [this, cccd](auto desc, QByteArray value) {
            if (desc != cccd || stage != "subscribe")
              return;
            if (value != Characteristic::CCCDEnableNotification) {
              fail({stage, "subscribeFailed"});
              return;
            }
            stage = "initializing";
            if (legacy()) {
              initialize();
              return;
            }
            send(tx, v3.config());
            if (writeMode == Service::WriteWithoutResponse)
              QTimer::singleShot(150, this, &BleLink::initialize);
          });
  connect(service, &Service::characteristicWritten, this,
          [this](auto ch, const QByteArray &bytes) {
            if (!controller || !writing)
              return;
            if (--writing == 0)
              writeGuard.stop();
            if (ch != tx)
              return;
            if (legacy() && reading) {
              service->readCharacteristic(rx);
            } else if (!legacy() && bytes.startsWith(char(0xbf))) {
              if (!initialized)
                initialize();
              else if (!limitPending)
                updated();
            }
          });
  connect(service, &Service::characteristicChanged, this,
          [this](auto ch, const QByteArray &bytes) {
            if (ch == rx)
              receive(bytes, false);
          });
  connect(service, &Service::characteristicRead, this,
          [this](auto ch, const QByteArray &bytes) {
            if (legacy() && reading && ch == rx)
              receive(bytes, true);
          });
  service->writeDescriptor(cccd, Characteristic::CCCDEnableNotification);
}

void BleLink::send(const Characteristic &ch, const QByteArray &bytes) {
  if (!controller)
    return;
  if (writeMode == Service::WriteWithResponse && ++writing == 1)
    writeGuard.start(1200);
  service->writeCharacteristic(ch, bytes, writeMode);
}

void BleLink::sendLegacyLevels(const QByteArray &bytes) {
  reading = true;
  timeout.start(1200);
  send(tx, bytes);
}

void BleLink::initialize() {
  if (!controller || resetting || initialized)
    return;
  resetting = true;
  if (legacy())
    sendLegacyLevels(V2Frames::zero());
  else
    send(tx, v3.reset());
}

void BleLink::receive(const QByteArray &bytes, bool readBack) {
  if (!controller || (!resetting && !initialized))
    return;
  if (legacy()) {
    if (!v2.report(bytes)) {
      fail({stage, bytes.size() == 3 ? "limitExceeded" : "serviceFailed"});
      return;
    }
    if (readBack) {
      reading = false;
      timeout.stop();
    } else if (resetting) {
      return;
    }
  } else {
    if (bytes.size() != 4 || quint8(bytes[0]) != 0xb1)
      return;
    if (quint8(bytes[2]) > v3.limit[0] || quint8(bytes[3]) > v3.limit[1]) {
      fail({stage, "limitExceeded"});
      return;
    }
    if (!v3.report(bytes))
      return;
    if (!v3.pending)
      timeout.stop();
    else if (resetting)
      return;
  }
  if ((legacy() && readBack) || (!legacy() && bytes[1])) {
    if (frames().zeroMismatch()) {
      fail({stage, "zeroFailed"});
      return;
    }
    frames().zeroMask = 0;
  }
  if (resetting) {
    if (frames().actual[0] || frames().actual[1]) {
      fail({stage, "zeroFailed"});
      return;
    }
    ready();
  } else {
    updated();
    if (legacy() && readBack && controller && !limitPending) {
      for (int c : {0, 1})
        if ((v2.dirty & (1 << c)) && v2.wanted[c] == 0)
          return;
      sendLegacyPulses();
    }
  }
}

void BleLink::ready() {
  resetting = false;
  initialized = true;
  stage = "transfer";
  timeout.stop();
  ticker.start(100);
  setupBattery();
  if (controller)
    online();
}

void BleLink::sendLegacyPulses() {
  for (int c : {0, 1})
    send(pulse[c], V2Frames::wave(v2.sample(c)));
}

void BleLink::setLimits(int a, int b) {
  desiredLimit[0] = qBound(0, a, 200);
  desiredLimit[1] = qBound(0, b, 200);
  if (!limitPending)
    limitGuard.start(3000);
  limitPending = true;
}

// Never rewrite the acceptance limits while a previous strength reply is
// outstanding. A lower limit first needs a matching in-range device report.
bool BleLink::applyLimits() {
  auto &f = frames();
  bool lower = false;
  for (int c : {0, 1}) {
    const int cap = desiredLimit[c];
    if (f.dirty & (1 << c))
      f.wanted[c] = qMin(f.wanted[c], cap);
    if (f.actual[c] > cap) {
      if (!(f.dirty & (1 << c)))
        f.request(c, cap);
      lower = true;
    }
  }
  if (lower)
    return false;
  limitPending = false;
  limitGuard.stop();
  if (f.limit[0] == desiredLimit[0] && f.limit[1] == desiredLimit[1]) {
    if (controller)
      updated();
    return false;
  }
  for (int c : {0, 1})
    f.limit[c] = desiredLimit[c];
  // V2 only supports software limits. V3 BF has no protocol-level reply.
  if (!legacy())
    send(tx, v3.config());
  if (controller && (legacy() || writeMode == Service::WriteWithoutResponse))
    updated();
  return !legacy();
}

void BleLink::tick() {
  if (!initialized || !controller || writing || reading)
    return;
  if (limitPending && !v3.pending && applyLimits())
    return;
  if (legacy()) {
    const auto levels = v2.changes();
    if (!levels.isEmpty()) {
      sendLegacyLevels(levels);
      return;
    }
    sendLegacyPulses();
    return;
  }
  const auto bytes = v3.next();
  if (v3.pending && !timeout.isActive())
    timeout.start(1200);
  send(tx, bytes);
}

bool BleLink::stop() {
  limitGuard.stop();
  ticker.stop();
  timeout.stop();
  writeGuard.stop();
  auto ctl = std::exchange(controller, nullptr);
  if (!ctl)
    return true;
  ctl->disconnect(this);
  for (auto svc : findChildren<Service *>())
    svc->disconnect(this);
  bool confirmed = !initialized && !resetting;
  if (!confirmed && service &&
      service->state() == Service::RemoteServiceDiscovered &&
      ctl->state() == QLowEnergyController::DiscoveredState) {
    // No regular writes or application callbacks during the bounded shutdown.
    QEventLoop wait;
    QTimer deadline;
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, &wait, &QEventLoop::quit);
    connect(ctl, &QLowEnergyController::disconnected, &wait, &QEventLoop::quit);
    connect(service, &Service::errorOccurred, &wait, &QEventLoop::quit);
    const auto zero = legacy() ? V2Frames::zero() : v3.reset();
    bool zeroWritten = false;
    if (legacy()) {
      connect(service, &Service::characteristicWritten, &wait,
              [this, zero, &zeroWritten](auto ch, QByteArray b) {
                if (ch == tx && b == zero) {
                  zeroWritten = true;
                  service->readCharacteristic(rx);
                }
              });
      connect(service, &Service::characteristicRead, &wait,
              [&](auto ch, QByteArray b) {
                if (zeroWritten && ch == rx && b == zero) {
                  confirmed = true;
                  wait.quit();
                }
              });
    } else {
      connect(service, &Service::characteristicChanged, &wait,
              [&](auto ch, QByteArray b) {
                if (ch == rx && b.size() == 4 && quint8(b[0]) == 0xb1 &&
                    quint8(b[1]) == v3.pending && !b[2] && !b[3]) {
                  confirmed = true;
                  wait.quit();
                }
              });
    }
    deadline.start(1200);
    service->writeCharacteristic(tx, zero, writeMode);
    if (!confirmed)
      wait.exec(QEventLoop::ExcludeUserInputEvents);
  }
  ctl->disconnectFromDevice();
  return confirmed;
}

void BleLink::fail(BleDiagnostic reason) {
  if (controller)
    failed(reason);
}
