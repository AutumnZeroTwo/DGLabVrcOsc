#pragma once
#include <QBluetoothDeviceDiscoveryAgent>
#include <QJsonObject>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QMetaEnum>

// Keep the original Qt detail separate so language changes also refresh errors.
struct BleDiagnostic {
  QString stage, reason, detail;
  bool unconfirmed = false;

  QString message(const QJsonObject &words) const {
    if (reason.isEmpty())
      return {};
    auto dict = words["diagnostic"].toObject();
    auto text = dict[stage].toString(stage) + " · " + dict[reason].toString(reason);
    if (!detail.isEmpty())
      text += " (" + detail.simplified() + ")";
    if (unconfirmed && reason != "zeroFailed")
      text += " " + dict["zeroFailed"].toString();
    return text;
  }

  template<typename T>
  static QString code(T error, QString description = {}) {
    const auto name = QMetaEnum::fromType<T>().valueToKey(int(error));
    auto result = QString("%1 #%2").arg(name ? name : "Qt").arg(int(error));
    if (!description.isEmpty())
      result += ": " + description;
    return result;
  }

  static BleDiagnostic scan(QBluetoothDeviceDiscoveryAgent::Error e, QString description) {
    using D = QBluetoothDeviceDiscoveryAgent;
    QString why = "scanFailed";
    switch (e) {
    case D::PoweredOffError: why = "off"; break;
    case D::InvalidBluetoothAdapterError: why = "adapter"; break;
    case D::UnsupportedDiscoveryMethod:
    case D::UnsupportedPlatformError: why = "unsupported"; break;
    case D::MissingPermissionsError: why = "permission"; break;
    case D::LocationServiceTurnedOffError: why = "location"; break;
    default: break;
    }
    return {"scanStage", why, code(e, description)};
  }

  static BleDiagnostic connection(QString stage, QLowEnergyController::Error e,
                                  QString description) {
    using C = QLowEnergyController;
    QString why = "linkFailed";
    switch (e) {
    case C::InvalidBluetoothAdapterError: why = "adapter"; break;
    case C::AuthorizationError:
    case C::MissingPermissionsError: why = "permission"; break;
    case C::RemoteHostClosedError: why = "remote"; break;
    case C::UnknownRemoteDeviceError: why = "unknownDevice"; break;
    default: break;
    }
    return {stage, why, code(e, description)};
  }

  static BleDiagnostic service(QString stage, QLowEnergyService::ServiceError e) {
    return {stage, e == QLowEnergyService::DescriptorWriteError
                       ? "subscribeFailed" : "serviceFailed", code(e)};
  }
};
