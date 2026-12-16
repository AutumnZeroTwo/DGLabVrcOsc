#pragma once
#include "autostart.h"
#include "taskbarpulse.h"
#include <QtWidgets>

class PulseTray {
  TaskbarPulse badge;
  QMenu menu;
  QSystemTrayIcon icon;
  QString last;
  QAction *openAction = nullptr, *toggle = nullptr, *reset = nullptr,
          *quit = nullptr;
  QAction *fullscreenAction = nullptr;
  QMenu *opacityMenu = nullptr;
  QString unit = "次/分", empty = "暂无心率数据";
  bool allowed = false;
  QString startupError = "无法修改当前用户的启动项";

public:
  PulseTray(QWidget *window, QCheckBox *automatic, QCheckBox *overlay,
            QCheckBox *fullscreen, QSlider *opacity,
            std::function<void()> restore) {
    fullscreen->setChecked(badge.fullscreen());
    opacity->setRange(20, 100);
    opacity->setSingleStep(1);
    opacity->setPageStep(5);
    opacity->setValue(badge.opacityPercent());
    QObject::connect(fullscreen, &QCheckBox::toggled, &badge,
                     &TaskbarPulse::setFullscreen);
    QObject::connect(opacity, &QSlider::valueChanged, &badge,
                     &TaskbarPulse::setPercent);
    const auto initial = AutoStart::read();
    automatic->setChecked(initial.enabled);
    automatic->setToolTip(initial.error);
    QObject::connect(automatic, &QCheckBox::clicked, automatic,
                     [this, automatic](bool enabled) {
                       const auto result = AutoStart::setEnabled(enabled);
                       automatic->setChecked(result.enabled);
                       automatic->setToolTip(result.error);
                       if (!result.error.isEmpty())
                         QMessageBox::warning(automatic, "DGLabVrcOsc",
                                              startupError + "\n" +
                                                  result.error);
                     });
    openAction = menu.addAction("打开 DGLabVrcOsc", window, restore);
    toggle = menu.addAction("开机自启动");
    toggle->setCheckable(true);
    toggle->setChecked(automatic->isChecked());
    QObject::connect(toggle, &QAction::triggered, automatic, &QCheckBox::click);
    QObject::connect(automatic, &QCheckBox::toggled, toggle,
                     &QAction::setChecked);
    badge.open = restore;
    badge.menu = [this](QPoint pos) { menu.popup(pos); };
    fullscreenAction = menu.addAction("全屏置顶");
    fullscreenAction->setCheckable(true);
    fullscreenAction->setChecked(fullscreen->isChecked());
    QObject::connect(fullscreenAction, &QAction::triggered, fullscreen,
                     &QCheckBox::setChecked);
    QObject::connect(fullscreen, &QCheckBox::toggled, fullscreenAction,
                     &QAction::setChecked);
    opacityMenu = menu.addMenu("透明度");
    for (int value : {100, 90, 80, 70, 60, 50, 40, 30, 20}) {
      auto action = opacityMenu->addAction(QString::number(value) + "%");
      action->setCheckable(true);
      action->setChecked(opacity->value() == value);
      QObject::connect(action, &QAction::triggered, opacity,
                       [action, opacity, value] {
                         opacity->setValue(value);
                         action->setChecked(true);
                       });
      QObject::connect(
          opacity, &QSlider::valueChanged, action,
          [action, value](int n) { action->setChecked(n == value); });
    }
    auto enableControls = [this, fullscreen, opacity](bool on) {
      fullscreen->setEnabled(on);
      opacity->setEnabled(on);
      fullscreenAction->setEnabled(on);
      opacityMenu->setEnabled(on);
    };
    QObject::connect(overlay, &QCheckBox::toggled, &badge, enableControls);
    reset = menu.addAction("恢复心率显示位置", &badge,
                           &TaskbarPulse::resetPosition);
    menu.addSeparator();
    quit = menu.addAction("退出", qApp, &QCoreApplication::quit);
    icon.setContextMenu(&menu);
    QObject::connect(&icon, &QSystemTrayIcon::activated, window,
                     [restore](auto reason) {
                       if (reason == QSystemTrayIcon::Trigger ||
                           reason == QSystemTrayIcon::DoubleClick)
                         restore();
                     });
    update("—");
    allowed = !QCoreApplication::arguments().contains("--no-tray") &&
              QSystemTrayIcon::isSystemTrayAvailable();
    if (allowed) {
      icon.show();
      overlay->setChecked(
          QSettings("DGLabVrcOsc", "Taskbar").value("visible", true).toBool());
      if (overlay->isChecked())
        badge.start();
      QObject::connect(overlay, &QCheckBox::toggled, &badge, [this](bool on) {
        QSettings("DGLabVrcOsc", "Taskbar").setValue("visible", on);
        if (on)
          badge.start();
        else
          badge.stop();
      });
    } else
      overlay->setEnabled(false);
    enableControls(allowed && overlay->isChecked());
  }
  void translate(const QJsonObject &words) {
    auto t = [&](QString key) { return words.value(key).toString(); };
    startupError = t("startupError");
    openAction->setText(t("open"));
    toggle->setText(t("auto"));
    reset->setText(t("reset"));
    fullscreenAction->setText(t("fullscreen"));
    opacityMenu->setTitle(t("opacity"));
    quit->setText(t("exit"));
    badge.setToolTip(t("drag"));
    unit = t("unit");
    empty = t("empty");
    auto old = last;
    last.clear();
    update(old);
  }
  bool available() const {
    return icon.isVisible() && QSystemTrayIcon::isSystemTrayAvailable();
  }
  void update(const QString &text) {
    if (last == text)
      return;
    last = text;
    badge.setReading(text);
    if (text == "—") {
      icon.setIcon(QIcon(":/BandPulse.png"));
      icon.setToolTip("DGLabVrcOsc · " + empty);
      return;
    }
    QIcon digits;
    for (int n : {16, 20, 24, 32, 40, 48, 64}) {
      QPixmap pix(n, n);
      pix.fill(Qt::transparent);
      QPainter p(&pix);
      p.setRenderHint(QPainter::Antialiasing);
      p.setPen(Qt::NoPen);
      p.setBrush(QColor("#72ffe0"));
      p.drawRoundedRect(QRectF(0, 0, n, n), n * .19, n * .19);
      QFont f("Segoe UI");
      f.setWeight(QFont::Bold);
      f.setPixelSize(64);
      QPainterPath path;
      path.addText(0, 0, f, text);
      QRectF bounds = path.boundingRect();
      p.translate(n * .5, n * .5);
      p.scale(qMin(n * .89 / bounds.width(), n * .60 / bounds.height()),
              n * .72 / bounds.height());
      p.translate(-bounds.center());
      p.fillPath(path, QColor("#081728"));
      p.end();
      digits.addPixmap(pix);
    }
    icon.setIcon(digits);
    icon.setToolTip("DGLabVrcOsc · " + text + " " + unit);
  }
};
