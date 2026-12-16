#pragma once
#include <QtCore>
#include <QBluetoothUuid>

enum class CoyoteModel { Unknown, V2, V3 };
inline CoyoteModel identifyCoyote(const QString &name) {
  if (name.trimmed() == "D-LAB ESTIM01")
    return CoyoteModel::V2;
  if (name.trimmed() == "47L121000")
    return CoyoteModel::V3;
  return CoyoteModel::Unknown;
}

struct CoyoteFrames {
  int limit[2] = {}, actual[2] = {}, wanted[2] = {}, index[2] = {};
  QList<QByteArray> waves[2];
  int dirty = 0, zeroMask = 0;
  bool zeroMismatch() const {
    return ((zeroMask & 1) && actual[0]) || ((zeroMask & 2) && actual[1]);
  }
  void request(int c, int v) {
    if (c < 0 || c > 1)
      return;
    // A queued stop must survive both wheel notifications and new input.
    if ((dirty & (1 << c)) && wanted[c] == 0)
      return;
    wanted[c] = qBound(0, v, limit[c]);
    dirty |= 1 << c;
  }
  QByteArray sample(int c) {
    if (waves[c].isEmpty())
      return {};
    const auto data = waves[c].at(index[c]);
    index[c] = (index[c] + 1) % waves[c].size();
    return data;
  }
};

struct V3Frames : CoyoteFrames {
  int pending = 0, serial = 0;
  QByteArray config() const;
  QByteArray next();
  bool report(const QByteArray &bytes);
  QByteArray reset();
};

struct V2Frames : CoyoteFrames {
  static QBluetoothUuid uuid(quint16 id);
  static QByteArray wave(const QByteArray &sample);
  static QByteArray zero() { return QByteArray(3, 0); }
  int raw[2] = {};
  QByteArray changes();
  bool report(const QByteArray &bytes);
};
