#include "app/local_voice_decision.h"

#include "app/local_beam_choices.h"
#include "app/local_clarification.h"
#include "app/local_number_normalizer.h"
#include "app/local_voice_codec.h"

#include <QJsonArray>

#include <cmath>

namespace forevertas::app {

namespace {

using A = LocalAction;

const QString kProposal = QStringLiteral("Not sure I heard that correctly. Check the text before pressing Enter.");
const QString kNoPlan = QStringLiteral("No clear complete plan. Nothing applied.");
const QString kApplyPlan = QStringLiteral("search.apply_plan");

QJsonObject intentStep(const LocalIntent &intent)
{
    return QJsonObject{{"capability", VoiceCapabilityName(intent.action)}, {"args", EncodeLocalIntent(intent)}};
}

QJsonObject program(const QJsonArray &steps) { return QJsonObject{{"kind", "program"}, {"steps", steps}}; }
QJsonObject intentAnswer(const LocalIntent &intent) { return program(QJsonArray{intentStep(intent)}); }
QJsonObject planAnswer(const LocalSearchPlan &plan)
{
    return program(QJsonArray{QJsonObject{{"capability", kApplyPlan}, {"args", EncodeLocalSearchPlan(plan)}}});
}
QJsonObject programAnswer(const LocalProgram &p)
{
    QJsonArray steps;
    for (const LocalProgramStep &s : p.steps) steps.append(EncodeLocalProgramStep(s));
    return program(steps);
}
QJsonObject clarify(const QString &question)
{
    return QJsonObject{{"kind", "clarify"}, {"question", question}, {"options", QJsonArray{}}};
}
QJsonObject refuse(const QString &reason, const char *status)
{
    return QJsonObject{{"kind", "refuse"}, {"reason", reason}, {"status_hint", QLatin1String(status)}};
}
QJsonObject proposal() { return QJsonObject{{"kind", "none"}, {"reason", kProposal}, {"status_hint", "proposal"}}; }

// One command, also when it was restated or wrapped in statements ("previous tab, uh, go back
// one tab", "i m done here, close this tab").
std::optional<LocalIntent> parseCommand(const QString &text, QString &problem)
{
    auto intent = ParseLocalIntent(text, problem);
    if (!intent) {
        QString programProblem;
        std::optional<LocalIntent> single;
        if (!ParseLocalProgram(text, programProblem, &single) && single) intent = single;
    }
    return intent;
}

// The command field (LocalControl::submit, unchanged order).
QJsonObject decideTyped(const QString &text)
{
    QString problem;
    const auto intent = parseCommand(text, problem);
    if (!intent || (intent->action != A::PassWindow && !intent->openedReplaySeek)) {
        const auto plan = ParseLocalSearchPlan(text);
        if (plan.plan) return planAnswer(*plan.plan);
        if (plan.state != PlanParseState::Other) return refuse(plan.problem, "blocked");
    }
    if (!intent) {
        // A compound request: one program, applied all or nothing.
        QString programProblem;
        if (const auto p = ParseLocalProgram(text, programProblem)) return programAnswer(*p);
        if (const auto question = language::ClarifyCommand(text); !question.isEmpty()) return clarify(question);
        if (problem == QStringLiteral("Give each setting change separately.")) return refuse(problem, "blocked");
        return refuse(programProblem.isEmpty() || programProblem == QStringLiteral("A single command.") ? problem : programProblem,
                      "invalid");
    }
    return intentAnswer(*intent);
}

// A spoken final (LocalControl::speech, unchanged order). Whether the text is applied, offered or
// only proposed follows the engine's evidence and the action's safety class, as before.
QJsonObject decideSpeech(const LocalVoiceInput &in)
{
    const QString &text = in.text;
    QString problem;
    const auto intent = parseCommand(text, problem);
    const double confidence = in.confidence;
    const bool calibrated = std::isfinite(confidence) && confidence >= .92 && confidence <= 1.;
    const bool pureView = intent && (LocalActionEffect(intent->action) == LocalEffect::Read ||
                                     LocalActionEffect(intent->action) == LocalEffect::View);
    // Repeated native partial + matching final is a stability signal, not a probability.
    const bool accepted = calibrated || (in.nativeFinal && (pureView || in.stable));
    // Standalone windows have their own final, independently checked text route.
    if (in.previewStaged || ((!intent || (intent->action != A::PassWindow && !intent->openedReplaySeek)) &&
        text.contains(QLatin1String("checkpoint"), Qt::CaseInsensitive) && text.size() > 45)) {
        const auto plan = ParseLocalSearchPlan(text);
        if (in.previewStaged || plan.state != PlanParseState::Other) {
            if (!plan.plan || !(calibrated || (in.nativeFinal && in.stable))) {
                QJsonObject r = refuse(plan.problem.isEmpty() ? kNoPlan : plan.problem, "blocked");
                r.insert(QStringLiteral("restore_preview"), true);
                return r;
            }
            return planAnswer(*plan.plan);
        }
    }
    if (!intent && (calibrated || in.nativeFinal)) {
        QString programProblem;
        if (const auto p = ParseLocalProgram(text, programProblem)) return programAnswer(*p);
        if (const auto question = language::ClarifyCommand(text); !question.isEmpty()) return clarify(question);
    }
    if (in.nativeFinal && !accepted && intent) {
        // One reading offered as a card when it binds to the current run (the app checks that).
        const auto surface = language::NormalizeSpoken(text);
        if (BeamChoiceOffered(text, *intent) && !BeamChoiceWithdrawal(surface)) {
            QJsonObject r = intentAnswer(*intent);
            r.insert(QStringLiteral("uncertain"), true);
            r.insert(QStringLiteral("reason"), kProposal);  // shown when it does not bind
            r.insert(QStringLiteral("numbers"), QJsonArray::fromStringList(BeamChoiceNumbers(surface)));
            return r;
        }
    }
    if (!accepted || !intent) return proposal();
    return intentAnswer(*intent);
}

}  // namespace

QJsonObject LocalVoiceRequestFields(const LocalVoiceInput &in)
{
    return QJsonObject{{"transcript", in.text},
                       {"mode", in.speech ? "speech" : "typed"},
                       {"confidence", std::isfinite(in.confidence) ? QJsonValue(in.confidence) : QJsonValue()},
                       {"native_final", in.nativeFinal},
                       {"stable", in.stable},
                       {"preview_staged", in.previewStaged}};
}

LocalVoiceInput LocalVoiceInputFromRequest(const QJsonObject &request)
{
    LocalVoiceInput in;
    in.text = request.value(QLatin1String("transcript")).toString();
    in.speech = request.value(QLatin1String("mode")).toString() == QLatin1String("speech");
    const QJsonValue confidence = request.value(QLatin1String("confidence"));
    if (confidence.isDouble()) in.confidence = confidence.toDouble();
    in.nativeFinal = request.value(QLatin1String("native_final")).toBool();
    in.stable = request.value(QLatin1String("stable")).toBool();
    in.previewStaged = request.value(QLatin1String("preview_staged")).toBool();
    return in;
}

QJsonObject DecideLocalVoice(const LocalVoiceInput &input)
{
    return input.speech ? decideSpeech(input) : decideTyped(input.text);
}

QJsonObject DecideLocalVoicePrefix(const QString &partial)
{
    const auto prefix = ClosedLocalSearchPrefix(partial);
    return QJsonObject{{"kind", "none"}, {"prefix", prefix ? QJsonValue(EncodeLocalSearchPrefix(*prefix)) : QJsonValue()}};
}

QJsonObject AnswerLocalVoiceRequest(const QJsonObject &request)
{
    const QString transcript = request.value(QLatin1String("transcript")).toString();
    QJsonObject r = request.value(QLatin1String("final")).toBool(true) ? DecideLocalVoice(LocalVoiceInputFromRequest(request))
                                                                       : DecideLocalVoicePrefix(transcript);
    r.insert(QStringLiteral("interface"), 1);
    r.insert(QStringLiteral("id"), request.value(QLatin1String("id")));
    if (request.contains(QLatin1String("context_revision")))
        r.insert(QStringLiteral("context_revision"), request.value(QLatin1String("context_revision")));
    if (r.value(QLatin1String("kind")) == QLatin1String("clarify"))
        r.insert(QStringLiteral("question_id"), QStringLiteral("q-") + request.value(QLatin1String("id")).toString());
    return r;
}

std::optional<LocalVoiceDecision> DecodeLocalVoiceDecision(const QJsonObject &answer, QString *error)
{
    QString local;
    QString &why = error ? *error : local;
    why.clear();
    LocalVoiceDecision d;
    const QString kind = answer.value(QLatin1String("kind")).toString();
    const QString status = answer.value(QLatin1String("status_hint")).toString();
    const QString reason = answer.value(QLatin1String("reason")).toString();
    if (kind == QLatin1String("program")) {
        const QJsonArray steps = answer.value(QLatin1String("steps")).toArray();
        if (steps.isEmpty()) { why = QStringLiteral("a program without steps"); return std::nullopt; }
        const bool uncertain = answer.value(QLatin1String("uncertain")).toBool();
        const QJsonObject first = steps.first().toObject();
        if (steps.size() == 1 && first.value(QLatin1String("capability")).toString() == kApplyPlan && !uncertain) {
            const QJsonObject args = first.value(QLatin1String("args")).toObject();
            if (first.size() != 2) { why = QStringLiteral("a step is not {capability, args}"); return std::nullopt; }
            d.plan = DecodeLocalSearchPlan(args, &why);
            if (!d.plan) return std::nullopt;
            d.branch = LocalVoiceDecision::Branch::Plan;
            return d;
        }
        LocalProgram p;
        for (const QJsonValue &s : steps) {
            auto step = DecodeLocalProgramStep(s.toObject(), &why);
            if (!step) return std::nullopt;
            p.steps.append(std::move(*step));
        }
        // One catalog command is the single-command path (a parsed program never is one command).
        if (p.steps.size() == 1 && p.steps.first().command) {
            d.intent = p.steps.first().command;
            if (uncertain) {
                d.branch = LocalVoiceDecision::Branch::Uncertain;
                d.message = reason;
                for (const QJsonValue &n : answer.value(QLatin1String("numbers")).toArray()) d.numbers << n.toString();
            } else {
                d.branch = LocalVoiceDecision::Branch::Intent;
            }
            return d;
        }
        if (uncertain) { why = QStringLiteral("only one command can be offered"); return std::nullopt; }
        d.program = std::move(p);
        d.branch = LocalVoiceDecision::Branch::Program;
        return d;
    }
    if (kind == QLatin1String("clarify")) {
        d.branch = LocalVoiceDecision::Branch::Clarify;
        d.message = answer.value(QLatin1String("question")).toString();
        return d;
    }
    if (kind == QLatin1String("refuse")) {
        d.branch = status == QLatin1String("invalid") ? LocalVoiceDecision::Branch::Invalid : LocalVoiceDecision::Branch::Blocked;
        d.message = reason;
        d.restorePreview = answer.value(QLatin1String("restore_preview")).toBool();
        return d;
    }
    if (kind == QLatin1String("none")) {
        d.branch = status == QLatin1String("proposal") ? LocalVoiceDecision::Branch::Proposal : LocalVoiceDecision::Branch::None;
        d.message = reason;
        return d;
    }
    why = QStringLiteral("unknown kind \"%1\"").arg(kind);
    return std::nullopt;
}

std::optional<LocalSearchPrefix> DecodeLocalVoicePrefix(const QJsonObject &answer, QString *error)
{
    const QJsonValue prefix = answer.value(QLatin1String("prefix"));
    if (!prefix.isObject()) {
        if (error) error->clear();
        return std::nullopt;
    }
    return DecodeLocalSearchPrefix(prefix.toObject(), error);
}

}  // namespace forevertas::app
