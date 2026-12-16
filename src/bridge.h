#pragma once
#include "bluetooth/ble.h"
#include <QUdpSocket>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QtCore>
class Bridge : public QObject {
  QWebSocketServer server{"DG-LAB", QWebSocketServer::NonSecureMode};
  QUdpSocket udp, sender;
  QPointer<QWebSocket> peer;
  QString id, target;
  QTimer pulseTimer, heartbeat;
  void receive(QWebSocket *, QString, QString);
  void send(QString message, QString type = "msg");
  void decode(QByteArray, int depth = 0);

public:
  bool ready = false;
  bool lanOsc = false;
  int value[2] = {}, limit[2] = {100, 100};
  std::function<void()> changed, refreshPulse;
  std::function<void(QString, double)> osc;
  Bridge();
  BleLink *ble = nullptr;
  std::function<void(BleDiagnostic)> bleError;
  std::function<void(int)> battery;
  void startBle(QBluetoothDeviceInfo device, int a, int b, int oscPort);
  bool stop();
  bool outputEnabled() const { return ready; }
  QString start(QString ip, int port, int oscPort, QString &error);
  void setBleLimits(int a, int b);
  void strength(int channel, int v);
  void pulse(int channel, QJsonArray samples);
  void chat(QString text);
  void sendHeart(const QString &address, int bpm);
  static constexpr quint16 outputPort = 9000;
};
