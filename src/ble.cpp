#include "ble.h"
static QBluetoothUuid uuid16(quint16 n) { return QBluetoothUuid(n); }
QByteArray V3Frames::config() const {
  QByteArray b = QByteArray::fromHex("bf0000a0a03232");
  for (int c : {0, 1})
    b[1 + c] = char(qBound(0, limit[c], 200));
  return b;
}
QByteArray V3Frames::zero() {
  return QByteArray::fromHex("b00f00000a0a0a0a000000000a0a0a0a00000000");
}
void V3Frames::request(int c, int v) {
  wanted[c] = qBound(0, v, limit[c]);
  dirty |= 1 << c;
}
QByteArray V3Frames::next() {
  QByteArray b = zero();
  b[1] = 0;
  int mode = 0;
  for (int c : {0, 1}) {
    if (!pending && (dirty & (1 << c))) {
      dirty &= ~(1 << c);
      if (wanted[c] != actual[c]) {
        mode |= c ? 3 : 12;
        b[2 + c] = char(wanted[c]);
      }
    }
    if (waves[c].isEmpty())
      continue;
    auto data = waves[c].at(index[c]);
    index[c] = (index[c] + 1) % waves[c].size();
    if (data.size() != 8)
      continue;
    for (int j = 0; j < 4; j++) {
      int f = quint8(data[j]), v = quint8(data[j + 4]);
      if (f < 10 || f > 240 || v > 100) {
        data[j] = 10;
        data[j + 4] = 0;
      }
    }
    b.replace(4 + 8 * c, 8, data);
  }
  if (mode) {
    pending = serial = serial % 15 + 1;
    b[1] = char((pending << 4) | mode);
  }
  return b;
}
bool V3Frames::report(const QByteArray &b) {
  if (b.size() != 4 || quint8(b[0]) != 0xb1 ||
      (b[1] && quint8(b[1]) != pending))
    return false;
  if (quint8(b[2]) > limit[0] || quint8(b[3]) > limit[1])
    return false;
  if (b[1])
    pending = 0;
  for (int i : {0, 1}) {
    int level = quint8(b[i + 2]);
    if (!b[1] && actual[i] != level)
      dirty &= ~(1 << i);
    actual[i] = level;
  }
  return true;
}
void BleLink::open(const QBluetoothDeviceInfo &device) {
  timeout.setSingleShot(true);
  connect(&timeout, &QTimer::timeout, this, [this] { fail({stage, "timeout"}); });
  timeout.start(20000);
  ticker.setTimerType(Qt::PreciseTimer);
  connect(&ticker, &QTimer::timeout, this, &BleLink::tick);
  controller = QLowEnergyController::createCentral(device, this);
  auto ctl = controller;
  connect(ctl, &QLowEnergyController::errorOccurred, this,
          [this, ctl](auto e) {
            fail(BleDiagnostic::connection(stage, e, ctl->errorString()));
          });
  connect(ctl, &QLowEnergyController::disconnected, this,
          [this] { fail({stage, "disconnected"}); });
  connect(ctl, &QLowEnergyController::connected, this, [this, ctl] {
    stage = "discovery";
    ctl->discoverServices();
  });
  connect(ctl, &QLowEnergyController::discoveryFinished, this, [this, ctl] {
    service = ctl->createServiceObject(uuid16(0x180c), this);
    if (!service) {
      fail({stage, "model", "180C"});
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
void BleLink::subscribe() {
  stage = "subscribe";
  tx = service->characteristic(uuid16(0x150a));
  rx = service->characteristic(uuid16(0x150b));
  auto cccd = rx.clientCharacteristicConfiguration();
  if (!tx.isValid() || !rx.isValid() || !cccd.isValid() ||
      !(rx.properties() & QLowEnergyCharacteristic::Notify)) {
    fail({stage, "model", "150A/150B"});
    return;
  }
  if (tx.properties() & QLowEnergyCharacteristic::Write)
    writeMode = QLowEnergyService::WriteWithResponse;
  else if (tx.properties() & QLowEnergyCharacteristic::WriteNoResponse)
    writeMode = QLowEnergyService::WriteWithoutResponse;
  else {
    fail({stage, "readOnly", "150A"});
    return;
  }
  connect(service, &QLowEnergyService::descriptorWritten, this,
          [this, cccd](auto desc, QByteArray value) {
            if (desc != cccd)
              return;
            if (value != QLowEnergyCharacteristic::CCCDEnableNotification) {
              fail({stage, "subscribeFailed"});
              return;
            }
            stage = "initializing";
            write(frames.config());
            if (writeMode == QLowEnergyService::WriteWithoutResponse)
              QTimer::singleShot(150, this, [this] {
                if (controller)
                  initialize();
              });
          });
  connect(service, &QLowEnergyService::characteristicWritten, this,
          [this](auto ch, QByteArray b) {
            if (ch != tx || b.isEmpty())
              return;
            writing = false;
            if (quint8(b[0]) == 0xbf)
              initialize();
            else if (!initialized) {
              initialized = true;
              stage = "transfer";
              timeout.stop();
              ticker.start(100);
              online();
            }
          });
  connect(service, &QLowEnergyService::characteristicChanged, this,
          [this](auto ch, QByteArray b) {
            if (ch != rx || b.size() != 4 || quint8(b[0]) != 0xb1)
              return;
            if (quint8(b[2]) > frames.limit[0] ||
                quint8(b[3]) > frames.limit[1]) {
              fail({stage, "limitExceeded"});
              return;
            }
            if (initialized && frames.report(b)) {
              if (!frames.pending)
                timeout.stop();
              updated();
            }
          });
  service->writeDescriptor(cccd,
                           QLowEnergyCharacteristic::CCCDEnableNotification);
}
void BleLink::initialize() {
  write(V3Frames::zero());
  if (!controller)
    return;
  if (writeMode == QLowEnergyService::WriteWithoutResponse) {
    initialized = true;
    stage = "transfer";
    timeout.stop();
    ticker.start(100);
    online();
  }
  auto bat = controller->createServiceObject(uuid16(0x180a), this);
  if (!bat)
    return;
  auto read = [bat] {
    auto ch = bat->characteristic(uuid16(0x1500));
    if (ch.isValid() && (ch.properties() & QLowEnergyCharacteristic::Read))
      bat->readCharacteristic(ch);
  };
  connect(bat, &QLowEnergyService::characteristicRead, this,
          [this](auto ch, QByteArray b) {
            if (ch.uuid() == uuid16(0x1500) && b.size() == 1 &&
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
void BleLink::write(const QByteArray &b) {
  writing = writeMode == QLowEnergyService::WriteWithResponse;
  service->writeCharacteristic(tx, b, writeMode);
}
void BleLink::tick() {
  if (!initialized || !controller)
    return;
  if (writing) {
    if (!timeout.isActive())
      timeout.start(1200);
    return;
  }
  if (!frames.pending)
    timeout.stop();
  auto b = frames.next();
  if (frames.pending && !timeout.isActive())
    timeout.start(1200);
  write(b);
}
void BleLink::stop() {
  ticker.stop();
  timeout.stop();

  auto ctl = std::exchange(controller, nullptr);
  if (!ctl)
    return;
  ctl->disconnect(this);
  for (auto svc : findChildren<QLowEnergyService *>())
    svc->disconnect(this);
  if (initialized && service &&
      service->state() == QLowEnergyService::RemoteServiceDiscovered)
    write(V3Frames::zero());
  ctl->disconnectFromDevice();
}
void BleLink::fail(BleDiagnostic reason) {
  if (controller)
    failed(reason);
}
