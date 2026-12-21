#include "module/understand.h"
#include "app/local_voice_decision.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

using namespace forevertas::app;

#ifdef FV_PARSE_MEMO
namespace forevertas::language {
void ClearNumberNormalizationMemo();
void ClearFramesMemo();
}
#endif

namespace fvoice {
namespace {
QSet<QString> &Capabilities() { static QSet<QString> names; return names; }
QSet<QString> &ContextFields() { static QSet<QString> names; return names; }
bool &Initialized() { static bool done = false; return done; }

std::string Dump(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString(); }

// Feature detection: an answer that needs a capability this app does not export is not given
// (no partial programs, no options the app cannot run).
bool Supported(const QJsonArray &steps) {
    for (const auto &s : steps)
        if (!Capabilities().contains(s.toObject().value(QStringLiteral("capability")).toString())) return false;
    return true;
}
}  // namespace

std::string Init(const std::string &capabilities) {
    const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(capabilities));
    if (!doc.isObject()) return Dump({{"ok", false}, {"error", "capabilities: not a JSON object"}});
    const auto o = doc.object();
    if (o.value(QStringLiteral("min_interface")).toInt(kInterface) > kInterface)
        return Dump({{"ok", false}, {"error", "capabilities: the app needs a newer interface"}});
    Capabilities().clear();
    for (const auto &c : o.value(QStringLiteral("capabilities")).toArray())
        Capabilities().insert(c.toObject().value(QStringLiteral("name")).toString());
    ContextFields().clear();
    for (const auto &c : o.value(QStringLiteral("context")).toArray())
        ContextFields().insert(c.toObject().value(QStringLiteral("name")).toString());
    Initialized() = true;
    return Dump({{"ok", true}});
}

#ifdef FV_PARSE_MEMO
void ClearParseMemo();  // module/parse_memo.cpp
#endif

std::string Understand(const std::string &request) {
#ifdef FV_PARSE_MEMO
    ClearParseMemo();
    forevertas::language::ClearNumberNormalizationMemo();
    forevertas::language::ClearFramesMemo();
#endif
    auto q = QJsonDocument::fromJson(QByteArray::fromStdString(request)).object();
    q.remove(QStringLiteral("_fv_advertised_post052"));
    QJsonObject post052;
    for (const auto &name : {QStringLiteral("setup.gpu_basic_v1"), QStringLiteral("setup.basic_start_v1"),
                            QStringLiteral("setup.distance_to_finish_configure_v1"),
                            QStringLiteral("search.apply_plan_if_basic_v1")}) {
        if (Capabilities().contains(name)) post052.insert(name, true);
    }
    for (const auto &name : {QStringLiteral("local_gpu_setter_v1"), QStringLiteral("choice_reply_readings_v1")}) {
        if (ContextFields().contains(name)) post052.insert(name, true);
    }
    if (!post052.isEmpty()) q.insert(QStringLiteral("_fv_advertised_post052"), post052);
    QJsonObject r = AnswerLocalVoiceRequest(q);
    if (Initialized()) {
        bool missing = r.value(QStringLiteral("kind")).toString() == u"program" && !Supported(r.value(QStringLiteral("steps")).toArray());
        for (const auto &option : r.value(QStringLiteral("options")).toArray())
            missing = missing || !Supported(option.toObject().value(QStringLiteral("steps")).toArray());
        if (missing) {
            QJsonObject none{{"interface", r.value(QStringLiteral("interface"))}, {"id", r.value(QStringLiteral("id"))},
                             {"context_revision", r.value(QStringLiteral("context_revision"))}, {"kind", "none"},
                             {"reason", "This ForeverTAS cannot do that yet."}};
            r = none;
        }
    }
    r.insert(QStringLiteral("module"), QString::fromLatin1(kModuleVersion));
    return Dump(r);
}

bool HasAdvertisedCapability(const std::string &name) {
    return Initialized() && Capabilities().contains(QString::fromStdString(name));
}

std::string Info() {
    return Dump({{"name", "forevertas-voice"}, {"version", QString::fromLatin1(kModuleVersion)}, {"interface", kInterface},
                 {"requires", QJsonArray{"setup.point_place_v1","setup.target_translate_v1","setup.target_resize_v1","setup.target_radial_v1"}}, {"changelog", "Preview: the understanding of ForeverTAS 0.5.0 as a module."}});
}
}  // namespace fvoice
