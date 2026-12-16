#pragma once
#include <QtWidgets>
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
  Mapping(QJsonObject style, QString source) {
    auto box = new QVBoxLayout(this);
    box->setContentsMargins(8, 6, 8, 6);
    auto row = new QHBoxLayout;
    box->addLayout(row);
    row->addWidget(address, 1);
    address->setStyleSheet(style["INPUT_STYLE"].toString());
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
      auto check = enabled[c] = new QCheckBox(name);
      row->addWidget(check);
      check->setStyleSheet(style["CHECKBOX_STYLE"].toString());
      auto area = new QWidget;
      auto r = new QHBoxLayout(area);
      r->setContentsMargins(0, 0, 0, 0);
      box->addWidget(area);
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
        auto s = range[c][j] = new QSlider(Qt::Horizontal);
        s->setRange(0, 100);
        s->setValue(values[j]);
        s->setStyleSheet(style["SLIDER_STYLE"].toString());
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
  void translate(QJsonObject w) {
    words = w;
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
