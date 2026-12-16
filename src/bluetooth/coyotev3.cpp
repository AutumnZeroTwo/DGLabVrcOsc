#include "coyote.h"

QByteArray V3Frames::config() const {
  QByteArray b = QByteArray::fromHex("bf0000a0a03232");
  for (int c : {0, 1})
    b[1 + c] = char(qBound(0, limit[c], 200));
  return b;
}
static QByteArray idle() {
  return QByteArray::fromHex("b00000000a0a0a0a000000000a0a0a0a00000000");
}
QByteArray V3Frames::reset() {
  auto b = idle();
  zeroMask = 3;
  pending = serial = serial % 15 + 1;
  b[1] = char((pending << 4) | 15);
  return b;
}
QByteArray V3Frames::next() {
  QByteArray b = idle();
  int mode = 0;
  for (int c : {0, 1}) {
    if (!pending && (dirty & (1 << c))) {
      dirty &= ~(1 << c);
      if (wanted[c] != actual[c]) {
        if (!wanted[c])
          zeroMask |= 1 << c;
        mode |= c ? 3 : 12;
        b[2 + c] = char(wanted[c]);
      }
    }
    auto data = sample(c);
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
    if (!b[1] && actual[i] != level && wanted[i] != 0)
      dirty &= ~(1 << i);
    actual[i] = level;
  }
  return true;
}
