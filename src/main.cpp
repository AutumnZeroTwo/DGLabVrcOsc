#include "bridge.h"
#include "updater.h"
#include "heart.h"
#include "mapping.h"
#include "qrcodegen.hpp"
#include "singleinstance.h"
#include <QNetworkInterface>
class Window : public QWidget {
public:
  QJsonObject data =
      QJsonDocument::fromJson(readFile(":/data.json").toUtf8()).object();
  QString lang = "zh", error;
  bool started = false;
  int current = 0, fire = -1, origin = 0;
  QStackedWidget *pages = new QStackedWidget;
  QComboBox *language = new QComboBox, *ip = new QComboBox, *wave[2];
  QSpinBox *port = new QSpinBox, *oscPort = new QSpinBox;
  QPushButton *start = new QPushButton;
  QLabel *status = new QLabel, *dot = new QLabel, *side = new QLabel,
         *qr = new QLabel, *levels[4], *panelLabel = new QLabel;
  QWidget *qrCard;
  QSlider *slider[4];
  QCheckBox *chat = new QCheckBox, *gui = new QCheckBox, *panel = new QCheckBox,
            *interaction[2];
  QListWidget *list = new QListWidget;
  QList<Mapping *> rows;
  QTimer modeHold, chatHold;
  QElapsedTimer panelCooldown[2];
  QTimer chatTimer;
  int bpm = -1;
  bool chatVisible = false;
  QString heartParameter = "HeartRate";
  bool sendBpm = false;
  QLabel *sidebarHeart = new QLabel;
  int sourceMask = 0;
  Bridge bridge;
  HeartPage *heart = nullptr;
  QTimer scanGuard;
  Updater updater{this};
  void showEvent(QShowEvent *event) override {
    QWidget::showEvent(event);
    QTimer::singleShot(0, &updater, &Updater::showPending);
  }
  void restore() {
    setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
  }
  void closeEvent(QCloseEvent *event) override {
    launchScan = false;
    if (started)
      start->click();
    if (heart->trayAvailable()) {
      event->ignore();
      hide();
    } else
      QWidget::closeEvent(event);
  }
  void requestScan() {
    if (scanner.isActive())
      return;
    scanGuard.start(16000);
    scanner.start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
  }
  BleDiagnostic issue;
  void scanFailed(BleDiagnostic reason) {
    scanGuard.stop();
    if (scanning) {
      launchScan = false;
      scanning = false;
      issue = reason;
      updateStatus();
    }
    if (heart->waiting)
      heart->failure(reason);
  }
  QComboBox *mode = new QComboBox, *devices = new QComboBox;
  QWidget *webFields = new QWidget, *bleFields = new QWidget;
  QSpinBox *caps[2] = {new QSpinBox, new QSpinBox};
  QPushButton *scanBle = new QPushButton;
  QPushButton *bindDevice = new QPushButton, *forget = new QPushButton;
  QLabel *binding = new QLabel;
  QString bound, pendingBind;
  bool launchScan = false;
  QBluetoothDeviceDiscoveryAgent scanner;
  bool scanning = false;
  int power = -1;
  QString notice;
  bool bluetooth() const { return mode->currentIndex() == 1; }
  ~Window() {
    heart->reading = {};
    chatTimer.stop();
    if (chatVisible)
      bridge.chat("");
    chatVisible = false;
    chat->blockSignals(true);
    chat->setChecked(false);
    heart->stop();
    scanner.disconnect(this);
    scanner.stop();
    if (started)
      bridge.stop();
  }
  QString t(QString path) {
    QJsonValue v = data[lang];
    for (auto key : path.split('.'))
      v = v.toObject()[key];
    return v.toString(path);
  }
  QString style(QString group, QString name) {
    return data[group].toObject()[name + "_STYLE"].toString();
  }
  template <class T>
  T *bindText(T *w, QString key, QString prefix = "", QString suffix = "") {
    w->setProperty("key", key);
    w->setProperty("prefix", prefix);
    w->setProperty("suffix", suffix);
    return w;
  }
  QVBoxLayout *page() {
    auto w = new QWidget;
    pages->addWidget(w);
    auto layout = new QVBoxLayout(w);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    return layout;
  }
  void line(QVBoxLayout *l) {
    auto w = new QFrame;
    w->setFixedHeight(1);
    w->setStyleSheet("background:#444");
    l->addWidget(w);
  }
  QVBoxLayout *card(QVBoxLayout *parent, QString title = "") {
    auto w = new QFrame;
    w->setObjectName("card");
    parent->addWidget(w);
    auto l = new QVBoxLayout(w);
    l->setContentsMargins(14, 12, 14, 12);
    l->setSpacing(8);
    if (!title.isEmpty()) {
      auto h = bindText(new QLabel, title);
      h->setStyleSheet("color:white;font-size:16px;font-weight:bold");
      l->addWidget(h);
      line(l);
    }
    return l;
  }
  void field(QVBoxLayout *l, QString key, QWidget *w, QString prefix = "") {
    auto r = new QHBoxLayout;
    l->addLayout(r);
    auto label = bindText(new QLabel, key, prefix, ":");
    label->setMinimumWidth(prefix.isEmpty() ? 110 : 120);
    r->addWidget(label);
    r->addWidget(w, 1);
    w->setStyleSheet(
        style(prefix.isEmpty() ? "network" : "controller", "VALUE"));
  }
  Window() {
    setWindowIcon(QIcon(":/DGLabVrcOsc.ico"));
    setGeometry(300, 300, 860, 600);
    setObjectName("window");
    setStyleSheet(R"(
 QWidget#window,QStackedWidget{background:#1e1e1e}
 QFrame#card{background:#2d2d30;border-radius:10px}
 QLabel{color:#aaa;background:transparent;font-size:12px}
 QFrame#sidebar{background:#2b2d30;border-right:1px solid #1e1e1e}
 QPushButton#nav{color:#c8c8c8;background:transparent;border:none;border-radius:6px;text-align:left;padding-left:16px;margin:2px 8px;font:10pt 'Segoe UI'}
 QPushButton#nav:hover{background:#3c3f43;color:white}
 QPushButton#nav:checked{background:#007acc;color:white}
 )");
    auto root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto bar = new QFrame;
    bar->setObjectName("sidebar");
    bar->setFixedWidth(180);
    root->addWidget(bar);
    root->addWidget(pages, 1);
    auto menu = new QVBoxLayout(bar);
    menu->setContentsMargins(0, 12, 0, 12);
    menu->setSpacing(4);
    auto title = new QLabel("DGLabVrcOsc");
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(
        "color:white;padding:8px 0 16px;font:bold 14pt 'Segoe UI'");
    menu->addWidget(title);
    auto group = new QButtonGroup(this);
    for (int i : {0, 1, 2, 3}) {
      auto b = bindText(new QPushButton,
                        QStringList{"main.tabs.network", "main.tabs.controller",
                                    "main.tabs.osc", "main.tabs.heart"}[i],
                        QStringList{"  🌐  ", "  🎮  ", "  📡  ", "  ♥  "}[i]);
      b->setObjectName("nav");
      b->setFixedHeight(40);
      b->setCheckable(true);
      b->setChecked(i == 0);
      b->setCursor(Qt::PointingHandCursor);
      group->addButton(b, i);
      menu->addWidget(b);
    }
    connect(group, &QButtonGroup::idClicked, pages,
            &QStackedWidget::setCurrentIndex);
    connect(pages, &QStackedWidget::currentChanged, group, [group](int i) {
      if (auto b = group->button(i))
        b->setChecked(true);
    });
    menu->addStretch();
    auto state = new QHBoxLayout;
    state->setContentsMargins(12, 0, 10, 4);
    state->setSpacing(4);
    dot->setFixedSize(10, 10);
    state->addWidget(dot);
    state->addWidget(side, 1);
    sidebarHeart->setStyleSheet("color:#42dfbf;font:bold 11px 'Segoe UI'");
    state->addWidget(sidebarHeart);
    sidebarHeart->hide();
    menu->addLayout(state);
    line(menu);
    auto bottom = new QVBoxLayout;
    bottom->setContentsMargins(12, 4, 12, 0);
    menu->addLayout(bottom);
    bottom->addWidget(bindText(new QLabel, "main.language"));
    language->addItems({"English", "中文", "日本語"});
    language->setStyleSheet(style("network", "VALUE"));
    bottom->addWidget(language);
    auto about = new QPushButton("v" DGLAB_VERSION "  Autumn零二");
    about->setStyleSheet(
        "QPushButton{color:#888;background:transparent;border:none;padding:6px;"
        "font-size:11px} QPushButton:hover{color:white}");
    bottom->addWidget(about);
    updater.translate = [this](QString key) { return t(key); };
    connect(about, &QPushButton::clicked, this, [this] {
      QMessageBox box(QMessageBox::Information, t("main.about.title"),
          QString("<h2>DGLabVrcOsc</h2>v" DGLAB_VERSION
                  " · Autumn零二<br>C++17 / Qt %1 · "
                  "BSD-3-Clause")
              .arg(qVersion()), QMessageBox::Ok, this);
      auto check = box.addButton(t("main.update.check"), QMessageBox::ActionRole);
      box.exec();
      if (box.clickedButton() == check)
        updater.check(true);
    });
    network();
    controls();
    mappings();
    heart = new HeartPage(
        this, [this] { restore(); }, data);
    heart->requestScan = [this] { requestScan(); };
    setupSharing();
    pages->addWidget(heart);
    connect(language, &QComboBox::currentIndexChanged, this, [this](int i) {
      lang = QStringList{"en", "zh", "ja"}[i];
      translate();
      saveSettings();
    });
    setupBridge();
    auto stopBle = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(stopBle, &QShortcut::activated, this, [this] {
      if (bluetooth() && started)
        start->click();
      else
        launchScan = false;
    });
    translate();
  }
  void saveSettings() {
    if (!saveFile("settings.yml",
                  QString("interface: %1\nip: %2\nlanguage: %3\nosc_port: "
                          "%4\nport: %5\nosc_lan: %6\nmode: %7\nble_a: "
                          "%8\nble_b: %9\nble_device: %10\nheart_osc: "
                          "%11\nheart_parameter: %12\n")
                      .arg(ip->currentText().section(": ", 0, 0),
                           ip->currentData().toString(), lang)
                      .arg(oscPort->value())
                      .arg(port->value())
                      .arg(bridge.lanOsc ? "true" : "false")
                      .arg(bluetooth() ? "ble" : "ws")
                      .arg(caps[0]->value())
                      .arg(caps[1]->value())
                      .arg(bound.isEmpty() ? "null" : bound)
                      .arg(sendBpm ? "true" : "false")
                      .arg(heartParameter)))
      QMessageBox::warning(this, "DG-LAB", "settings.yml 写入失败");
  }
  void network() {
    auto root = page();
    auto l = card(root, "network_tab.title");
    QMap<QString, QString> cfg;
    for (auto s : readFile("settings.yml").split('\n'))
      cfg[s.section(':', 0, 0)] = s.section(':', 1).trimmed();
    heartParameter = cfg.value("heart_parameter", "HeartRate");
    sendBpm = cfg.value("heart_osc") == "true";
    int idx = QStringList{"en", "zh", "ja"}.indexOf(cfg["language"]);
    language->setCurrentIndex(idx < 0 ? 1 : idx);
    if (idx >= 0)
      lang = cfg["language"];
    for (auto n : QNetworkInterface::allInterfaces()) {
      if (!n.flags().testFlag(QNetworkInterface::IsUp))
        continue;
      for (auto a : n.addressEntries())
        if (a.ip().protocol() == QAbstractSocket::IPv4Protocol &&
            !a.ip().isLoopback())
          ip->addItem(n.humanReadableName() + ": " + a.ip().toString(),
                      a.ip().toString());
    }
    ip->addItem("Loopback: 127.0.0.1", "127.0.0.1");
    int index = ip->findData(cfg["ip"]);
    if (index < 0)
      index = ip->findText("192.168.", Qt::MatchContains);
    ip->setCurrentIndex(qMax(0, index));
    for (auto w : {port, oscPort})
      w->setRange(1024, 65535);
    bridge.lanOsc = cfg["osc_lan"] == "true";
    port->setValue(cfg.value("port", "5678").toInt());
    oscPort->setValue(cfg.value("osc_port", "9001").toInt());
    mode->addItems({"WebSocket", "BLE"});
    mode->setCurrentIndex(1);
    field(l, "ble.mode", mode);
    l->addWidget(webFields);
    auto web = new QVBoxLayout(webFields);
    web->setContentsMargins(0, 0, 0, 0);
    web->setSpacing(8);
    field(web, "network_tab.interface", ip);
    field(web, "network_tab.websocket_port", port);

    auto hint = bindText(new QLabel, "network_tab.hint_same_subnet");
    hint->setStyleSheet(style("network", "HINT"));
    web->addWidget(hint);
    setupBle(l, cfg);
    field(l, "network_tab.osc_port", oscPort);
    line(l);
    auto r = new QHBoxLayout;
    l->addLayout(r);
    r->addWidget(bindText(new QLabel, "network_tab.status", "", ":"));
    r->addWidget(status, 1);
    start->setStyleSheet(style("network", "CONNECT_BTN"));
    l->addWidget(start);
    auto q = card(root);
    q->setContentsMargins(14, 10, 14, 10);
    q->setSpacing(6);
    qrCard = q->parentWidget();
    qrCard->hide();
    auto h = bindText(new QLabel, "network_tab.scan_qr");
    h->setStyleSheet("color:white;font:bold 14px");
    q->addWidget(h);
    qr->setFixedSize(172, 172);
    q->addWidget(qr, 0, Qt::AlignCenter);
    auto scan = bindText(new QLabel, "network_tab.scan_hint");
    scan->setAlignment(Qt::AlignCenter);
    scan->setWordWrap(true);
    scan->setStyleSheet(style("network", "HINT"));
    q->addWidget(scan);
    root->addStretch();
    connect(start, &QPushButton::clicked, this, [this] {
      issue = {};
      error.clear();
      notice.clear();
      if (started) {
        if (!bridge.stop())
          issue = {"transfer", "zeroFailed"};
        else if (bluetooth())
          notice = "ble.cooldown";
        resetConnection();
        return;
      }
      if (bluetooth()) {
        if (devices->currentIndex() < 0)
          return;
        started = true;
        saveSettings();
        updateStatus();
        bridge.startBle(devices->currentData().value<QBluetoothDeviceInfo>(),
                        caps[0]->value(), caps[1]->value(), oscPort->value());
        return;
      }
      auto url = bridge.start(ip->currentData().toString(), port->value(),
                              oscPort->value(), error);
      if (url.isEmpty()) {
        updateStatus();
        return;
      }
      started = true;
      saveSettings();

      ip->setEnabled(false);
      port->setEnabled(false);
      oscPort->setEnabled(false);
      auto code = qrcodegen::QrCode::encodeText(url.toUtf8().constData(),
                                                qrcodegen::QrCode::Ecc::LOW);
      QPixmap pix(qr->size());
      pix.fill(Qt::white);
      QPainter p(&pix);
      int n = code.getSize(), unit = pix.width() / (n + 4),
          offset = (pix.width() - n * unit) / 2;
      for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
          if (code.getModule(x, y))
            p.fillRect(offset + x * unit, offset + y * unit, unit, unit,
                       Qt::black);
      p.end();
      qr->setPixmap(pix);
      qrCard->show();
      updateStatus();
    });
  }
  void resetConnection() {
    started = false;
    power = -1;

    qrCard->hide();
    ip->setEnabled(true);
    port->setEnabled(true);
    pendingBind.clear();
    updateStatus();
  }
  void setupBle(QVBoxLayout *layout, const QMap<QString, QString> &cfg) {
    layout->addWidget(bleFields);
    auto l = new QVBoxLayout(bleFields);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(8);
    auto row = new QHBoxLayout;
    l->addLayout(row);
    auto title = bindText(new QLabel, "ble.device", "", ":");
    title->setMinimumWidth(110);
    row->addWidget(title);
    devices->setStyleSheet(style("network", "VALUE"));
    row->addWidget(devices, 1);
    scanBle->setStyleSheet(style("network", "CONNECT_BTN"));
    row->addWidget(bindText(scanBle, "ble.scan"));
    QBluetoothAddress address(cfg["ble_device"]);
    if (!address.isNull())
      bound = address.toString();
    auto pairRow = new QHBoxLayout;
    l->addLayout(pairRow);
    pairRow->addWidget(binding, 1);
    for (auto b : {bindDevice, forget}) {
      pairRow->addWidget(b);
      b->setStyleSheet(style("osc", "REMOVE_BUTTON"));
    }
    bindText(bindDevice, "ble.bind");
    bindText(forget, "ble.forget");
    connect(bindDevice, &QPushButton::clicked, this, [this] {
      if (started || scanning || selectedAddress().isEmpty())
        return;
      pendingBind = selectedAddress();
      start->click();
    });
    connect(forget, &QPushButton::clicked, this, [this] {
      bound.clear();
      notice.clear();
      saveSettings();
      updateStatus();
    });
    connect(devices, &QComboBox::currentIndexChanged, this,
            [this] { updateStatus(); });
    for (int i : {0, 1}) {
      caps[i]->setRange(0, 200);
      caps[i]->setValue(cfg.value(i ? "ble_b" : "ble_a", "50").toInt());
      field(l, "ble.limit", caps[i], i ? "B " : "A ");
      caps[i]->setStyleSheet(style("network", "VALUE"));
      connect(caps[i], &QSpinBox::valueChanged, this, &Window::saveSettings);
    }
    auto hint = bindText(new QLabel, "ble.hint");
    hint->setWordWrap(true);
    l->addWidget(hint);
    connect(mode, &QComboBox::currentIndexChanged, this, [this] {
      launchScan = false;
      issue = {};
      error.clear();
      notice.clear();
      updateStatus();
      saveSettings();
    });
    bridge.bleError = [this](BleDiagnostic msg) {
      issue = msg;
      resetConnection();
    };
    bridge.battery = [this](int v) {
      power = v;
      updateStatus();
    };
    scanner.setLowEnergyDiscoveryTimeout(6000);
    connect(scanBle, &QPushButton::clicked, this, [this] {
      scanning = true;
      devices->clear();
      issue = {};
      error.clear();
      notice.clear();
      updateStatus();
      requestScan();
    });
    scanGuard.setSingleShot(true);
    connect(&scanGuard, &QTimer::timeout, this, [this] {
      scanner.stop();
      scanFailed({"scanStage", "timeout"});
    });
    connect(&scanner, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this,
            [this](auto e) {
              scanFailed(BleDiagnostic::scan(e, scanner.errorString()));
            });
    connect(&scanner, &QBluetoothDeviceDiscoveryAgent::finished, this, [this] {
      scanGuard.stop();
      const auto found = scanner.discoveredDevices();
      if (scanning)
        finishScan(found);
      if (heart->waiting)
        heart->scanned(found);
    });
  }
  QString selectedAddress() const {
    auto addr = devices->currentData().value<QBluetoothDeviceInfo>().address();
    return addr.isNull() ? QString() : addr.toString();
  }
  void startup() {
    if (bluetooth() && !started && !scanning) {
      launchScan = true;
      scanBle->click();
    }
  }
  void finishScan(const QList<QBluetoothDeviceInfo> &found) {
    bool reconnect =
        std::exchange(launchScan, false) && bluetooth() && !started;
    int match = -1;
    for (const auto &info : found) {
      const auto model = identifyCoyote(info.name());
      if (model == CoyoteModel::Unknown || info.address().isNull() ||
          !(info.coreConfigurations() &
            QBluetoothDeviceInfo::LowEnergyCoreConfiguration))
        continue;
      auto addr = info.address().toString();
      if (addr == bound)
        match = devices->count();
      const auto label = model == CoyoteModel::V2 ? "2.0" : "3.0";
      devices->addItem(QString("DG-LAB %1 · %2 · %3").arg(label, info.name(), addr),
                       QVariant::fromValue(info));
    }
    scanning = false;
    if (match >= 0)
      devices->setCurrentIndex(match);
    else if (!bound.isEmpty()) {
      devices->setCurrentIndex(-1);
      notice = "ble.missing";
    } else if (!devices->count())
      notice = "ble.empty";
    else
      devices->setCurrentIndex(0);
    updateStatus();
    if (reconnect && match >= 0)
      start->click();
  }
  void controls() {
    auto root = page();
    auto l = card(root, "controller_tab.title");
    for (int i : {0, 1, 2, 3}) {
      if (i == 2) {
        line(l);
        l->addWidget(bindText(chat, "controller_tab.enable_chatbox"));
        for (int c : {0, 1}) {
          wave[c] = new QComboBox;
          for (auto name : data["waves"].toArray())
            wave[c]->addItem(name.toString());
          field(l, "controller_tab.waveform", wave[c], c ? "B " : "A ");
          connect(wave[c], &QComboBox::currentIndexChanged, this,
                  [this, c] { sendWave(c); });
        }
        line(l);
      }
      levels[i] = new QLabel;
      levels[i]->setStyleSheet("color:#e0e0e0;font-size:13px");
      l->addWidget(levels[i]);
      auto s = slider[i] = new QSlider(Qt::Horizontal);
      s->setStyleSheet(style("controller", "SLIDER"));
      s->setRange(i < 2 ? 0 : i == 2 ? 5 : 1, i == 3 ? 50 : 100);
      s->setValue(i < 2 ? 0 : i == 2 ? 30 : 5);
      l->addWidget(s);
      connect(s, &QSlider::valueChanged, this, [this, i, s](int v) {
        if (i < 2 && gui->isChecked())
          bridge.strength(i, v);
        if (s->isSliderDown())
          QToolTip::showText(QCursor::pos(), QString::number(v), s);
        updateLabels();
      });
    }
    auto cmd = card(root, "controller_tab.command_sources");
    cmd->addWidget(bindText(gui, "controller_tab.enable_gui_control"));
    auto r = new QHBoxLayout;
    cmd->addLayout(r);
    r->addWidget(bindText(panel, "controller_tab.enable_soundpad"));
    r->addWidget(panelLabel);
    r->addStretch();
    line(cmd);
    cmd->addWidget(
        bindText(new QLabel, "controller_tab.enable_interaction", "", ":"));
    r = new QHBoxLayout;
    cmd->addLayout(r);
    for (int c : {0, 1}) {
      interaction[c] = bindText(
          new QCheckBox, "controller_tab.interaction_control", c ? "B " : "A ");
      r->addWidget(interaction[c]);
    }
    r->addStretch();
    for (auto w : {chat, gui, panel, interaction[0], interaction[1]}) {
      w->setStyleSheet(style("controller", "CHECKBOX"));
      w->setChecked(w != chat);
    }
    root->addStretch();
    connect(gui, &QCheckBox::toggled, this, [this](bool on) {
      for (int i : {0, 1})
        slider[i]->setEnabled(on);
    });

    connect(panel, &QCheckBox::toggled, this, [this](bool on) {
      if (!on) {
        modeHold.stop();
        chatHold.stop();
        if (fire >= 0)
          bridge.strength(fire, origin);
        fire = -1;
      }
    });
  }
  void saveMappings() {
    QString s;
    for (auto m : rows)
      s += m->yaml();
    if (!saveFile("osc_addresses.yml", s.isEmpty() ? "[]\n" : s))
      QMessageBox::warning(this, "DG-LAB", "osc_addresses.yml 写入失败");
  }
  void addRow(QString source) {
    auto m = new Mapping(data["osc"].toObject(), source);
    rows.append(m);
    m->translate(data[lang].toObject()["osc_tab"].toObject());
    auto item = new QListWidgetItem(list);
    list->setItemWidget(item, m);
    item->setSizeHint(m->sizeHint() + QSize(0, 24));
    m->edited = [this, m, item] {
      item->setSizeHint(m->sizeHint() + QSize(0, 24));
      saveMappings();
    };
  }
  void mappings() {
    auto l = card(page());
    l->addWidget(list, 1);
    list->setStyleSheet(style("osc", "LIST"));
    list->setSpacing(3);
    auto row = new QHBoxLayout;
    l->addLayout(row);
    auto add = bindText(new QPushButton, "osc_tab.add"),
         remove = bindText(new QPushButton, "osc_tab.remove");
    add->setStyleSheet(style("osc", "ADD_BUTTON"));
    remove->setStyleSheet(style("osc", "REMOVE_BUTTON"));
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch();
    QString file = "osc_addresses.yml";
    if (!QFile::exists(file))
      file = ":/" + file;
    auto entries = readFile(file).split(QRegularExpression("(?m)^- address:"));
    for (int i = 1; i < entries.size(); i++)
      addRow(entries[i]);
    connect(add, &QPushButton::clicked, this, [this] {
      addRow("");
      list->setCurrentRow(rows.size() - 1);
      list->scrollToBottom();
      rows.last()->address->setFocus();
      saveMappings();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
      int i = list->currentRow();
      if (i < 0)
        return;
      rows.removeAt(i);
      delete list->takeItem(i);
      saveMappings();
    });
  }
  void translate() {
    setWindowTitle(t("main.title"));
    if (heart)
      heart->translate(data[lang].toObject()["heart"].toObject());
    for (auto w : findChildren<QWidget *>()) {
      if (!w->property("key").isValid())
        continue;
      auto str = w->property("prefix").toString() +
                 t(w->property("key").toString()) +
                 w->property("suffix").toString();
      w->setProperty("text", str);
    }
    for (auto m : rows)
      m->translate(data[lang].toObject()["osc_tab"].toObject());
    updateStatus();
    updateLabels();
  }
  void updateStatus() {
    auto on = bridge.ready;
    pages->widget(1)->setEnabled(bridge.outputEnabled());
    webFields->setVisible(!bluetooth());
    bleFields->setVisible(bluetooth());
    mode->setEnabled(!started);
    oscPort->setEnabled(!started);
    webFields->setEnabled(!started);
    bleFields->setEnabled(!started && !scanning);
    binding->setText(bound.isEmpty() ? t("ble.none")
                                     : t("ble.bound") + "  " + bound);
    bindDevice->setEnabled(!selectedAddress().isEmpty() &&
                           selectedAddress() != bound);
    forget->setEnabled(!bound.isEmpty());
    devices->setPlaceholderText(t("ble.choose"));
    mode->setItemText(1, t("ble.name"));
    start->setEnabled(started || !bluetooth() ||
                      (!scanning && devices->currentIndex() >= 0));
    start->setText(t(started       ? "ble.stop"
                     : bluetooth() ? "ble.link"
                                   : "network_tab.generate_qr"));
    const bool hasIssue = bluetooth() && !issue.reason.isEmpty();
    QString state = hasIssue          ? "error"
                    : on                ? "online"
                    : started         ? "connecting"
                    : error.isEmpty() ? "offline"
                                      : "error";
    status->setText(t("network_tab." + state) +
                    (error.isEmpty() ? "" : " " + error));
    if (bluetooth()) {
      if (scanning)
        status->setText(t("ble.search"));
      else if (started && !on)
        status->setText(t("ble.wait"));
      else if (!notice.isEmpty())
        status->setText(t(notice));
      if (on)
        status->setText(status->text() + " · " + t("ble.active"));
      if (on && power >= 0)
        status->setText(status->text() + "  ·  " + t("ble.battery") + " " +
                        QString::number(power) + "%");
    }
    status->setTextFormat(Qt::PlainText);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (hasIssue)
      status->setText(issue.message(data[lang].toObject()["heart"].toObject()));
    status->setWordWrap(true);
    status->setStyleSheet(data["network"]
                              .toObject()["STATUS_TEXT_" + state.toUpper()]
                              .toString());
    dot->setStyleSheet(QString("border-radius:5px;background:") +
                       (on ? "#2ecc71" : "#e74c3c"));
    QString sidebarStatus =
        t(on ? "main.status.online" : "main.status.offline");
    if (on && bridge.ble && power >= 0)
      sidebarStatus += QString(" · %1%").arg(power);
    side->setText(sidebarStatus);
    side->setStyleSheet(QString("font-size:11px;color:") +
                        (on ? "#2ecc71" : "#888"));
  }
  void updateLabels() {
    for (int i : {0, 1})
      levels[i]->setText(QString(i ? "B " : "A ") +
                         t("controller_tab.intensity") +
                         QString(": %1 / %2")
                             .arg(slider[i]->value())
                             .arg(slider[i]->maximum()));
    for (int i : {2, 3})
      levels[i]->setText(t(i == 2 ? "controller_tab.strength_step"
                                  : "controller_tab.adjust_step") +
                         ": " + QString::number(slider[i]->value()));
    panelLabel->setText(t("controller_tab.current_panel") + ": " +
                        (bridge.ready ? QString(current ? "B" : "A")
                                      : t("controller_tab.not_set")));
  }
  void sendWave(int c) {
    bridge.pulse(
        c, data["samples"].toArray().at(wave[c]->currentIndex()).toArray());
  }
  QString chatText() const {
    QStringList lines;
    QStringList title;
    if (bpm >= 0)
      title << QString("♥ %1 BPM").arg(bpm);
    if (bridge.ready) {
      title << (bridge.ble && power >= 0 ? QString("DG-LAB %1%").arg(power)
                                         : QString("DG-LAB"));
    }
    if (!title.isEmpty())
      lines << title.join("   ·   ");
    if (bridge.ready) {
      auto words = data[lang].toObject()["heart"].toObject();
      for (int c : {0, 1}) {
        auto label = QString(c ? "B" : "A");
        if (c == current)
          label = "[" + label + "]";
        lines << QString("%1  %2/%3  ·  %4  ·  %5")
                     .arg(label)
                     .arg(bridge.value[c])
                     .arg(bridge.limit[c])
                     .arg(words[interaction[c]->isChecked() ? "contact" : "pad"]
                              .toString(),
                          wave[c]->currentText());
      }
      lines << words["steps"]
                   .toString()
                   .arg(slider[3]->value())
                   .arg(slider[2]->value());
    }
    return lines.join('\n');
  }
  void publishChat() {
    const QString text = chat->isChecked() ? chatText() : QString();
    if (!text.isEmpty() || chatVisible)
      bridge.chat(text);
    chatVisible = !text.isEmpty();
  }
  void sourcesChanged() {
    int mask = (bridge.ready ? 1 : 0) | (bpm >= 0 ? 2 : 0);
    if (sourceMask == mask)
      return;
    sourceMask = mask;
    if (chat->isChecked()) {
      publishChat();
      chatTimer.start(3000);
    }
  }
  void publishHeart() {
    if (!sendBpm || bpm < 0 ||
        heart->oscName->text().trimmed() != heartParameter)
      return;
    bridge.sendHeart(HeartPage::address(heartParameter), bpm);
  }
  void setupSharing() {
    heart->oscName->setText(heartParameter);
    heart->oscEnabled->setChecked(sendBpm);
    connect(heart->oscName, &QLineEdit::editingFinished, this, [this] {
      heartParameter = heart->oscName->text().trimmed();
      saveSettings();
      publishHeart();
    });
    connect(heart->oscEnabled, &QCheckBox::toggled, this, [this](bool enabled) {
      sendBpm = enabled;
      saveSettings();
      publishHeart();
    });
    connect(heart->chatEnabled, &QCheckBox::toggled, chat,
            &QCheckBox::setChecked);
    connect(chat, &QCheckBox::toggled, this, [this](bool on) {
      heart->chatEnabled->setChecked(on);
      if (on)
        chatTimer.start(3000);
      else
        chatTimer.stop();
      publishChat();
    });
    connect(&chatTimer, &QTimer::timeout, this, &Window::publishChat);
    heart->reading = [this](int value) {
      bpm = value;
      sidebarHeart->setText(bpm >= 0 ? QString("♥ %1").arg(bpm) : QString());
      sidebarHeart->setToolTip(bpm >= 0 ? QString("%1 BPM").arg(bpm)
                                        : QString());
      sidebarHeart->setVisible(bpm >= 0);
      publishHeart();
      sourcesChanged();
    };
  }
  void setupBridge() {
    connect(ip, &QComboBox::currentIndexChanged, this, &Window::saveSettings);
    for (auto w : {port, oscPort})
      connect(w, &QSpinBox::valueChanged, this, &Window::saveSettings);
    for (auto timer : {&modeHold, &chatHold})
      timer->setSingleShot(true);
    connect(&modeHold, &QTimer::timeout, this, [this] {
      interaction[modeHold.property("channel").toInt()]->toggle();
    });
    connect(&chatHold, &QTimer::timeout, chat, &QCheckBox::toggle);
    bridge.changed = [this] {
      if (bridge.ble && bridge.ready && !pendingBind.isEmpty()) {
        bound = std::exchange(pendingBind, QString());
        saveSettings();
      }
      if (!bridge.outputEnabled()) {
        fire = -1;
        modeHold.stop();
        chatHold.stop();
      } else {

        for (int i : {0, 1}) {
          QSignalBlocker block(slider[i]);
          slider[i]->setMaximum(bridge.limit[i]);
          if (!slider[i]->isSliderDown())
            slider[i]->setValue(bridge.value[i]);
        }
      }
      updateStatus();
      updateLabels();
      sourcesChanged();
    };
    bridge.refreshPulse = [this] {
      sendWave(0);
      sendWave(1);
    };
    bridge.osc = [this](QString path, double value) {
      QString prefix = "/avatar/parameters/SoundPad/";
      if (path.startsWith(prefix) && panel->isChecked()) {
        soundpad(path.mid(prefix.size()), value);
        return;
      }
      for (auto m : rows)
        if (m->address->text() == path)
          for (int c : {0, 1}) {
            if (!interaction[c]->isChecked() || !m->enabled[c]->isChecked())
              continue;
            int low = m->range[c][0]->value(), high = m->range[c][1]->value();
            bridge.strength(c,
                            int((low + (high - low) * qBound(0., value, 1.)) *
                                bridge.limit[c] / 100));
          }
    };
  }
  void soundpad(QString key, double v) {
    if (key == "Page") {
      current = v > 1;
      updateLabels();
      return;
    }
    if (key == "Volume") {
      slider[2]->setValue(int(qBound(0., v, 1.) * 100));
      return;
    }
    if (!key.startsWith("Button/"))
      return;
    int i = key.mid(7).toInt();
    if (i == 1 || i == 6) {
      auto timer = i == 1 ? &modeHold : &chatHold;
      if (v) {
        timer->setProperty("channel", current);
        timer->start(1000);
      } else
        timer->stop();
      return;
    }
    if (i == 5) {
      if (v && fire < 0) {
        fire = current;
        origin = bridge.value[current];
        bridge.strength(current, origin + slider[2]->value());
      } else if (!v && fire >= 0) {
        bridge.strength(fire, origin);
        fire = -1;
      }
      return;
    }
    if (!v)
      return;
    if (i == 2) {
      if (fire == current)
        fire = -1;
      bridge.strength(current, 0);
    }
    if (i == 3 || i == 4) {
      auto &cooldown = panelCooldown[i - 3];
      if (cooldown.isValid() && cooldown.elapsed() < 100)
        return;
      cooldown.start();
    }
    if (i == 3 || i == 4)
      bridge.strength(current, bridge.value[current] +
                                   (i == 3 ? -1 : 1) * slider[3]->value());
    if (i >= 7 && i <= 22)
      wave[current]->setCurrentIndex(i - 7);
  }
};
static int run(QApplication &app) {
  SingleInstance instance;
  const auto result = instance.acquire("DGLabVrcOsc");
  if (result == SingleInstance::Secondary)
    return 0;
  if (result == SingleInstance::Failed) {
    QMessageBox::critical(
        nullptr, "DGLabVrcOsc",
        "无法创建单实例锁或本地通信通道，请检查用户目录权限。");
    return 1;
  }
  QDir::setCurrent(QCoreApplication::applicationDirPath());
  Window window;
  QObject::connect(&app, &QCoreApplication::aboutToQuit, &window, [&window] {
    if (window.bridge.ble)
      window.start->click();
  });
  instance.activate = [&window] { window.restore(); };
  bool background = app.arguments().contains("--tray");
  if (background)
    window.pages->setCurrentIndex(3);
  if (!background || !window.heart->trayAvailable())
    window.show();
  QTimer::singleShot(0, &window, [&window, background] {
    if (!background)
      window.startup();
    window.heart->start();
  });
  return app.exec();
}

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  app.setApplicationName("DGLabVrcOsc");
  app.setApplicationVersion(DGLAB_VERSION);
  const int result = run(app);
  return result ? result : Updater::restart();
}
