#include "heart.h"

void HeartChart::prune(double at) {
  while (!samples.empty() && samples.first().x() < at - 60)
    samples.removeFirst();
}
void HeartChart::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  double at = seconds();
  prune(at);
  int low = 60, high = 120;
  for (auto v : samples) {
    low = qMin(low, int(v.y() / 10) * 10 - 10);
    high = qMax(high, int(v.y() / 10) * 10 + 10);
  }
  QRectF area = rect().adjusted(50, 14, -14, -29);
  p.setFont(QFont("Segoe UI", 9));
  for (int i = 0; i <= 4; i++) {
    double y = area.bottom() - i * area.height() / 4;
    p.setPen(QColor("#383c3e"));
    p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
    p.setPen(QColor("#abb4bf"));
    p.drawText(QRect(0, int(y) - 10, 42, 20), Qt::AlignRight | Qt::AlignVCenter,
               QString::number(low + i * (high - low) / 4.0));
  }
  p.drawText(50, height() - 4, past);
  p.drawText(rect().adjusted(0, 0, -14, -1), Qt::AlignBottom | Qt::AlignRight,
             now);
  QPainterPath path;
  QPainterPath areaPath;
  QLinearGradient shade(0, area.top(), 0, area.bottom());
  shade.setColorAt(0, QColor(130, 198, 255, 85));
  shade.setColorAt(1, QColor(130, 198, 255, 4));
  auto finishArea = [&] {
    if (!areaPath.isEmpty()) {
      areaPath.lineTo(areaPath.currentPosition().x(), area.bottom());
      p.fillPath(areaPath, shade);
      areaPath = {};
    }
  };
  double last = -100;
  p.setPen(QPen(QColor("#82c6ff"), 3));
  for (const auto &v : std::as_const(samples)) {
    QPointF pt(area.right() - (at - v.x()) * area.width() / 60,
               area.bottom() - (v.y() - low) * area.height() / (high - low));
    if (v.x() - last > 5) {
      finishArea();
      areaPath.moveTo(pt.x(), area.bottom());
      path.moveTo(pt);
    } else {
      path.lineTo(pt);
    }
    areaPath.lineTo(pt);
    last = v.x();
  }
  finishArea();
  p.drawPath(path);
  if (!samples.empty()) {
    p.setBrush(p.pen().color());
    p.drawEllipse(path.currentPosition(), 3.5, 3.5);
  }
}

