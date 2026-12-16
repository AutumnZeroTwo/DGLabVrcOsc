#pragma once
#include <QtWidgets>

namespace UiKit {
inline const char *theme = R"(
QWidget#window,QStackedWidget,QWidget#page,QScrollArea { background:#141515; border:none }
QFrame#sidebar {background:#1b1d1e;border-right:1px solid #323435}
QFrame#card {background:#1e2021;border:1px solid #343637;border-radius:12px}
QLabel,QCheckBox {color:#d9dcdd;background:transparent;font-size:13px}
QLabel#heading {color:#f7f6f2;font-size:23px;font-weight:700}
QLabel#section {color:#f7f6f2;font-size:15px;font-weight:600}
QLabel#muted {color:#a8aeaf;font-size:12px}
QLabel#eyebrow {color:#ffc064;font:bold 11px 'Consolas';letter-spacing:2px}
QPushButton,QComboBox,QSpinBox,QLineEdit {background:#151718;color:#eeefed;border:1px solid #3a3d3f;border-radius:7px;padding:7px 10px;font-size:13px;min-height:18px}
QComboBox,QSpinBox {padding-right:20px}
QSpinBox QLineEdit {border:0;padding:0}
QComboBox QAbstractItemView {color:#eee;background:#232526;selection-background-color:#55402a;selection-color:#ffcb80}
QPushButton:hover,QLineEdit:focus,QSpinBox:focus,QComboBox:focus {border-color:#ffc064}
QPushButton:disabled,QComboBox:disabled,QSpinBox:disabled {color:#909495;background:#212324;border-color:#333637}
QPushButton#segment {font-weight:bold}
QPushButton#primary:enabled,QPushButton#segment:checked {background:#ffc064;color:#221a10;border-color:#ffc064;font-weight:bold}
QPushButton#primary:hover {background:#ffd190}
QPushButton#danger {color:#ffa598;border-color:#714741;background:#302322}
QPushButton#nav {color:#bfc3c7;text-align:left;background:transparent;border:none;padding:10px 12px;margin:1px 10px;font-size:14px}
QPushButton#nav:hover {background:#303233;color:white}
QPushButton#nav:checked {background:#393025;color:#ffc064;font-weight:bold}
QListWidget {border:1px solid #363839;background:#1e2021;border-radius:10px;color:#ddd;outline:none}
QListWidget::item {border-bottom:1px solid #333638}
QListWidget::item:selected {background:#352e24}
QListWidget::item:hover {background:#282b2c}
QScrollBar:vertical{background:transparent;width:8px}
QScrollBar::handle:vertical{background:#565a5b;border-radius:4px;min-height:25px}
QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0}
QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:none}
)";
inline auto titleBox(QVBoxLayout *root, const QString &tag, QLabel *label) {
  auto row = new QHBoxLayout;
  root->addLayout(row);
  auto stack = new QVBoxLayout;
  stack->setSpacing(2);
  auto eyebrow = new QLabel(tag);
  eyebrow->setObjectName("eyebrow");
  label->setObjectName("heading");
  stack->addWidget(eyebrow);
  stack->addWidget(label);
  row->addLayout(stack, 1);
  return row;
}
inline QVBoxLayout *card(QBoxLayout *parent, int stretch = 0) {
  auto frame = new QFrame;
  frame->setObjectName("card");
  parent->addWidget(frame, stretch);
  auto l = new QVBoxLayout(frame);
  l->setContentsMargins(17, 15, 17, 15);
  l->setSpacing(11);
  return l;
}
inline QScrollArea *scroll(QWidget *page) {
  page->setObjectName("page");
  auto area = new QScrollArea;
  area->setWidgetResizable(true);
  area->setWidget(page);
  return area;
}
inline QColor tone(int c) { return QColor(c ? "#82c6ff" : "#ffc064"); }
inline QLabel *badge(int c) {
  auto b = new QLabel(c ? "B" : "A");
  b->setFixedSize(27, 27);
  b->setAlignment(Qt::AlignCenter);
  b->setStyleSheet(
      QString(
          "font:bold 15px 'Segoe UI';color:%1;background:%2;border-radius:7px")
          .arg(tone(c).name(), c ? "#263947" : "#413424"));
  return b;
}
inline QIcon navigationIcon(int index) {
  QIcon icon;
  for (auto state : {QIcon::Off, QIcon::On}) {
    QPixmap canvas(48, 48);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    p.setPen(QPen(state == QIcon::On ? tone(0) : QColor("#bfc3c7"), 1.9,
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (index == 0) {
      p.drawPolyline(
          QPolygonF{{6, 6}, {18, 18}, {12, 22}, {12, 2}, {18, 6}, {6, 18}});
    } else if (index == 1) {
      for (int i : {0, 1}) {
        int x = i ? 15 : 8, y = i ? 17 : 7;
        p.drawLine(2, y, x - 3, y);
        p.drawLine(x + 3, y, 22, y);
        p.drawEllipse(QPoint(x, y), 3, 3);
      }
    } else if (index == 2) {
      p.drawRoundedRect(QRectF(3, 3, 6, 6), 1, 1);
      p.drawRoundedRect(QRectF(15, 15, 6, 6), 1, 1);
      p.drawPolyline(QPolygonF{{6, 9}, {6, 18}, {15, 18}});
      p.drawPolyline(QPolygonF{{9, 6}, {18, 6}, {18, 10}});
    } else {
      p.drawPolyline(
          QPolygonF{{2, 12}, {6, 12}, {9, 4}, {14, 20}, {17, 12}, {22, 12}});
    }
    p.end();
    icon.addPixmap(canvas, QIcon::Normal, state);
  }
  return icon;
}
class Switch final : public QCheckBox {
public:
  explicit Switch(QString name = {}) : QCheckBox(name) {
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  }
  QSize sizeHint() const override {
    return {fontMetrics().horizontalAdvance(text()) + 47, 26};
  }
  QSize minimumSizeHint() const override { return sizeHint(); }
  bool hitButton(const QPoint &pt) const override {
    return rect().contains(pt);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
      p.setOpacity(.52);
    p.setPen(hasFocus() ? QPen(Qt::white) : QPen(Qt::NoPen));
    p.setBrush(isChecked() ? tone(0) : QColor("#515557"));
    int y = height() / 2;
    p.drawRoundedRect(QRectF(1, y - 9, 33, 18), 9, 9);
    p.setPen(Qt::NoPen);
    p.setBrush(isChecked() ? QColor("#2b2112") : QColor("#e2e5e5"));
    p.drawEllipse(QPointF(isChecked() ? 25 : 10, y), 6, 6);
    p.setPen(QColor("#e6e7e4"));
    p.drawText(rect().adjusted(44, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
               text());
  }
};
class Slider final : public QSlider {
public:
  Slider() : QSlider(Qt::Horizontal) { setMinimumHeight(24); }
  void paintEvent(QPaintEvent *) override {
    QStyleOptionSlider opt;
    initStyleOption(&opt);
    auto knob = style()->subControlRect(QStyle::CC_Slider, &opt,
                                        QStyle::SC_SliderHandle, this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int y = height() / 2;
    const auto fill =
        isEnabled() ? tone(objectName() == "blue") : QColor("#75797a");
    p.setPen(QPen(QColor("#414547"), 5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(6, y, width() - 7, y);
    p.setPen(QPen(fill, 5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(6, y, knob.center().x(), y);
    p.setPen(hasFocus() ? QPen(Qt::white) : QPen(Qt::NoPen));
    p.setBrush(fill);
    p.drawEllipse(QPoint(knob.center().x(), y), 7, 7);
  }
};
class WavePreview final : public QWidget {
public:
  int channel;
  QJsonArray samples;
  explicit WavePreview(int c) : channel(c) {
    setMinimumHeight(54);
    setMaximumHeight(90);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setPen(QColor("#313436"));
    for (int x = 0; x < width(); x += 24)
      p.drawLine(x, 0, x, height());
    for (int y = 0; y < height(); y += 15)
      p.drawLine(0, y, width(), y);
    QVector<double> points;
    for (auto v : samples) {
      auto b = QByteArray::fromHex(v.toString().toLatin1());
      if (b.size() == 8)
        for (int i = 4; i < 8; i++)
          points.append(quint8(b[i]) / 100.);
    }
    if (points.size() < 2)
      return;
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    for (int i = 0; i < points.size(); ++i) {
      QPointF pt(i * (width() - 1.) / (points.size() - 1),
                 height() - 5 - points[i] * (height() - 10));
      if (i)
        path.lineTo(pt);
      else
        path.moveTo(pt);
    }
    auto color = tone(channel);
    p.setPen(QPen(color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    path.lineTo(width(), height());
    path.lineTo(0, height());
    color.setAlpha(30);
    p.fillPath(path, color);
  }
};
} // namespace UiKit
