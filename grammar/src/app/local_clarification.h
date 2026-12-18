#pragma once
#include <QString>
namespace forevertas::language {
// Non-executing, native clarification for recognizable requests missing a
// required object/value/referent. Empty string means unsupported, not an
// excuse to guess or to ask a generic question for every refusal.
QString ClarifyCommand(const QString &utterance);
// Structural: a request cut off where a value must follow ("set the box size to", "box target at"), or whose
// object is only a pointer to nothing ("draw that one"). Asked before anything is parsed; empty = not such a request.
QString ClarifyStructure(const QString &utterance);
}
