#pragma once
// Module shim: the app's answer check is not part of the module. The codec only registers its decoder with it
// (RegisterLocalVoiceCodec), which the module never calls; this keeps that one declaration.
#include <QJsonObject>
#include <QString>

namespace forevertas::app {
using VoiceArgsDecoder = QString (*)(const QString &capability, const QJsonObject &args);
inline void SetVoiceArgsDecoder(const QString &, VoiceArgsDecoder) {}
}  // namespace forevertas::app
