#pragma once
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QVersionNumber>
#include <QWidget>
#include <functional>

class Updater : public QObject {
public:
  explicit Updater(QWidget *parent);
  std::function<QString(QString)> translate;
  void check(bool manual);
  void showPending();
  static int restart();

private:
  QWidget *window;
  QNetworkAccessManager network;
  bool busy = false;
  QJsonObject pending;
  void offer(const QJsonObject &release);
  void download(QUrl url, QByteArray digest, qint64 size);
  void failure();
  QString text(QString key) const;
};
