#pragma once
#include "uikit.h"
inline QString readFile(QString path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    return {};
  return QString::fromUtf8(f.readAll());
}
inline bool saveFile(QString path, QString data) {
  QSaveFile f(path);
  auto bytes = data.toUtf8();
  return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() &&
         f.commit();
}
struct Mapping : QWidget {
  QLineEdit *address = new QLineEdit;
  QCheckBox *enabled[2];
  QSlider *range[2][2];
  QLabel *label[2], *number[2][2];
  QJsonObject words;
  std::function<void()> edited;
  QPushButton *summary = new QPushButton, *expand = new QPushButton;
  QLabel *percent[2], *basePath = new QLabel;
  QProgressBar *bars[2];
  QWidget *editor = new QWidget;
  std::function<void()> resized;
  explicit Mapping(QString source) {
    auto box = new QVBoxLayout(this);
    box->setContentsMargins(13, 9, 13, 9);
    auto head = new QHBoxLayout;
    box->addLayout(head);
    summary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    summary->setStyleSheet("text-align:left;border:none;background:transparent;"
                           "padding:2px;font-weight:600");
    auto caption = new QVBoxLayout;
    caption->setSpacing(0);
    head->addLayout(caption, 1);
    caption->addWidget(summary);
    basePath->setTextFormat(Qt::PlainText);
    basePath->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    basePath->setStyleSheet(
        "font:12px 'Consolas';color:#a8aeaf;padding-left:2px");
    caption->addWidget(basePath);
    for (int c : {0, 1}) {
      auto column = new QVBoxLayout;
      column->setSpacing(4);
      head->addLayout(column);
      percent[c] = new QLabel;
      percent[c]->setFixedWidth(106);
      column->addWidget(percent[c]);
      bars[c] = new QProgressBar;
      bars[c]->setTextVisible(false);
      bars[c]->setFixedSize(96, 4);
      column->addWidget(bars[c]);
    }
    expand->setFixedWidth(34);
    head->addWidget(expand);
    box->addWidget(editor);
    auto details = new QVBoxLayout(editor);
    details->setContentsMargins(0, 8, 0, 5);
    auto row = new QHBoxLayout;
    details->addLayout(row);
    row->addWidget(address, 1);
    for (auto button : {summary, expand})
      connect(button, &QPushButton::clicked, this,
              [this] { open(editor->isHidden()); });
    open(false);
    auto lines = source.split('\n');
    auto key = lines.takeFirst().trimmed();
    if (key.startsWith('"'))
      key = QJsonDocument::fromJson(("[" + key + "]").toUtf8())
                .array()
                .first()
                .toString();
    else if (key.startsWith('\''))
      key = key.mid(1, key.size() - 2).replace("''", "'");
    address->setText(key);
    connect(address, &QLineEdit::textChanged, this, [this] { edited(); });
    for (int c : {0, 1}) {
      QString name = c ? "B" : "A";
      auto check = enabled[c] = new UiKit::Switch(name);
      row->addWidget(check);

      auto area = new QWidget;
      auto r = new QHBoxLayout(area);
      r->setContentsMargins(0, 0, 0, 0);
      details->addWidget(area);
      label[c] = new QLabel;
      label[c]->setMinimumWidth(80);
      r->addWidget(label[c]);
      int values[] = {0, 100};
      bool active = false;
      for (auto l : lines) {
        l = l.trimmed();
        if (l.startsWith(name + ": "))
          check->setChecked(l.endsWith("true"));
        if (l == "A:" || l == "B:")
          active = l == name + ":";
        if (active && (l.startsWith("min:") || l.startsWith("max:")))
          values[l.startsWith("max")] = l.mid(4).toInt();
      }
      area->setVisible(check->isChecked());
      connect(check, &QCheckBox::toggled, this, [this, area](bool v) {
        area->setVisible(v);
        edited();
      });
      for (int j : {0, 1}) {
        auto s = range[c][j] = new UiKit::Slider;
        s->setRange(0, 100);
        s->setValue(values[j]);
        if (c)
          s->setObjectName("blue");
        r->addWidget(s, 1);
        number[c][j] = new QLabel;
        number[c][j]->setMinimumWidth(70);
        r->addWidget(number[c][j]);
        connect(s, &QSlider::valueChanged, this, [this, c, j](int v) {
          auto other = range[c][1 - j];
          if (j ? v < other->value() : v > other->value())
            other->setValue(v);
          translate(words);
          edited();
        });
      }
    }
  }
  void open(bool show) {
    editor->setVisible(show);
    expand->setText(show ? "−" : "+");
    if (resized)
      resized();
  }
  void translate(QJsonObject w) {
    words = w;
    auto path = address->text();
    summary->setToolTip(path);
    basePath->setText(path.left(path.lastIndexOf('/') + 1));
    basePath->setToolTip(path);
    summary->setText(path.isEmpty() ? w["address_placeholder"].toString()
                                    : path.section('/', -1).replace("&", "&&"));
    for (int c : {0, 1}) {
      const bool active = enabled[c]->isChecked();
      const auto color = active ? UiKit::tone(c).name() : QString("#777c80");
      int low = range[c][0]->value(), high = range[c][1]->value();
      percent[c]->setText(
          QString(c ? "B   " : "A   ") +
          (active ? QString("%1–%2%").arg(low).arg(high) : "—"));
      percent[c]->setStyleSheet("font-weight:600;color:" + color);
      bars[c]->setStyleSheet(
          QString(
              "QProgressBar{border:none;background:#393d40;padding-left:%1px} "
              "QProgressBar::chunk{background:%2}")
              .arg(active ? low * 96 / 100 : 0)
              .arg(color));
      bars[c]->setMaximum(qMax(1, 100 - low));
      bars[c]->setValue(active ? high - low : 0);
    }
    address->setPlaceholderText(w["address_placeholder"].toString());
    for (int i : {0, 1}) {
      label[i]->setText(
          w[i ? "channel_range_b" : "channel_range_a"].toString());
      for (int j : {0, 1})
        number[i][j]->setText(w[j ? "max_value" : "min_value"].toString() +
                              ": " + QString::number(range[i][j]->value()) +
                              "%");
    }
  }
  QString yaml() {
    auto name = QString::fromUtf8(QJsonDocument(QJsonArray{address->text()})
                                      .toJson(QJsonDocument::Compact));
    QString out =
        "- address: " + name.mid(1, name.size() - 2) + "\n  channels:\n";
    for (int c : {0, 1})
      out +=
          QString("    %1: %2\n")
              .arg(c ? "B" : "A", enabled[c]->isChecked() ? "true" : "false");
    out += "  mapping_ranges:\n";
    for (int c : {0, 1})
      out += QString("    %1:\n      max: %2\n      min: %3\n")
                 .arg(c ? "B" : "A")
                 .arg(range[c][1]->value())
                 .arg(range[c][0]->value());
    return out;
  }
};
