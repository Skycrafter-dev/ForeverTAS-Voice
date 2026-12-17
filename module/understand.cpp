#include "module/understand.h"
#include "app/local_intent.h"
#include "app/local_program.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <cmath>

using namespace forevertas::app;

namespace fvoice {
namespace {
QSet<QString> &Capabilities() { static QSet<QString> names; return names; }
bool &Initialized() { static bool done = false; return done; }

std::string Dump(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString(); }

// Interface 1 command args: today's intent fields, only those that differ from
// their empty value (Appendix A).
QJsonObject CommandArgs(const LocalIntent &v) {
    QJsonObject a;
    if (v.replayEvent) {
        a["event"] = QJsonObject{{"kind", int(v.replayEvent->kind)}, {"number", v.replayEvent->number}, {"offset", v.replayEvent->offsetMs}};
    } else if (!v.argument.isEmpty()) {
        a["arg"] = v.argument;
    }
    if (v.integer != 0) a["integer"] = v.integer;
    if (v.rate != 0) a["rate"] = v.rate;
    if (!v.optionValue.isEmpty()) a["option_value"] = v.optionValue;
    if (int(v.predicate.channel) != 2 || int(v.predicate.access) != 1)
        a["predicate"] = QJsonArray{int(v.predicate.channel), int(v.predicate.access)};
    if (int(v.pickupReference) != 0) a["compare_ref"] = int(v.pickupReference);
    if (int(v.replayFollowup) != 0) a["followup"] = int(v.replayFollowup);
    if (v.replayChoice) a["choice"] = *v.replayChoice;
    if (v.openedReplaySeek)
        a["dependent_open_seek"] = QJsonObject{{"kind", int(v.openedReplaySeek->kind)}, {"number", v.openedReplaySeek->number}, {"offset", v.openedReplaySeek->offsetMs}};
    return a;
}

QJsonObject Step(const QString &capability, const QJsonObject &args) {
    return QJsonObject{{"capability", capability}, {"args", args}};
}

// Program setup steps -> section 5.2 capabilities.
QJsonObject SetupStep(const LocalProgramStep &s) {
    const auto &f = s.fields;
    if (s.kind == u"target") return Step(QStringLiteral("setup.box_target"), {});
    if (s.kind == u"box_place")
        return Step(QStringLiteral("setup.box_place"), {{"ahead_m", f["ahead_m"]}, {"left_m", f["left_m"]}, {"up_m", f["up_m"]}});
    if (s.kind == u"box_size") {
        QJsonObject a{{"length_m", f["length_m"]}, {"width_m", f["width_m"]}};
        if (!f["height_m"].isNull() && !f["height_m"].isUndefined()) a["height_m"] = f["height_m"];
        return Step(QStringLiteral("setup.box_size"), a);
    }
    if (s.kind == u"window")
        return Step(QStringLiteral("setup.input_window"), {{"from_ms", qint64(std::llround(f["from_s"].toDouble() * 1000))},
                                                          {"to_ms", qint64(std::llround(f["to_s"].toDouble() * 1000))}});
    if (s.kind == u"condition") return Step(QStringLiteral("setup.condition"), {{"expr", f["expr"]}});
    return Step(QStringLiteral("setup.") + s.kind, f);
}

// Today's parser explains a refusal in words; a question asks the user back.
QString KindOf(const QString &problem) {
    static const QRegularExpression unknown(QStringLiteral(R"(^(?:No match\b|I did not understand\b|Nothing to do\b))"));
    static const QRegularExpression question(QStringLiteral(R"(\?|^(?:Which|Do you mean|Say the whole|Say just|Name a|Specify|Say where|Say the command|Say those|Ask one|Ask the question|Ask for the list))"));
    if (problem.isEmpty() || unknown.match(problem).hasMatch()) return QStringLiteral("none");
    if (question.match(problem).hasMatch()) return QStringLiteral("clarify");
    return QStringLiteral("refuse");
}
}  // namespace

std::string Init(const std::string &capabilities) {
    const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(capabilities));
    if (!doc.isObject()) return Dump({{"ok", false}, {"error", "capabilities: not a JSON object"}});
    const auto o = doc.object();
    if (o["interface"].toInt(kInterface) != kInterface && o["min_interface"].toInt(kInterface) > kInterface)
        return Dump({{"ok", false}, {"error", "capabilities: interface mismatch"}});
    Capabilities().clear();
    for (const auto &c : o["capabilities"].toArray()) Capabilities().insert(c.toObject()["name"].toString());
    Initialized() = true;
    return Dump({{"ok", true}});
}

std::string Understand(const std::string &request) {
    const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(request));
    const auto q = doc.object();
    QJsonObject r{{"interface", kInterface}, {"id", q["id"]}, {"context_revision", q["context_revision"]},
                  {"module", QString::fromLatin1(kModuleVersion)}};
    const auto text = q["transcript"].toString();
    QJsonArray steps;
    QString problem;
    if (const auto program = ParseLocalProgram(text, problem)) {
        for (const auto &s : program->steps)
            steps.append(s.kind == u"command" && s.command ? Step(QString::fromLatin1(LocalActionId(s.command->action)), CommandArgs(*s.command))
                                                          : SetupStep(s));
    } else if (QString why; const auto one = ParseLocalIntent(text, why)) {
        steps.append(Step(QString::fromLatin1(LocalActionId(one->action)), CommandArgs(*one)));
    } else {
        problem = why.isEmpty() ? problem : why;
    }
    // Feature detection: a step whose capability the app lacks makes the whole
    // request unknown to this app (no partial programs).
    if (Initialized())
        for (const auto &s : steps)
            if (!Capabilities().contains(s.toObject()["capability"].toString())) { steps = {}; problem = QStringLiteral("This ForeverTAS cannot do that yet."); break; }
    if (!steps.isEmpty()) {
        r["kind"] = "program";
        r["steps"] = steps;
    } else {
        const auto kind = KindOf(problem);
        r["kind"] = kind;
        if (kind == u"clarify") { r["question_id"] = QStringLiteral("q-") + q["id"].toString(); r["question"] = problem; r["options"] = QJsonArray{}; }
        else if (!problem.isEmpty()) r["reason"] = problem;
    }
    const auto repaired = RepairSpoken(text);
    if (repaired != text) r["repaired"] = repaired;
    return Dump(r);
}

std::string Info() {
    return Dump({{"name", "forevertas-voice"}, {"version", QString::fromLatin1(kModuleVersion)}, {"interface", kInterface},
                 {"requires", QJsonArray{}}, {"changelog", "Preview: the understanding of ForeverTAS 0.5.0 as a module."}});
}
}  // namespace fvoice
