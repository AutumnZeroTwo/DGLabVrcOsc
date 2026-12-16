#pragma once
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <QThread>
#include <functional>
#include <memory>

// The lock decides ownership. The local socket only requests activation.
class SingleInstance {
public:
  enum Result { Primary, Secondary, Failed };

  Result acquire(const QString &name) {
    QDir dir(
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    if (dir.path().isEmpty() || !dir.mkpath(name) || !dir.cd(name))
      return Failed;
    const QString path = dir.filePath("instance.lock");
    const QString endpoint =
        name + "-" +
        QString::fromLatin1(
            QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256)
                .toHex()
                .left(24));
    lock = std::make_unique<QLockFile>(path);
    lock->setStaleLockTime(0);
    if (!lock->tryLock()) {
      if (lock->error() != QLockFile::LockFailedError)
        return Failed;
      // A simultaneous first launch may still be creating the listener.
      for (int i = 0; i < 20; ++i) {
        QLocalSocket client;
        client.connectToServer(endpoint);
        if (client.waitForConnected(100))
          return Secondary;
        QThread::msleep(30);
      }
      return Secondary;
    }
#ifndef Q_OS_WIN
    QLocalServer::removeServer(endpoint);
#endif
    listener.setSocketOptions(QLocalServer::UserAccessOption);
    QObject::connect(&listener, &QLocalServer::newConnection, &listener,
                     [this] {
                       while (auto socket = listener.nextPendingConnection()) {
                         socket->deleteLater();
                         if (activate)
                           activate();
                       }
                     });
    return listener.listen(endpoint) ? Primary : Failed;
  }

  std::function<void()> activate;

private:
  std::unique_ptr<QLockFile> lock;
  QLocalServer listener;
};
