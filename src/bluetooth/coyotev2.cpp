#include "coyote.h"
#include <cmath>

QBluetoothUuid V2Frames::uuid(quint16 id) {
  return QBluetoothUuid(QString("955a%1-0fe2-f5aa-a094-84b8d4f3e8ad")
                            .arg(id, 4, 16, QChar('0')));
}

static QByteArray little24(quint32 word) {
  QByteArray b(3, 0);
  for (int i = 0; i < 3; ++i)
    b[i] = char((word >> (8 * i)) & 0xff);
  return b;
}

QByteArray V2Frames::changes() {
  if (!dirty)
    return {};
  // Preserve the other dial's exact value, including fractional UI steps.
  int next[2] = {raw[0], raw[1]};
  for (int c : {0, 1})
    if (dirty & (1 << c)) {
      next[c] = 7 * qBound(0, wanted[c], limit[c]);
      if (!next[c] && raw[c])
        zeroMask |= 1 << c;
    }
  dirty = 0;
  if (next[0] == raw[0] && next[1] == raw[1])
    return {};
  return little24((next[0] << 11) | next[1]);
}

bool V2Frames::report(const QByteArray &b) {
  if (b.size() != 3 || (quint8(b[2]) & 0xc0))
    return false;
  const int word = quint8(b[0]) | (quint8(b[1]) << 8) | (quint8(b[2]) << 16);
  const int next[2] = {word >> 11, word & 2047};
  for (int c : {0, 1})
    if (next[c] > limit[c] * 7)
      return false;
  for (int c : {0, 1}) {
    raw[c] = next[c];
    actual[c] = (raw[c] + 6) / 7;
  }
  return true;
}

QByteArray V2Frames::wave(const QByteArray &sample) {
  // V2 has one XYZ group per 100 ms. Average the four V3 periods and
  // widths; a missing/invalid frame is silence, not the previous pattern.
  if (sample.size() != 8)
    return zero();
  int periods = 0, widths = 0;
  for (int i = 0; i < 4; ++i) {
    const int f = quint8(sample[i]), w = quint8(sample[i + 4]);
    if (f < 10 || f > 240 || w > 100)
      return zero();
    periods += f <= 100 ? f : f <= 200 ? 100 + (f - 100) * 5
                                        : 600 + (f - 200) * 10;
    widths += w;
  }
  const int period = periods / 4;
  const int x = int(std::sqrt(period / 1000.0) * 15);
  const int y = period - x;
  const int z = widths / 20;
  return little24((z << 15) | (y << 5) | x);
}
