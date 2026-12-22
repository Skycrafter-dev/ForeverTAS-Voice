#ifndef FV_VOICE_POST052_FEATURES_H
#define FV_VOICE_POST052_FEATURES_H

#include "app/local_number_normalizer.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace fvoice {
namespace post052 {

struct Command {
    QString name;
    QString capability;
    QJsonObject arguments;
    QString error;
    bool tmiAngles = false;
};

inline QString Clean(QString text) {
    text=text.trimmed().toLower();
    if (text.startsWith(QLatin1String("please ")))text=text.mid(7);
    if (text.endsWith(QLatin1String(".")))text.chop(1);
    return forevertas::language::NormalizeSpoken(text).trimmed();
}

inline std::optional<int> Int(const QString &text, int min, int max) {
    bool ok = false;
    const auto value = text.toInt(&ok);
    if (!ok || value < min || value > max) return std::nullopt;
    return value;
}

inline std::optional<int> Milliseconds(const QString &number, const QString &unit, int min, int max,
                                       int quantum = 1) {
    bool ok = false;
    const double n = number.toDouble(&ok);
    if (!ok || !std::isfinite(n)) return std::nullopt;
    const double ms = unit.startsWith(QLatin1String("m")) ? n : n*1000.0;
    const double ticks = std::round(ms/quantum);
    const double rounded = ticks*quantum;
    if (std::abs(rounded-ms) > 1e-7 || rounded < min || rounded > max) return std::nullopt;
    return static_cast<int>(rounded);
}

inline Command Invalid(QString name, QString capability, QString error) {
    return {std::move(name), std::move(capability), {}, std::move(error), false};
}

inline bool Potential(const QString &s) {
    const auto either = [&](const char *a, const char *b) {
        return s.contains(QString::fromLatin1(a)) && s.contains(QString::fromLatin1(b));
    };
    return either("hold", "tick") || either("reject", "uber") ||
           either("steering", "hold") || either("trigger", "weight") ||
           either("anti", "trigger") || either("pose", "tolerance") ||
           s.contains("last_improvement") || s.contains("last improvement") ||
           either("trajectory", "trail") || either("trajectory", "last") ||
           either("comparison", "offset") || either("keyboard", "steering") ||
           s.contains("tminterface") || s.contains("tm interface") || s.contains(".tmi.");
}

inline std::optional<Command> Parse(const QString &original) {
    // Don't run numeric normalization, or any of the regexes (or add fuel to
    // ordinary requests) unless a feature has an explicit identifying cue.
    const auto surface = original.toLower();
    if (!Potential(surface) || surface.size() > 270) return std::nullopt;
    const auto text = Clean(surface);
    if (text.isEmpty()) return std::nullopt;
    static const QRegularExpression hold(
        R"(^(?:make |require )?(?:the )?(speed|direction) (?:must hold|(?:to )?hold) for ([0-9]{1,6}) ticks?$)");
    static const QRegularExpression rejectUber(R"(^reject (?:[1]|one)[ -]tick ubers?$)");
    if (const auto m=hold.match(text);m.hasMatch()) {
        const auto ticks=Int(m.captured(2),1,10000);
        const auto named=m.captured(1)=="speed"?QStringLiteral("Speed hold"):QStringLiteral("Direction hold");
        if (!ticks)return Invalid(named,"setup.velocity_hold_v1","Choose a whole number of ticks from 1 to 10,000.");
        return Command{named,"setup.velocity_hold_v1",{{"kind",m.captured(1)},{"ticks",*ticks}}, {}, false};
    }
    if (rejectUber.match(text).hasMatch())
        return Command{"Rejecting one-tick ubers","setup.velocity_hold_v1",{{"kind","speed"},{"ticks",2}}, {}, false};

    static const QRegularExpression steeringRange(
        R"(^set (?:the )?steering hold on pass ([0-9]{1,3}) from ([0-9]{1,7}(?:[.][0-9]{1,3})?)(?: (ms|s|milliseconds?|seconds?))? to ([0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)$)");
    static const QRegularExpression steeringOne(
        R"(^hold steering on pass ([0-9]{1,3}) for (at least|at most) ([0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)$)");
    if (const auto m=steeringRange.match(text);m.hasMatch()) {
        const auto pass=Int(m.captured(1),1,128);
        const auto lo=Milliseconds(m.captured(2),m.captured(3).isEmpty()?m.captured(5):m.captured(3),0,10000,10);
        const auto hi=Milliseconds(m.captured(4),m.captured(5),0,10000,10);
        if (!pass||!lo||!hi||*lo>*hi)
            return Invalid("Steering hold range","setup.steering_hold_v1","Use a pass number and an ordered range in 10 ms ticks.");
        return Command{"Steering hold range","setup.steering_hold_v1",
                       {{"pass_number",*pass},{"minimum_ms",*lo},{"maximum_ms",*hi}}, {}, false};
    }
    if (const auto m=steeringOne.match(text);m.hasMatch()) {
        const auto pass=Int(m.captured(1),1,128);
        const auto duration=Milliseconds(m.captured(3),m.captured(4),0,10000,10);
        if (!pass||!duration)
            return Invalid("Steering hold range","setup.steering_hold_v1","Use a pass number and a duration in 10 ms ticks.");
        return Command{"Steering hold range","setup.steering_hold_v1",
                       {{"pass_number",*pass},{m.captured(2)=="at least"?"minimum_ms":"maximum_ms",*duration}}, {}, false};
    }

    static const QRegularExpression keyboardAll(R"(^use keyboard steering on pass ([0-9]{1,3})$)");
    static const QRegularExpression keyboardSubset(
        R"(^allow only (left|straight|right)(?: and (left|straight|right))? keyboard steering on pass ([0-9]{1,3})$)");
    if (const auto m=keyboardAll.match(text);m.hasMatch()) {
        const auto pass=Int(m.captured(1),1,128);
        if (!pass)return Invalid("Keyboard steering","setup.keyboard_steering_v1","Use a pass number from 1 to 128.");
        return Command{"Keyboard steering","setup.keyboard_steering_v1",{{"pass_number",*pass}}, {}, false};
    }
    if (const auto m=keyboardSubset.match(text);m.hasMatch()) {
        const auto pass=Int(m.captured(3),1,128);
        const auto first=m.captured(1),second=m.captured(2);
        if (!pass||first==second)
            return Invalid("Keyboard steering","setup.keyboard_steering_v1","Choose distinct directions and a pass number.");
        const auto bit=[](const QString &direction){return direction=="left"?1:direction=="straight"?2:direction=="right"?4:0;};
        return Command{"Keyboard steering","setup.keyboard_steering_v1",
                       {{"pass_number",*pass},{"directions",bit(first)|bit(second)}}, {}, false};
    }

    static const QRegularExpression weight(R"(^set (?:the )?trigger (?:speed )?weight to ([0-9]{1,4}) ?(?:percent|%)$)");
    if (const auto m=weight.match(text);m.hasMatch()) {
        const auto percent=Int(m.captured(1),0,100);
        if (!percent)return Invalid("Trigger speed weight","setup.trigger_weight_v1","Use a weight from 0 to 100 percent.");
        return Command{"Trigger speed weight","setup.trigger_weight_v1",{{"speed_percent",*percent}}, {}, false};
    }

    static const QRegularExpression anti(
        R"(^add (?:an )?anti[ -]trigger (?:for )?box ([0-9]{1,3}) from ([0-9]{1,7}(?:[.][0-9]{1,3})?)(?: (ms|s|milliseconds?|seconds?))? to ([0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)$)");
    if (const auto m=anti.match(text);m.hasMatch()) {
        const auto box=Int(m.captured(1),1,128);
        const auto lo=Milliseconds(m.captured(2),m.captured(3).isEmpty()?m.captured(5):m.captured(3),0,36000000,10);
        const auto hi=Milliseconds(m.captured(4),m.captured(5),0,36000000,10);
        if (!box || !lo || !hi || *lo>=*hi)
            return Invalid("Anti-trigger rules","setup.anti_trigger_v1","Name a box and an increasing window in 10 ms ticks.");
        return Command{"Anti-trigger rules","setup.anti_trigger_v1",{{"box_number",*box},{"from_ms",*lo},{"to_ms",*hi}}, {}, false};
    }

    static const QRegularExpression pose(
        R"(^(?:within|inside) (?:the )?pose tolerance ?(?:, )?(maximize speed|go as fast as possible|find the earliest time|minimize time|go closest to the point)$)");
    if (const auto m=pose.match(text);m.hasMatch()) {
        const auto goal=m.captured(1);
        return Command{"Pose secondary goals","setup.pose_secondary_v1",
                       {{"goal",goal.contains("time")?"time":goal.contains("point")?"point":"speed"}}, {}, false};
    }

    static const QRegularExpression trail(
        R"(^(?:set (?:the )?trajectory trail length to|show (?:only )?the last) ([0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)(?: of (?:the )?trajectory)?$)");
    if (const auto m=trail.match(text);m.hasMatch() && text.contains("trajectory")) {
        const auto duration=Milliseconds(m.captured(1),m.captured(2),0,3600000);
        if (!duration)return Invalid("Trajectory trail length","setup.trajectory_tail_v1","Use a whole-millisecond trail up to one hour.");
        return Command{"Trajectory trail length","setup.trajectory_tail_v1",{{"tail_ms",*duration}}, {}, false};
    }

    static const QRegularExpression offset(
        R"(^set (?:the )?comparison offset to (-?[0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)$)");
    if (const auto m=offset.match(text);m.hasMatch()) {
        const auto ms=Milliseconds(m.captured(1),m.captured(2),-3600000,3600000);
        if (!ms)return Invalid("Comparison offset","setup.comparison_offset_v1","Use a signed, whole-millisecond offset up to one hour.");
        return Command{"Comparison offset","setup.comparison_offset_v1",{{"offset_ms",*ms}}, {}, false};
    }

    static const QRegularExpression lastHeight(
        R"(^(?:require|only if|only score if) (?:the )?car(?:'s)? height (?:is )?(above|below) (?:the )?last improvement(?:'s)? height$)");
    static const QRegularExpression lastCode(
        R"(^(?:require|only if|only score if) car[.](y|x|z|speed|yaw|pitch|roll) *(>=|<=|>|<|==|=|!=) *last_improvement[.](y|x|z|speed|yaw|pitch|roll)$)");
    if (const auto m=lastHeight.match(text);m.hasMatch()) {
        return Command{"Last-improvement conditions","setup.last_improvement_condition_v1",
                      {{"expr",QStringLiteral("car.y %1 last_improvement.y").arg(m.captured(1)=="above"?">":"<")}}, {}, false};
    }
    // Preserve punctuation for an explicitly typed expression. This grammar
    // only admits a same-field comparison, not injected arbitrary source.
    if (const auto m=lastCode.match(surface.trimmed());m.hasMatch() && m.captured(1)==m.captured(3)) {
        const auto op=m.captured(2)=="=="?QStringLiteral("="):m.captured(2);
        return Command{"Last-improvement conditions","setup.last_improvement_condition_v1",
                       {{"expr",QStringLiteral("car.%1 %2 last_improvement.%3").arg(m.captured(1),op,m.captured(3))}}, {}, false};
    }

    static const QRegularExpression tmi(
        R"(^(?:require|only if|only score if) (?:the )?(?:tminterface|tm interface) (yaw|pitch|roll) (?:is )?(below|under|above|over|at least|at most|equal to) (-?[0-9]{1,3}(?:[.][0-9]{1,4})?) degrees?$)");
    static const QRegularExpression tmiCode(
        R"(^(?:require|only if|only score if) deg[(]car[.]tmi[.](yaw|pitch|roll)[)] *(>=|<=|>|<|==|=|!=) *(-?[0-9]{1,3}(?:[.][0-9]{1,4})?)$)");
    if (auto m=tmi.match(text);m.hasMatch() || (m=tmiCode.match(surface.trimmed())).hasMatch()) {
        const auto axis=m.captured(1),word=m.captured(2),value=m.captured(3);
        const auto op=word=="below"||word=="under"?QStringLiteral("<"):
                      word=="above"||word=="over"?QStringLiteral(">"):
                      word=="at least"?QStringLiteral(">="):word=="at most"?QStringLiteral("<="):
                      word=="equal to"||word=="=="?QStringLiteral("="):word;
        if (std::abs(value.toDouble())>360.0)
            return Invalid("TMInterface angle conditions","setup.condition","Use an angle between minus 360 and 360 degrees.");
        return Command{"TMInterface angle conditions","setup.condition",
                       {{"expr",QStringLiteral("deg(car.tmi.%1) %2 %3").arg(axis,op,value)}}, {}, true};
    }
    return std::nullopt;
}

inline QJsonObject Envelope(const QJsonObject &request) {
    return {{"interface",request.value("interface")},{"id",request.value("id")},
            {"context_revision",request.value("context_revision")}};
}

inline QJsonObject Refusal(const QJsonObject &request,const QString &why,const char *status="blocked") {
    auto result=Envelope(request);
    result.insert("kind","refuse");
    result.insert("status_hint",QString::fromLatin1(status));
    result.insert("reason",why);
    if (request.value("preview_staged").toBool())result.insert("restore_preview",true);
    return result;
}

inline bool Equivalent(const Command &a,const Command &b) {
    return a.capability==b.capability && a.arguments==b.arguments && a.error==b.error;
}

// A reflective member, a shared generic action, or the release number
// does not prove a feature is a runnable typed voice capability.
inline bool Advertised(const Command &command, const QJsonObject &descriptors) {
    const auto descriptor=descriptors.value(command.capability).toObject();
    if (descriptor.value("kind").toString()!="setup" ||
        descriptor.value("safety").toString()!="undoable" ||
        descriptor.value("undo").toString()!="step") return false;
    auto provided=command.arguments.size();
    for (const auto &row:descriptor.value("args").toArray()) {
        const auto arg=row.toObject();
        const auto key=arg.value("name").toString();
        const auto value=command.arguments.value(key);
        if (!command.arguments.contains(key)) {
            if (arg.value("required").toBool())return false;
            continue;
        }
        const auto type=arg.value("type").toString();
        if (type=="expr") {
            if (!value.isString()) return false;
        } else if (type=="enum") {
            bool found=false;
            for (const auto &allowed:arg.value("values").toArray())
                if (allowed==value) {found=true; break;}
            if (!value.isString() || !found) return false;
        } else if (type=="integer") {
            const auto v=value.toDouble();
            if (!value.isDouble() || v!=std::floor(v) ||
                v<arg.value("min").toDouble(v) || v>arg.value("max").toDouble(v)) return false;
        } else {
            return false;
        }
        --provided;
    }
    return provided==0;
}

// A known new setting must never disappear from a multi-step command and
// let an old host run the remainder. These are boundaries, not an
// instruction to execute either clause; full composition needs a host plan.
inline bool ContainsFeatureClause(const QString &source) {
    const auto surface=source.trimmed().toLower();
    if (!Potential(surface) || surface.size()>1024) return false;
    static const QRegularExpression boundary(
        R"((;|[.][ ]+|,[ ]+(?:then |and )?| and (?:then )?| then ))");
    auto parts=boundary.globalMatch(surface);
    int end=0;
    bool compound=false;
    while (parts.hasNext()) {
        const auto part=parts.next();
        compound=true;
        if (Parse(surface.mid(end,part.capturedStart()-end))) return true;
        end=part.capturedEnd();
    }
    return compound && Parse(surface.mid(end)).has_value();
}

// Specific, whole commands only. In particular a generic setter, an
// unreviewed reflective app member, or the release version are not permission.
inline std::optional<QJsonObject> Answer(const QJsonObject &request,
                                        const QJsonObject &descriptors,
                                        const QSet<QString> &contextFields) {
    const QString mode=request.value("mode").toString();
    if (mode!="typed" && mode!="speech" && mode!="readings")return std::nullopt;
    const auto text=request.value("transcript").toString();
    const auto chosen=Parse(text);
    const bool compound=!chosen && ContainsFeatureClause(text);
    const auto rows=mode=="typed"?QJsonArray{}:request.value("alternatives").toArray();
    double best=-std::numeric_limits<double>::infinity();
    bool invalid=rows.size()>12;
    bool witness=false;
    for (const auto &row:rows) {
        const auto o=row.toObject();
        const auto q=o.value("logprob");
        const auto score=q.toDouble(-std::numeric_limits<double>::infinity());
        if (!std::isfinite(score) || !q.isDouble() || o.value("nonfinite").toBool() ||
            !o.value("text").isString() || o.value("text").toString().trimmed().isEmpty()) invalid=true;
        if (std::isfinite(score)) best=std::max(best,score);
    }
    bool disagreement=false;
    for (const auto &row:rows) {
        const auto o=row.toObject();
        const auto score=o.value("logprob").toDouble(-std::numeric_limits<double>::infinity());
        if (!std::isfinite(score) || score<best-3.0)continue;
        const auto alt=o.value("text").toString();
        const auto other=Parse(alt);
        const bool altCompound=!other && ContainsFeatureClause(alt);
        witness=witness || other.has_value() || altCompound;
        if (other ? !chosen || !Equivalent(*chosen,*other) : chosen.has_value() || altCompound) disagreement=true;
    }
    if (!chosen && !compound && !witness)return std::nullopt;
    if (request.value("pending").isObject() ||
        !request.value("final").toBool(true) || request.value("context").toObject().value("pending_choice").toBool()) {
        auto result=Envelope(request);
        result.insert("kind","none");
        result.insert("status_hint","blocked");
        return result;
    }
    if (compound)
        return Refusal(request,"Give that setting as its own command. Nothing changed.");
    if (disagreement || invalid)
        return Refusal(request,"The readings disagree about this setting. Nothing changed.","disagree");
    if (!chosen)return std::nullopt;
    if (!chosen->error.isEmpty())return Refusal(request,chosen->error+" Nothing changed.","invalid");
    if (!Advertised(*chosen,descriptors) ||
        (chosen->tmiAngles && !contextFields.contains("orientation_condition_convention_v1")))
        return Refusal(request,chosen->name+" needs a newer ForeverTAS. Nothing changed.");
    if (mode=="readings") {
        // A setup is not a ranked LocalActionId. Only a genuine typed or
        // spoken final can request this typed setup.
        auto result=Envelope(request);
        result.insert("kind","none");
        result.insert("status_hint","unsupported");
        return result;
    }
    const auto confidence=request.value("confidence").toDouble(-1);
    if (mode=="speech" && !request.value("native_final").toBool() &&
        !(std::isfinite(confidence) && confidence>=.92 && confidence<=1.))
        return Refusal(request,"Say the whole setting again. Nothing changed.");
    auto result=Envelope(request);
    result.insert("kind","program");
    result.insert("steps",QJsonArray{QJsonObject{{"capability",chosen->capability},{"args",chosen->arguments}}});
    return result;
}

}  // namespace post052
}  // namespace fvoice

#endif
