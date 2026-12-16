#pragma once
#include <QString>

namespace AutoStart {
struct State {
  bool enabled = false;
  QString error;
};
State read();
State setEnabled(bool on);
} // namespace AutoStart