HeartPage::HeartPage(QWidget *window, std::function<void()> restore) {
  auto root = new QVBoxLayout(this);
  root->setContentsMargins(20, 18, 20, 18);
  root->setSpacing(12);
  auto heading = UiKit::titleBox(root, "04   BANDPULSE", header);
  status->setWordWrap(true);
  status->setMinimumWidth(184);
  status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  heading->addWidget(status);
  auto panel = UiKit::card(root);
  auto pick = new QHBoxLayout;
  panel->addLayout(pick);
  devices->addItem("");
  devices->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  pick->addWidget(devices, 1);
  button->setObjectName("primary");
  pick->addWidget(button);
  hint->setWordWrap(true);
  hint->setObjectName("muted");
  panel->addWidget(hint);
  diagnostic->setTextFormat(Qt::PlainText);
  diagnostic->setTextInteractionFlags(Qt::TextSelectableByMouse);
  diagnostic->setWordWrap(true);
  diagnostic->setStyleSheet("color:#ffca8a");
  diagnostic->hide();
  panel->addWidget(diagnostic);
  auto body = UiKit::card(root, 1);
  auto graph = new QHBoxLayout;
  body->addLayout(graph, 1);
  auto readingBox = new QVBoxLayout;
  graph->addLayout(readingBox);
  readingBox->addStretch();
  value->setAlignment(Qt::AlignCenter);
  value->setMinimumWidth(145);
  value->setStyleSheet("font:bold 56px 'Segoe UI';color:#82c6ff");
  readingBox->addWidget(value);
  unit->setAlignment(Qt::AlignCenter);
  unit->setObjectName("muted");
  readingBox->addWidget(unit);
  readingBox->addStretch();
  auto history = new QVBoxLayout;
  graph->addLayout(history, 1);
  trend->setObjectName("section");
  history->addWidget(trend);
  history->addWidget(chart, 1);
  auto bottom = new QHBoxLayout;
  bottom->setSpacing(14);
  root->addLayout(bottom);
  auto sharing = UiKit::card(bottom, 3);
  auto system = UiKit::card(bottom, 2);
  share->setObjectName("section");
  background->setObjectName("section");
  sharing->addWidget(share);
  system->addWidget(background);
  auto out = new QHBoxLayout;
  sharing->addLayout(out);
  out->addWidget(oscEnabled);
  oscName->setMaxLength(256);
  oscName->setClearButtonEnabled(true);
  out->addWidget(oscName, 1);
  sharing->addWidget(oscHint);
  sharing->addWidget(chatEnabled);
  system->setSpacing(6);
  system->addWidget(overlay);
  system->addWidget(fullscreen);
  auto fade = new QHBoxLayout;
  fade->addWidget(opacityTitle);
  fade->addWidget(opacity, 1);
  opacity->setMinimumWidth(70);
  opacityValue->setMinimumWidth(42);
  opacityValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  opacityValue->setStyleSheet("color:#ffc064;font-weight:600");
  fade->addWidget(opacityValue);
  system->addLayout(fade);
  system->addWidget(automatic);
  system->addStretch();
  connect(oscName, &QLineEdit::textChanged, this, [this] { showAddress(); });
  tray = std::make_unique<PulseTray>(window, automatic, overlay, fullscreen,
                                     opacity, restore);
  auto showPercent = [this](int n) {
    opacityValue->setText(QString::number(n) + "%");
  };
  connect(opacity, &QSlider::valueChanged, this, showPercent);
  showPercent(opacity->value());
  connect(devices, &QComboBox::activated, this, [this](int i) {
    target = devices->itemData(i).toString();
    start();
  });
  connect(button, &QPushButton::clicked, this, [this] {
    if (active)
      stop();
    else
      start();
  });
  retry.setSingleShot(true);
  watchdog.setSingleShot(true);
  connect(&retry, &QTimer::timeout, this, &HeartPage::scan);
  connect(&watchdog, &QTimer::timeout, this, [this] {
    failure({stage,
             stage == "receiving" || stage == "first" ? "noData" : "timeout"});
  });
  connect(&refresh, &QTimer::timeout, this, [this] {
    chart->prune(chart->seconds());
    chart->update();
  });
  refresh.start(500);
}
void HeartPage::translate(const QJsonObject &dict) {
  words = dict;
  share->setText(t("sharing"));
  background->setText(t("background"));
  header->setText(t("title"));
  hint->setText(t("hint"));
  unit->setText(t("unit"));
  trend->setText(t("trend"));
  oscEnabled->setText(t("osc"));
  chatEnabled->setText(t("chat"));
  chatEnabled->setToolTip(t("shareHint"));
  oscName->setPlaceholderText(t("parameter"));
  showAddress();
  automatic->setText(t("auto"));
  overlay->setText(t("overlay"));
  fullscreen->setText(t("fullscreen"));
  fullscreen->setToolTip(t("fullHint"));
  opacityTitle->setText(t("opacity"));
  for (QWidget *w : QList<QWidget *>{opacity, opacityValue, opacityTitle})
    w->setToolTip(t("opacityHint"));
  devices->setItemText(0, t("detect"));
  chart->past = t("past");
  chart->now = t("now");
  chart->update();
  tray->translate(words);
  setState(state);
}
void HeartPage::setState(QString key) {
  state = key;
  if (key == "live" || key == "idle" || key == "choose")
    lastFailure = {};
  const auto message = lastFailure.message(words);
  if (diagnostic->text() != message)
    diagnostic->setText(message);
  diagnostic->setVisible(!message.isEmpty());
  button->setText(t(active ? "stop" : "restart"));
  status->setText(t(key) + (key == "live" ? "  ·  " + lastTime : QString()));
  status->setStyleSheet(key == "live" ? "color:#82c6ff" : "color:#b6c2ce");
}
QString HeartPage::address(QString name) {
  name = name.trimmed();
  if (name.isEmpty())
    return {};
  if (!name.startsWith('/'))
    name.prepend("/avatar/parameters/");
  static const QRegularExpression invalid(R"([\s\x00-\x1f#*,?\[\]{}]|//)");
  if (name.endsWith('/') || name.contains(invalid))
    return {};
  return name;
}
void HeartPage::showAddress() {
  const auto path = address(oscName->text());
  oscHint->setTextFormat(Qt::PlainText);
  oscHint->setWordWrap(true);
  oscHint->setStyleSheet(path.isEmpty() ? "color:#ffb470" : "color:#abb4bf");
  const QString type = path.startsWith("/avatar/parameters/")
                           ? "VRChat Int (0–255)"
                           : "OSC Int32";
  oscHint->setText(path.isEmpty() ? t("invalid")
                                  : type + "   ·   127.0.0.1:9000\n" + path);
}
void HeartPage::display(QString text) {
  value->setText(text);
  tray->update(text);
}
void HeartPage::closeLink() {
  watchdog.stop();
  waiting = false;
  auto old = std::exchange(controller, nullptr);
  if (service) {
    service->disconnect(this);
    service = nullptr;
  }
  if (old) {
    old->disconnect(this);
    old->disconnectFromDevice();
    old->deleteLater();
  }
  display("—");
  if (reading)
    reading(-1);
}
void HeartPage::stop() {
  active = false;
  retry.stop();
  closeLink();
  setState("idle");
}
void HeartPage::start() {
  stop();
  active = true;
  chart->samples.clear();
  chart->update();
  scan();
}
void HeartPage::scan() {
  if (!active)
    return;
  stage = "scanStage";
  waiting = true;
  setState("scan");
  watchdog.start(16000);
  requestScan();
}
void HeartPage::failure(BleDiagnostic issue) {
  if (!active)
    return;
  closeLink();
  lastFailure = issue;
  setState("retrying");
  retry.start(2500);
}
void HeartPage::scanned(const QList<QBluetoothDeviceInfo> &found) {
  if (!active || !waiting)
    return;
  waiting = false;
  watchdog.stop();
  auto previous = devices->currentText();
  devices->clear();
  devices->addItem(t("detect"));
  QList<QBluetoothDeviceInfo> candidates;
  for (const auto &info : found) {
    if (info.address().isNull() ||
        !info.serviceUuids().contains(QBluetoothUuid(quint16(0x180d))))
      continue;
    auto address = info.address().toString();
    if (devices->findData(address) >= 0)
      continue;
    candidates.append(info);
    devices->addItem((info.name().isEmpty() ? QString("BLE") : info.name()) +
                         "  ·  " + address,
                     address);
  }
  if (target.isEmpty() && candidates.size() > 1) {
    setState("choose");
    return;
  }
  if (target.isEmpty() && !candidates.empty())
    target = candidates.first().address().toString();
  int i = devices->findData(target);
  if (i < 1) {
    if (!target.isEmpty()) {
      devices->addItem(previous, target);
      devices->setCurrentIndex(devices->count() - 1);
    }
    failure({stage, target.isEmpty() ? "noBand" : "missingBand"});
    return;
  }
  devices->setCurrentIndex(i);
  stage = "connecting";
  setState("connect");
  watchdog.start(25000);
  connectDevice(candidates[i - 1]);
}
void HeartPage::connectDevice(QBluetoothDeviceInfo device) {
  auto ctl = controller = QLowEnergyController::createCentral(device, this);
  connect(ctl, &QLowEnergyController::errorOccurred, this, [this, ctl](auto e) {
    if (controller == ctl)
      failure(BleDiagnostic::connection(stage, e, ctl->errorString()));
  });
  connect(ctl, &QLowEnergyController::disconnected, this, [this, ctl] {
    if (controller == ctl)
      failure({stage, "disconnected"});
  });
  connect(ctl, &QLowEnergyController::connected, this, [this, ctl] {
    if (controller == ctl) {
      stage = "discovery";
      ctl->discoverServices();
    }
  });
  connect(ctl, &QLowEnergyController::discoveryFinished, this, [this, ctl] {
    if (controller != ctl)
      return;
    service = ctl->createServiceObject(QBluetoothUuid(quint16(0x180d)), ctl);
    if (!service) {
      failure({stage, "noHeartService", "180D"});
      return;
    }
    connect(service, &QLowEnergyService::errorOccurred, this,
            [this](auto e) { failure(BleDiagnostic::service(stage, e)); });
    connect(service, &QLowEnergyService::stateChanged, this, [this](auto s) {
      if (s == QLowEnergyService::RemoteServiceDiscovered)
        subscribe();
    });
    if (service->state() == QLowEnergyService::RemoteServiceDiscovered)
      subscribe();
    else
      service->discoverDetails(QLowEnergyService::SkipValueDiscovery);
  });
  ctl->connectToDevice();
}
void HeartPage::subscribe() {
  stage = "subscribe";
  auto ch = service->characteristic(QBluetoothUuid(quint16(0x2a37)));
  auto descriptor = ch.clientCharacteristicConfiguration();
  if (!ch.isValid() || !descriptor.isValid() ||
      !(ch.properties() & QLowEnergyCharacteristic::Notify)) {
    failure({stage, "noMeasurement", "2A37"});
    return;
  }
  connect(service, &QLowEnergyService::characteristicChanged, this,
          [this, ch](auto changed, QByteArray data) {
            if (changed == ch)
              measurement(data);
          });
  connect(service, &QLowEnergyService::descriptorWritten, this,
          [this, descriptor](auto d, const QByteArray &v) {
            if (d != descriptor || stage != "subscribe")
              return;
            if (v != QLowEnergyCharacteristic::CCCDEnableNotification)
              failure({stage, "subscribeFailed"});
            else
              stage = "first";
          });
  service->writeDescriptor(descriptor,
                           QLowEnergyCharacteristic::CCCDEnableNotification);
}
int HeartPage::decode(const QByteArray &data) {
  if (data.size() < 2)
    return -1;
  if (!(data[0] & 1))
    return quint8(data[1]);
  return data.size() < 3 ? -1
                         : qFromLittleEndian<quint16>(data.constData() + 1);
}
void HeartPage::measurement(const QByteArray &data) {
  auto bpm = decode(data);
  if (!active || bpm < 0 || (state != "connect" && state != "live"))
    return;
  stage = "receiving";
  watchdog.start(10000);
  lastTime = QTime::currentTime().toString("HH:mm:ss");
  setState("live");
  display(QString::number(bpm));
  if (reading)
    reading(bpm);
  double at = chart->seconds();
  chart->prune(at);
  chart->samples.append(QPointF(at, bpm));
  chart->update();
}
