#pragma once
#include <QtWidgets>
#include <qt_windows.h>

// A separate no-focus window keeps the reading visible outside tray overflow.
class TaskbarPulse : public QWidget {
  QTimer timer;
  QString reading = "—";
  QPoint grab;
  QSettings prefs{"DGLabVrcOsc", "Taskbar"};
  int offset = prefs.value("offset", 0).toInt();
  bool fullscreenEnabled = prefs.value("fullscreen", true).toBool();
  int opacity = qBound(20, prefs.value("opacity", 100).toInt(), 100);

  // Compare native client coordinates, not the maximized window's shadow.
  static bool fullscreenRect(HWND front, RECT &monitor) {
    if (!front || front == GetDesktopWindow() || front == GetShellWindow() ||
        IsIconic(front) || !IsWindowVisible(front))
      return false;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT client{};
    if (!GetMonitorInfoW(MonitorFromWindow(front, MONITOR_DEFAULTTONEAREST),
                         &mi) ||
        !GetClientRect(front, &client))
      return false;
    POINT origin{client.left, client.top};
    if (!ClientToScreen(front, &origin))
      return false;
    monitor = mi.rcMonitor;
    return origin.x <= monitor.left && origin.y <= monitor.top &&
           origin.x + client.right >= monitor.right &&
           origin.y + client.bottom >= monitor.bottom;
  }
  void position(int x, int y, bool inGame) {
    auto handle = HWND(winId());
    const auto style = GetWindowLongPtrW(handle, GWL_EXSTYLE);
    const auto desired = inGame ? style | WS_EX_TRANSPARENT | WS_EX_LAYERED
                                : style & ~LONG_PTR(WS_EX_TRANSPARENT);
    if (style != desired)
      SetWindowLongPtrW(handle, GWL_EXSTYLE, desired);
    if (!isVisible())
      show();
    SetWindowPos(handle, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
  }
  void place() {
    RECT monitor{};
    if (fullscreenRect(GetForegroundWindow(), monitor)) {
      if (fullscreenEnabled) {
        auto scale = devicePixelRatioF();
        position(monitor.right - qRound((width() + 18) * scale),
                 monitor.top + qRound(18 * scale), true);
      } else {
        hide();
      }
      return;
    }
    HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    RECT r{}, area{};
    if (!bar || !GetWindowRect(bar, &r) || !IsWindowVisible(bar) ||
        r.right - r.left < r.bottom - r.top) {
      hide();
      return;
    }
    HMONITOR screen = MonitorFromWindow(bar, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(screen, &mi))
      return;
    RECT m = mi.rcMonitor;
    if (qMin(r.bottom, m.bottom) - qMax(r.top, m.top) <
        (r.bottom - r.top) / 2) {
      hide();
      return;
    }
    HWND notify = FindWindowExW(bar, nullptr, L"TrayNotifyWnd", nullptr);
    double scale = devicePixelRatioF();
    int edge = GetWindowRect(notify, &area) && area.left > r.left
                   ? area.left
                   : r.right - qRound(300 * scale);
    int x = qBound(int(r.left), edge - qRound((width() + 12 - offset) * scale),
                   int(r.right) - qRound(width() * scale));
    int y = (r.top + r.bottom - qRound(height() * scale)) / 2;
    position(x, y, false);
  }

public:
  TaskbarPulse()
      : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint |
                             Qt::WindowStaysOnTopHint |
                             Qt::WindowDoesNotAcceptFocus) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedSize(78, 30);
    setWindowOpacity(opacity / 100.0);
    setCursor(Qt::PointingHandCursor);
    setToolTip("单击打开 DGLabVrcOsc · 左右拖动调整位置 · 右键菜单");
    connect(&timer, &QTimer::timeout, this, [this] {
      if (!mouseGrabber())
        place();
    });
  }
  int opacityPercent() const { return opacity; }
  bool fullscreen() const { return fullscreenEnabled; }
  void setPercent(int value) {
    opacity = qBound(20, value, 100);
    setWindowOpacity(opacity / 100.0);
    prefs.setValue("opacity", opacity);
  }
  void setFullscreen(bool enabled) {
    fullscreenEnabled = enabled;
    prefs.setValue("fullscreen", enabled);
    if (timer.isActive())
      place();
  }
  void start() {
    place();
    timer.start(750);
  }
  void stop() {
    timer.stop();
    hide();
  }
  void resetPosition() {
    offset = 0;
    prefs.remove("offset");
    if (timer.isActive())
      place();
  }
  void setReading(QString s) {
    reading = s;
    setWindowTitle("DGLabVrcOsc BPM " + s);
    update();
  }
  std::function<void()> open;
  std::function<void(QPoint)> menu;

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#10283a"));
    p.drawRoundedRect(rect(), 15, 15);
    p.setPen(QColor("#6ff5d4"));
    p.setFont(QFont("Segoe UI Symbol", 13));
    p.drawText(QRect(5, 0, 24, 30), Qt::AlignCenter, "♥");
    QFont font("Segoe UI");
    font.setBold(true);
    font.setPixelSize(reading.size() > 3 ? 14 : 19);
    p.setFont(font);
    p.setPen(Qt::white);
    p.drawText(QRect(27, 0, 45, 29), Qt::AlignCenter, reading);
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (e->button() == Qt::LeftButton) {
      grab = e->globalPosition().toPoint();
      initialX = x();
      dragged = false;
    }
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (!(e->buttons() & Qt::LeftButton))
      return;
    int dx = e->globalPosition().toPoint().x() - grab.x();
    if (!dragged && qAbs(dx) < 4)
      return;
    dragged = true;
    move(initialX + dx, y());
  }
  bool dragged = false;
  int initialX = 0;
  void mouseReleaseEvent(QMouseEvent *e) override {
    if (e->button() == Qt::RightButton) {
      menu(e->globalPosition().toPoint());
      return;
    }
    if (e->button() != Qt::LeftButton)
      return;
    if (dragged) {
      offset += x() - initialX;
      prefs.setValue("offset", offset);
      dragged = false;
      place();
    } else
      open();
  }
};
