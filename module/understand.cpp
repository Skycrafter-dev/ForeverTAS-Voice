#include "module/understand.h"
#include "module/post052_features.h"
#include "app/local_voice_decision.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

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
QJsonObject &CapabilityDescriptors() { static QJsonObject descriptors; return descriptors; }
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

// More steps than the app accepts in one answer, in the program, in an option or to bind.
bool TooManySteps(const QJsonObject &r) {
    const auto over = [](const QJsonValue &steps) { return steps.toArray().size() > kMostSteps; };
    bool any = over(r.value(QStringLiteral("steps"))) || over(r.value(QStringLiteral("intents")));
    for (const auto &option : r.value(QStringLiteral("options")).toArray())
        any = any || over(option.toObject().value(QStringLiteral("steps")));
    return any;
}

// The longest text that can still be a request: a search plan of 620 characters (local_search_plan.cpp; a chain of
// settings ends at 600, a single command at 256). Every parser pass grows with the text, so a longer one is answered
// here, before any of them: a few thousand characters used the whole fuel of a request and stopped the module.
constexpr qsizetype kLongestRequest = 620;

QJsonObject AnswerUnread(const QJsonObject &q, const char *why) {
    const auto mode = q.value(QStringLiteral("mode")).toString();
    QJsonObject r{{"kind", "refuse"}, {"status_hint", "invalid"}, {"reason", QString::fromLatin1(why)}};
    if (mode == u"readings")
        r = QJsonObject{{"kind", "none"}, {"status_hint", "unsupported"}, {"reason", "Invalid hypothesis metadata."}};
    else if (!q.value(QStringLiteral("final")).toBool(true))
        r = QJsonObject{{"kind", "none"}, {"prefix", QJsonValue()}};
    else if (q.value(QStringLiteral("pending")).isObject())
        r = QJsonObject{{"kind", "refuse"}, {"status_hint", "unrelated"}, {"reason", "Choose an option or cancel."}};
    else if (mode == u"speech" && q.value(QStringLiteral("preview_staged")).toBool())
        r = QJsonObject{{"kind", "refuse"}, {"status_hint", "blocked"}, {"reason", "No clear complete plan. Nothing applied."},
                        {"restore_preview", true}};
    r.insert(QStringLiteral("interface"), kInterface);
    r.insert(QStringLiteral("id"), q.value(QStringLiteral("id")));
    if (q.contains(QStringLiteral("context_revision")))
        r.insert(QStringLiteral("context_revision"), q.value(QStringLiteral("context_revision")));
    r.insert(QStringLiteral("module"), QString::fromLatin1(kModuleVersion));
    return r;
}

std::optional<QJsonObject> AnswerOverlong(const QJsonObject &q) {
    bool over = q.value(QStringLiteral("transcript")).toString().size() > kLongestRequest;
    for (const auto &row : q.value(QStringLiteral("alternatives")).toArray())
        over = over || row.toObject().value(QStringLiteral("text")).toString().size() > kLongestRequest;
    if (!over) return {};
    return AnswerUnread(q, "Use a single command of at most 256 characters.");
}
}  // namespace

std::string Init(const std::string &capabilities) {
    const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(capabilities));
    if (!doc.isObject()) return Dump({{"ok", false}, {"error", "capabilities: not a JSON object"}});
    const auto o = doc.object();
    if (o.value(QStringLiteral("min_interface")).toInt(kInterface) > kInterface)
        return Dump({{"ok", false}, {"error", "capabilities: the app needs a newer interface"}});
    Capabilities().clear();
    CapabilityDescriptors() = {};
    for (const auto &c : o.value(QStringLiteral("capabilities")).toArray()) {
        const auto descriptor=c.toObject();
        const auto name=descriptor.value(QStringLiteral("name")).toString();
        Capabilities().insert(name);
        if (name.startsWith(QLatin1String("setup.")))
            CapabilityDescriptors().insert(name,descriptor);
    }
    ContextFields().clear();
    QSet<QString> seen62, invalid62;
    for (const auto &c : o.value(QStringLiteral("context")).toArray()) {
        const auto field=c.toObject();
        const auto name=field.value(QStringLiteral("name")).toString();
        if (name==u"ingame_wireframe_ready_v1" || name==u"simplified_real_car_ready_v1" ||
            name==QLatin1String(post052::kWindowSearchContext62)) {
            if (seen62.contains(name) || field.value(QStringLiteral("type")).toString()!=u"bool")
                invalid62.insert(name);
            seen62.insert(name);
        }
        ContextFields().insert(name);
    }
    for (const auto &name:invalid62) ContextFields().remove(name);
    Initialized() = true;
    return Dump({{"ok", true}});
}

#ifdef FV_PARSE_MEMO
void ClearParseMemo();  // module/parse_memo.cpp
#endif

std::string Understand(const std::string &request) {
    qtliteWork = 0;
    post052::ClearParseMemos();
#ifdef FV_PARSE_MEMO
    ClearParseMemo();
    forevertas::language::ClearNumberNormalizationMemo();
    forevertas::language::ClearFramesMemo();
#endif
    auto q = QJsonDocument::fromJson(QByteArray::fromStdString(request)).object();
    if (const auto overlong = AnswerOverlong(q)) return Dump(*overlong);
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
    const auto feature=post052::Answer(q,CapabilityDescriptors(),ContextFields());
    QJsonObject r = feature ? *feature : AnswerLocalVoiceRequest(q);
    // The parsers answered nothing once a limit was reached: what came out is not a reading of the whole request.
    if (OutOfWork() || TooManySteps(r)) return Dump(AnswerUnread(q, kTooMuchWork));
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
