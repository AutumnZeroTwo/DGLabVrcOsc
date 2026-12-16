#include "bridge.h"
static QString uuid() {
  return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
static void packet(QWebSocket *s, QString client, QString target, QString type,
                   QString msg) {
  s->sendTextMessage(
      QString::fromUtf8(QJsonDocument(QJsonObject{{"type", type},
                                                  {"clientId", client},
                                                  {"targetId", target},
                                                  {"message", msg}})
                            .toJson(QJsonDocument::Compact)));
}
Bridge::Bridge() {
  connect(&server, &QWebSocketServer::newConnection, this, [this] {
    auto s = server.nextPendingConnection();
    s->setParent(this);
    s->setMaxAllowedIncomingMessageSize(4096);
    auto key = uuid();
    packet(s, key, "", "bind", "targetId");
    connect(s, &QWebSocket::textMessageReceived, this,
            [this, s, key](QString msg) { receive(s, key, msg); });
    connect(s, &QWebSocket::disconnected, this, [this, s] {
      if (peer == s) {
        peer = nullptr;
        ready = false;
        changed();
      }
      s->deleteLater();
    });
    QTimer::singleShot(30000, s, [this, s] {
      if (s != peer)
        s->close();
    });
  });
  connect(&udp, &QUdpSocket::readyRead, this, [this] {
    while (udp.hasPendingDatagrams()) {
      QByteArray bytes(65536, 0);
      QHostAddress source;
      quint16 sourcePort = 0;
      auto n =
          udp.readDatagram(bytes.data(), bytes.size(), &source, &sourcePort);
      // An input port configured as 9000 must never feed our own BPM into
      // controls.
      if (source.isLoopback() && sourcePort && sourcePort == sender.localPort())
        continue;
      if (outputEnabled() && n > 0) {
        bytes.resize(n);
        decode(bytes);
      }
    }
  });
  connect(&pulseTimer, &QTimer::timeout, this, [this] {
    if (ready)
      refreshPulse();
  });
  connect(&heartbeat, &QTimer::timeout, this, [this] {
    if (peer)
      packet(peer, target, id, "heartbeat", "200");
  });
}
QString Bridge::start(QString ip, int port, int oscPort, QString &error) {
  if (!server.listen(QHostAddress(ip), port)) {
    error = server.errorString();
    return {};
  }
  if (!udp.bind(lanOsc ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost,
                oscPort, QUdpSocket::DontShareAddress)) {
    error = udp.errorString();
    server.close();
    return {};
  }
  id = uuid();
  heartbeat.start(30000);
  return QString("https://www.dungeon-lab.com/"
                 "app-download.php#DGLAB-SOCKET#ws://%1:%2/%3")
      .arg(ip)
      .arg(port)
      .arg(id);
}
void Bridge::receive(QWebSocket *s, QString key, QString msg) {
  auto o = QJsonDocument::fromJson(msg.toUtf8()).object();
  if (o["clientId"].toString() != id || o["targetId"].toString() != key)
    return;
  if (o["type"] == "bind") {
    if (peer) {
      packet(s, id, key, "bind", "400");
      return;
    }
    peer = s;
    target = key;
    send("200", "bind");
    return;
  }
  if (peer != s)
    return;
  if (o["type"] == "break") {
    s->close();
    return;
  }
  if (o["type"] != "msg")
    return;
  static QRegularExpression re(
      "^strength-(\\d{1,3})\\+(\\d{1,3})\\+(\\d{1,3})\\+(\\d{1,3})$");
  auto match = re.match(o["message"].toString());
  if (!match.hasMatch())
    return;
  for (int i = 0; i < 2; i++)
    if (match.captured(i + 3).toInt() > 200 ||
        match.captured(i + 1).toInt() > match.captured(i + 3).toInt())
      return;
  for (int i = 0; i < 2; i++) {
    value[i] = match.captured(i + 1).toInt();
    limit[i] = match.captured(i + 3).toInt();
  }
  bool first = !ready;
  ready = true;
  changed();
  if (first) {
    refreshPulse();
    pulseTimer.start(3000);
  }
}
void Bridge::startBle(QBluetoothDeviceInfo device, int a, int b, int oscPort) {
  if (!udp.bind(lanOsc ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost,
                oscPort, QUdpSocket::DontShareAddress)) {
    bleError({"oscPort", "portBusy", udp.errorString()});
    return;
  }
  ble = new BleLink(identifyCoyote(device.name()));
  ble->setParent(this);
  ble->frames().limit[0] = limit[0] = a;
  ble->frames().limit[1] = limit[1] = b;
  ble->failed = [this](BleDiagnostic reason) {
    if (!stop())
      reason.unconfirmed = true;
    bleError(reason);
  };
  ble->battery = battery;
  ble->updated = [this] {
    if (!ble)
      return;
    for (int i : {0, 1}) {
      if (!ble->updatingLimits())
        limit[i] = ble->frames().limit[i];
      value[i] = ble->frames().actual[i];
    }
    changed();
  };
  ble->online = [this] {
    ready = true;
    ble->updated();
    refreshPulse();
  };
  ble->open(device);
}
bool Bridge::stop() {
  bool confirmed = true;
  ready = false;

  pulseTimer.stop();
  heartbeat.stop();
  id.clear();
  target.clear();
  udp.close();
  server.close();
  for (auto socket : findChildren<QWebSocket *>()) {
    socket->disconnect(this);
    socket->close();
    socket->deleteLater();
  }
  peer = nullptr;
  if (auto link = std::exchange(ble, nullptr)) {
    confirmed = link->stop();
    link->deleteLater();
  }
  value[0] = value[1] = 0;
  changed();
  return confirmed;
}
void Bridge::send(QString message, QString type) {
  if (peer)
    packet(peer, id, target, type, message);
}
void Bridge::setBleLimits(int a, int b) {
  if (!ble || !ready)
    return;
  // Block requests above a reduction immediately. An increase is only
  // available to input sources once the BLE loop has applied it.
  limit[0] = qMin(limit[0], a);
  limit[1] = qMin(limit[1], b);
  ble->setLimits(a, b);
  changed();
}

void Bridge::strength(int c, int v) {
  if (!outputEnabled() || c < 0 || c > 1)
    return;
  if (ble) {
    ble->frames().request(c, qMin(v, limit[c]));
    return;
  }
  send(QString("strength-%1+2+%2").arg(c + 1).arg(qBound(0, v, limit[c])));
}
void Bridge::pulse(int c, QJsonArray samples) {
  if (!ready)
    return;
  if (ble) {
    auto &w = ble->frames().waves[c];
    w.clear();
    ble->frames().index[c] = 0;
    for (auto sample : samples)
      w.append(QByteArray::fromHex(sample.toString().toLatin1()));
    return;
  }
  QJsonArray a;
  for (int j = 0; j < (samples.size() > 17 ? 3 : 5); j++)
    for (auto x : samples)
      a.append(x);
  send(QString("clear-%1").arg(c + 1));
  send(QString("pulse-%1:").arg(c ? "B" : "A") +
       QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)));
}
static QByteArray padded(QByteArray b) {
  b.append(QByteArray(4 - b.size() % 4, 0));
  return b;
}
void Bridge::chat(QString text) {
  if (!outputPort)
    return;
  sender.writeDatagram(padded("/chatbox/input") + padded(",sTF") +
                           padded(text.toUtf8()),
                       QHostAddress::LocalHost, outputPort);
}
void Bridge::sendHeart(const QString &address, int bpm) {
  if (address.isEmpty() || bpm < 0 || !outputPort)
    return;
  QByteArray packet = padded(address.toUtf8()) + padded(",i");
  // VRChat Avatar Int uses 0..255, but OSC tag i always carries four bytes.
  const int value =
      address.startsWith("/avatar/parameters/") ? qMin(bpm, 255) : bpm;
  const qint32 payload = qToBigEndian(qint32(value));
  packet.append(reinterpret_cast<const char *>(&payload), sizeof(payload));
  sender.writeDatagram(packet, QHostAddress::LocalHost, outputPort);
}
void Bridge::decode(QByteArray b, int depth) {
  if (depth > 8 || b.size() < 8)
    return;
  if (b.startsWith(QByteArray("#bundle\0", 8))) {
    for (qsizetype pos = 16; pos + 4 <= b.size();) {
      auto n = qFromBigEndian<quint32>(b.constData() + pos);
      pos += 4;
      if (!n || n > b.size() - pos)
        return;
      decode(b.mid(pos, n), depth + 1);
      pos += n;
    }
    return;
  }
  if (!b.startsWith('/'))
    return;
  auto end = b.indexOf('\0');
  if (end < 1)
    return;
  auto t = (end + 4) & ~qsizetype(3);
  if (t + 4 > b.size() || b[t] != ',')
    return;
  auto e = b.indexOf('\0', t);
  if (e < t + 2)
    return;
  auto p = (e + 4) & ~qsizetype(3);
  auto type = b[t + 1];
  double v;
  if (type == 'T' || type == 'F')
    v = type == 'T';
  else if (p + 4 <= b.size() && type == 'i')
    v = qFromBigEndian<qint32>(b.data() + p);
  else if (p + 4 <= b.size() && type == 'f')
    v = qFromBigEndian<float>(b.data() + p);
  else
    return;
  if (std::isfinite(v))
    osc(QString::fromUtf8(b.left(end)), v);
}
