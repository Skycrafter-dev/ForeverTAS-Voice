#ifndef FV_VOICE_POST052_FEATURES_H
#define FV_VOICE_POST052_FEATURES_H

#include "app/local_number_normalizer.h"
#include "app/local_intent.h"
#include "module/work.h"

#include <QHash>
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
    bool needsAngleContext = false;
};

inline bool Potential61(const QString &text);
inline bool Potential62(const QString &text);
inline bool PotentialWindow62(const QString &text);
inline bool IsWindow62(const Command &command);
inline std::optional<Command> ParseWindow62(const QString &text);
inline bool New62(const QString &name);
inline bool Potential63(const QString &text);
inline bool IsTicks63(const Command &command);
inline std::optional<Command> ParseTicks63(const QString &surface,const QString &text);
inline void BindBazooka64(const QJsonObject &context,const QJsonObject &descriptors,const QSet<QString> &fields);
inline bool IsBazooka64(const Command &command);
inline bool Potential64(const QString &text);
inline std::optional<Command> ParseBazooka64(QString text);
inline QString Resolve64(const QJsonObject &context,const QSet<QString> &fields);
inline std::optional<Command> ParseDedicated62(const QString &text);
inline QString Resolve62(const Command &command,const QJsonObject &context,const QSet<QString> &fields,
                         const QJsonObject &descriptor);
inline bool New61(const QString &name);
inline bool LegacyCompatibleGoal61(const QString &surface,const QString &goal);
inline bool LegacyBarePanel61(const QString &text);
inline std::optional<Command> ParseDedicated61(const QString &text);
inline QString Resolve61(Command &command,const QJsonObject &context,const QSet<QString> &fields);

inline QString Clean(QString text) {
    text=text.trimmed().toLower();
    if (text.startsWith(QLatin1String("please ")))text=text.mid(7);
    // ASR may separate terminal punctuation into tokens. Shape the
    // sentence without it, then use the untouched source to veto questions.
    while (text.endsWith(u'.') || text.endsWith(u'!') || text.endsWith(u'?')) {
        text.chop(1);
        text=text.trimmed();
    }
    // In this frame "than it is now" gives the reference, not courtesy.
    // Preserve that distinction before the shared lexer drops a trailing "now".
    if (text.contains("comparison") && text.endsWith(QLatin1String("now"))) {
        static const QRegularExpression fromNow(R"(\b(earlier|later) than (?:it is |it's )?(?:right )?now$)");
        text.replace(fromNow,QStringLiteral("\\1 from its current timing"));
    }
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

inline bool LastCarMention(const QString &text) {
    return text.contains("last improvement") || text.contains("last accepted improvement") ||
           text.contains("last improved car") || text.contains("previous accepted improvement") ||
           text.contains("previous improvement") || text.contains("last_improvement");
}

inline bool KeyboardMention(const QString &text) {
    return (text.contains("steer") && (text.contains("keyboard") || text.contains("digital"))) ||
           ((text.contains("pass ") || text.contains("pass:") || text.endsWith(QLatin1String(" pass"))) &&
             (text.contains("keyboard") || text.contains("arrow key") || text.contains("steering key") || text.contains("key state for inserted steering")));
}

inline bool LiveTarget60(const QString &text) {
    return text.contains("path follow") || text.contains("path-follow") ||
           text.contains("stunt points") || text.contains("stunts points") ||
           text.contains("stunt-points");
}

inline bool SearchLifecycle60(const QString &source) {
    QString problem;
    const auto intent=forevertas::app::ParseLocalIntent(source,problem);
    return intent && (intent->action==forevertas::app::LocalAction::Start ||
                      intent->action==forevertas::app::LocalAction::Stop);
}

inline bool NamedStartStopPanel60(const QString &text) {
    if (!text.contains("panel"))return false;
    static const QRegularExpression name(R"(\bstart(?:\s*[/–-]\s*| (?:or|and) )stop\b)");
    return name.match(text).hasMatch();
}

// The settings below other than a live target.
inline bool UnboundSetting60(const QString &text) {
    // Mentioning the panel or the collision measure in an explanation
    // request isn't asking the app to change it.
    if (NamedStartStopPanel60(text)) {
        static const QRegularExpression edit(R"(^(?:show|hide|open|close|bring|reveal|toggle|move|collapse|expand)\b)");
        if (edit.match(text).hasMatch())return true;
    }
    if (text.contains("checkpoint") && (text.contains("collision distance") ||
        text.contains("collision-distance") || text.contains("checkpoint collision"))) {
        static const QRegularExpression edit(R"(^(?:require|add|set|configure|only|reject|enable|disable)\b)");
        if (edit.match(text).hasMatch())return true;
    }
    if (!text.contains("comparison") || text.contains("offset") || text.contains("timing"))return false;
    const bool source=text.contains("saved tas") || text.contains("base run") || text.contains("history run") ||
          text.contains("history improvement") || text.contains("clipboard") ||
          text.contains("paste") || text.contains("base") || text.contains("history");
    if (!source)return false;
    // The existing timing read can use the current comparison; it cannot
    // prove where that car came from. Don't silently omit a provenance
    // qualifier, but do leave Help/Explain about that feature alone.
    static const QRegularExpression provenance(
        R"(\bcomparison(?: car| slot| run| replay| ghost)? from (?:my |the |our )?(?:base|(?:my )?history|(?:the )?clipboard|(?:a )?saved tas|pasted inputs?)\b)");
    static const QRegularExpression timingRead(R"(^compare\b|\bcompare (?:to|with|against)\b)");
    if (timingRead.match(text).hasMatch() && provenance.match(text).hasMatch())return true;
    static const QRegularExpression load(
        R"(^(?:set|use|make|load|move|select|pick|choose|put|replace)\b)");
    if (!load.match(text).hasMatch())return false;
    static const QRegularExpression selection(
        R"(\bcomparison(?: car| slot| run| replay| ghost)? from (?:my |the |our )?(?:base|(?:my )?history|(?:the )?clipboard|(?:a )?saved tas|pasted inputs?)\b|\b(?:use|make|load|move|selecting) [^,.;]{0,80}\b(?:base|history|saved tas|clipboard|pasted)\b[^,.;]{0,80} (?:as |into )?(?:my |the |our )?comparison(?: car| slot| run| replay| ghost)?\b)");
    return selection.match(text).hasMatch();
}

inline bool Unbound60(const QString &text) {
    if (!LiveTarget60(text)) return UnboundSetting60(text);
    static const QRegularExpression targetEdit(
        R"(^(?:set|select|switch|change|choose|pick|use|make|score|configure|minimi[sz]e|maximi[sz]e)\b)");
    // Neither an edit of the target nor another such setting: no need to parse the whole text as a command.
    if (!targetEdit.match(text).hasMatch() && !UnboundSetting60(text)) return false;
    // A genuine legacy setter for an already-known target is not the
    // new capability we haven't implemented. Likewise, keep old reads.
    QString problem;
    const auto old=forevertas::app::ParseLocalIntent(text,problem);
    using A=forevertas::app::LocalAction;
    if (old && old->action==A::SetTarget &&
        (old->argument==u"stunt points" || old->argument==u"stunt-points" ||
         old->argument==u"path follow" || old->argument==u"path-follow")) return false;
    return !old || forevertas::app::LocalActionEffect(old->action)!=forevertas::app::LocalEffect::Read;
}

inline bool Potential(const QString &s) {
    const auto either = [&](const char *a, const char *b) {
        return s.contains(a) && s.contains(b);
    };
    return either("hold", "tick") || either("reject", "uber") ||
           either("steering", "hold") ||
           either("anti", "trigger") || either("pose", "tolerance") || s.contains("pose matches") ||
           LastCarMention(s) || KeyboardMention(s) || LiveTarget60(s) || Unbound60(s) || Potential61(s) || Potential62(s) || PotentialWindow62(s) ||
           Potential63(s) || Potential64(s) ||
           either("trajectory", "trail") || either("trajectory", "last") || either("trajectory", "tail") ||
           (s.contains("trail") && s.contains("behind") && s.contains("car")) ||
           either("comparison", "offset") || either("keyboard", "steering") ||
           s.contains("tminterface") || s.contains("tm interface") || s.contains(".tmi.") ||
           either("speed", "tick") || either("direction", "tick") || either("uber", "tick") || either("steer", "digital") ||
           either("steer", "pass") || either("trigger", "percent") || either("trigger", "%") ||
           either("trigger", "weight") || (s.contains("trigger") && s.contains("speed")) ||
           (s.contains("box") && (s.contains("avoid") || s.contains("keep out") || s.contains("stay out") || s.contains("touch") || s.contains("enter"))) ||
           (s.contains("comparison") && (s.contains("delay") || s.contains("advance") || s.contains("earlier") ||
                                        s.contains("later") || s.contains("ahead") || s.contains("behind") ||
                                        s.contains("line up") || s.contains("shift") ||
                                        (s.contains("move") && s.contains(" by ")))) ||
           (s.contains("trajectory") && (s.contains("whole") || s.contains("past") || s.contains("full"))) ||
           (s.contains("forevertas") && (s.contains("angle") || s.contains("yaw") || s.contains("pitch") || s.contains("roll")));
}

inline std::optional<Command> ParseCanonical(const QString &surface, const QString &text) {
    static const QRegularExpression hold(
        R"(^(?:(?:make |require )?(?:the )?(speed|direction)(?: alignment)? (?:must hold|(?:to )?hold)|(?:hold|keep) (?:the )?(speed|direction)(?: alignment)?) for (?:at least )?([0-9]{1,6}) ticks?$)");
    static const QRegularExpression rejectUber(R"(^reject (?:[1]|one)[ -]tick ubers?$)");
    if (const auto m=hold.match(text);m.hasMatch()) {
        const auto ticks=Int(m.captured(3),1,16);
        const auto kind=m.captured(1).isEmpty()?m.captured(2):m.captured(1);
        const auto named=kind=="speed"?QStringLiteral("Speed hold"):QStringLiteral("Direction hold");
        if (!ticks)return Invalid(named,"setup.velocity_hold_v1","Choose a whole number of ticks from 1 to 16.");
        return Command{named,"setup.velocity_hold_v1",{{"kind",kind},{"ticks",*ticks}}, {}, false};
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

    static const QRegularExpression weight(R"(^(?:set (?:the )?trigger (?:speed )?weight to|make (?:the )?trigger speed weight|use (?:a )?speed weight(?: of)?) ([0-9]{1,4}) ?(?:percent|%)(?: for (?:the )?trigger)?$)");
    if (const auto m=weight.match(text);m.hasMatch()) {
        const auto percent=Int(m.captured(1),0,100);
        if (!percent)return Invalid("Trigger speed weight","setup.trigger_weight_v1","Use a weight from 0 to 100 percent.");
        return Command{"Trigger speed weight","setup.trigger_weight_v1",{{"speed_percent",*percent}}, {}, false};
    }

    static const QRegularExpression anti(
        R"(^(?:add|set) (?:an )?anti[ -]trigger (?:(?:on|for) )?box ([0-9]{1,3}) from ([0-9]{1,7}(?:[.][0-9]{1,3})?)(?: (ms|s|milliseconds?|seconds?))? to ([0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)$)");
    if (const auto m=anti.match(text);m.hasMatch()) {
        const auto box=Int(m.captured(1),1,128);
        const auto lo=Milliseconds(m.captured(2),m.captured(3).isEmpty()?m.captured(5):m.captured(3),0,36000000,10);
        const auto hi=Milliseconds(m.captured(4),m.captured(5),0,36000000,10);
        if (!box || !lo || !hi || *lo>=*hi)
            return Invalid("Anti-trigger rules","setup.anti_trigger_v1","Name a box and an increasing window in 10 ms ticks.");
        return Command{"Anti-trigger rules","setup.anti_trigger_v1",{{"box_number",*box},{"from_ms",*lo},{"to_ms",*hi}}, {}, false};
    }

    static const QRegularExpression pose(
        R"(^(?:within|inside) (?:the )?pose tolerance ?(?:, )?(maximize speed|go (?:as fast as possible|for maximum speed)|find the earliest time|minimize time|go for minimum time|go closest to the point)$)");
    if (const auto m=pose.match(text);m.hasMatch()) {
        const auto goal=m.captured(1);
        return Command{"Pose secondary goals","setup.pose_secondary_v1",
                       {{"goal",goal.contains("time")?"time":goal.contains("point")?"point":"speed"}}, {}, false};
    }

    static const QRegularExpression trail(
        R"(^(?:set (?:the )?trajectory (?:trail length|tail(?: length)?) to|show (?:only )?the last) ([0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)(?: of (?:the )?trajectory)?$)");
    if (const auto m=trail.match(text);m.hasMatch() && text.contains("trajectory")) {
        const auto duration=Milliseconds(m.captured(1),m.captured(2),0,120000);
        if (!duration)return Invalid("Trajectory trail length","setup.trajectory_tail_v1","Use a whole-millisecond trail from 0 to 120 seconds.");
        return Command{"Trajectory trail length","setup.trajectory_tail_v1",{{"tail_ms",*duration}}, {}, false};
    }

    static const QRegularExpression offset(
        R"(^set (?:the )?comparison(?: (?:car|replay|ghost))? (?:time )?offset to ([+-]?[0-9]{1,7}(?:[.][0-9]{1,3})?) (ms|s|milliseconds?|seconds?)$)");
    if (const auto m=offset.match(text);m.hasMatch()) {
        const auto ms=Milliseconds(m.captured(1),m.captured(2),-36000000,36000000);
        if (!ms)return Invalid("Comparison offset","setup.comparison_offset_v1","Use a signed, whole-millisecond comparison offset within ten hours.");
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

    static const QRegularExpression namedAngle(
        R"(^(?:require|only if|only score if) (?:the )?(tminterface|tm interface|forevertas) (yaw|pitch|roll) (?:is )?(below|under|above|over|at least|at most|equal to) (-?[0-9]{1,3}(?:[.][0-9]{1,4})?) degrees?$)");
    static const QRegularExpression tmiCode(
        R"(^(?:require|only if|only score if) deg[(]car[.]tmi[.](yaw|pitch|roll)[)] *(>=|<=|>|<|==|=|!=) *(-?[0-9]{1,3}(?:[.][0-9]{1,4})?)$)");
    auto angle=namedAngle.match(text);
    const bool spoken=angle.hasMatch();
    if (spoken || (angle=tmiCode.match(surface.trimmed())).hasMatch()) {
        const auto axis=angle.captured(spoken?2:1),word=angle.captured(spoken?3:2),value=angle.captured(spoken?4:3);
        const bool tmi=!spoken || angle.captured(1)!="forevertas";
        const QString label=tmi?QStringLiteral("TMInterface angle conditions"):QStringLiteral("ForeverTAS angle conditions");
        const auto op=word=="below"||word=="under"?QStringLiteral("<"):
                      word=="above"||word=="over"?QStringLiteral(">"):
                      word=="at least"?QStringLiteral(">="):word=="at most"?QStringLiteral("<="):
                      word=="equal to"||word=="=="?QStringLiteral("="):word;
        if (std::abs(value.toDouble())>360.0)
            return Invalid(label,"setup.condition","Use an angle between minus 360 and 360 degrees.");
        return Command{label,"setup.condition",
                       {{"expr",QStringLiteral("deg(car.%1%2) %3 %4").arg(tmi?QStringLiteral("tmi."):QString{},axis,op,value)}}, {}, true};
    }
    return std::nullopt;
}


// Pass ordinals are normalized by the shared number lexer. The local box
// grammar only accepts an ordinal with an explicit box noun, never an id/name.
inline QString OrdinalNumber(QString value) {
    static const QRegularExpression shape(R"(^([0-9]{1,3})(st|nd|rd|th)?$)");
    if (const auto match=shape.match(value);match.hasMatch()) {
        const int n=match.captured(1).toInt();
        const int last=n%10;
        const QString expected=n%100>=11 && n%100<=13?QStringLiteral("th"):
            last==1?QStringLiteral("st"):last==2?QStringLiteral("nd"):last==3?QStringLiteral("rd"):QStringLiteral("th");
        return match.captured(2).isEmpty() || match.captured(2)==expected ? match.captured(1) : QString{};
    }
    const QStringList words{"first","second","third","fourth","fifth","sixth","seventh","eighth","ninth","tenth",
                             "eleventh","twelfth","thirteenth","fourteenth","fifteenth","sixteenth",
                             "seventeenth","eighteenth","nineteenth","twentieth"};
    const auto index=words.indexOf(value);
    return index>=0?QString::number(index+1):QString{};
}

// All recognition is anchored on an explicit feature/object. Aliases collapse
// into the one canonical typed operation before N-best agreement or validation;
// they are not permission to guess a pass, replay, direction or numeric unit.
inline constexpr char kComparisonShift[] = "setup.comparison_shift_v1";
inline constexpr char kComparisonNeedsOrigin[] =
    "Specify the desired offset from the original replay timing, rather than a relative move.";

inline std::optional<Command> ParseDedicated60(const QString &surface,const QString &t) {
    if (KeyboardMention(t)) {
        static constexpr auto cap="setup.keyboard_steering_v1";
        static const QString pass=QStringLiteral(
            R"((?:(?:the )?(?:added[ -]input )?pass (?:number )?([0-9]{1,3}|[a-z]{3,18})|(?:the )?([0-9]{1,3}(?:st|nd|rd|th)|[a-z]{3,18}) pass))");
        const auto passNumber=[](const QString &cardinal,const QString &ordinal) {
            if (cardinal.isEmpty())return Int(OrdinalNumber(ordinal),1,128);
            if (const auto raw=Int(cardinal,1,128))return raw;
            static const QStringList cardinals{"one","two","three","four","five","six","seven","eight","nine","ten",
                 "eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
            const auto idx=cardinals.indexOf(cardinal);
            return idx<0?std::optional<int>{}:std::optional<int>{idx+1};
        };
        static const QString keys=QStringLiteral(
            R"((?:the )?(?:keyboard(?: steering)?|digital steering|arrow keys(?: to steer| for steering)?|steering keys))");
        static const QRegularExpression use(
            QStringLiteral(R"(^(?:use|steer with) )")+keys+QStringLiteral(R"( (?:in|on|for) )")+pass+u'$');
        static const QRegularExpression make(
            QStringLiteral(R"(^(?:make|set|configure) )")+pass+QStringLiteral(R"( (?:to )?(?:use|steer with) )")+keys+u'$');
        auto m=use.match(t);
        if (!m.hasMatch())m=make.match(t);
        static const QRegularExpression direct(
            QStringLiteral(R"(^(?:keyboard|digital) steering (?:in|on|for) )")+pass+u'$');
        if (!m.hasMatch())m=direct.match(t);
        static const QRegularExpression insertDigital(
            QStringLiteral(R"(^use digital (?:rather than (?:analogue|analog) )?steering for the inputs )")+
            pass+QStringLiteral(R"( (?:adds|inserts)$)"));
        if (!m.hasMatch())m=insertDigital.match(t);
        if (m.hasMatch()) {
            const auto idx=passNumber(m.captured(1),m.captured(2));
            if (!idx)return Invalid("Keyboard steering",cap,"Name a pass from 1 to 128.");
            return Command{"Keyboard steering",cap,{{"pass_number",*idx}}, {}, false};
        }
        static const QString direction=QStringLiteral(R"((?:hard )?(left|right|straight[ -]ahead|straight|neutral))");
        static const QString separator=QStringLiteral(R"((?:,? (?:and|or) |, ))");
        static const QString list=direction+QStringLiteral("(?:")+separator+direction+QStringLiteral(")?(?:")+
                                  separator+direction+QStringLiteral(")?");
        static const QString keyLabel=QStringLiteral(R"((?:arrow keys?|steering keys?|digital steering(?: inputs?)?|keyboard steering(?: inputs?)?))");
        static const QRegularExpression limitPrefix(
            QStringLiteral(R"(^(?:on|in|for) )")+pass+QStringLiteral(R"(,? (?:allow|use|enable|permit) only )")+
            list+QStringLiteral(" ")+keyLabel+u'$');
        static const QRegularExpression limitSuffix(
            QStringLiteral(R"(^(?:allow|use|enable|permit) only )")+list+QStringLiteral(" ")+keyLabel+
            QStringLiteral(R"( (?:on|in|for) )")+pass+u'$');
        static const QRegularExpression choicesAfter(
            QStringLiteral(R"(^(?:on|in|for) )")+pass+QStringLiteral(R"(,? (?:use|allow) )")+keyLabel+
            QStringLiteral(R"(,? (?:but )?(?:leave|make|keep) )")+list+
            QStringLiteral(R"( (?:as )?the only (?:options|choices|directions)$)"));
        static const QRegularExpression oneKey(
            QStringLiteral(R"(^(?:on|in|for) )")+pass+QStringLiteral(R"(,? (?:make|use|allow) )")+direction+
            QStringLiteral(R"( (?:as )?the only (?:keyboard |digital )?steering key(?: (?:it can|to) (?:add|insert))?$)"));
        static const QRegularExpression soleInserted(
            QStringLiteral(R"(^(?:on|in|for) )")+pass+QStringLiteral(R"(,? (?:the only steering key (?:i want|to insert) is) )")+
            direction+u'$');
        static const QRegularExpression labelledChoice(
            QStringLiteral("^")+pass+QStringLiteral(R"(:? (?:keyboard|digital) steering,? )")+list+
            QStringLiteral(R"( only$)"));
        static const QRegularExpression labelledKey(
            QStringLiteral("^")+pass+QStringLiteral(": ")+direction+
            QStringLiteral(R"( (?:keyboard |digital )?steering key only$)"));
        static const QRegularExpression labelledInserted(
            QStringLiteral("^")+pass+QStringLiteral(R"(: only (?:allow|use) (?:the )?)")+direction+
            QStringLiteral(R"( key state for inserted steering$)"));
        static const QRegularExpression endpointKeys(
            QStringLiteral(R"(^(?:on|in|for) )")+pass+
            QStringLiteral(R"(,? (?:let|allow) (?:the )?keyboard steering inputs (?:to )?go )")+list+
            QStringLiteral(R"([.;] ?no (left|straight|right|neutral)$)"));
        auto limited=limitPrefix.match(t);
        int ordinal=1, first=3, count=3;
        bool excluded=false;
        if (!limited.hasMatch() && (limited=limitSuffix.match(t)).hasMatch()) {
            ordinal=4;first=1;
        }
        if (!limited.hasMatch())limited=choicesAfter.match(t);
        if (!limited.hasMatch())limited=labelledChoice.match(t);
        if (!limited.hasMatch() && (limited=endpointKeys.match(t)).hasMatch())excluded=true;
        if (!limited.hasMatch() && ((limited=oneKey.match(t)).hasMatch() ||
              (limited=soleInserted.match(t)).hasMatch() || (limited=labelledKey.match(t)).hasMatch() ||
              (limited=labelledInserted.match(t)).hasMatch()))count=1;
        if (limited.hasMatch()) {
            const auto idx=passNumber(limited.captured(ordinal),limited.captured(ordinal+1));
            const auto bitFor=[](const QString &d){return d=="left"?1:d=="right"?4:2;};
            int mask=0;
            for (int i=first;i<first+count;++i) {
                const auto d=limited.captured(i);
                if (d.isEmpty())continue;
                const int bit=bitFor(d);
                if (mask&bit)return Invalid("Keyboard steering",cap,"Choose distinct directions.");
                mask|=bit;
            }
            if (excluded && (mask&bitFor(limited.captured(6))))
                return Invalid("Keyboard steering",cap,"A direction cannot be both allowed and excluded.");
            if (!idx || !mask)return Invalid("Keyboard steering",cap,"Name a pass from 1 to 128 and its allowed directions.");
            return Command{"Keyboard steering",cap,{{"pass_number",*idx},{"directions",mask}}, {}, false};
        }
        static const QRegularExpression allStates(
            QStringLiteral(R"(^give )")+pass+
            QStringLiteral(R"( all (?:3|three) digital steering states:? left,? straight,? and right$)"));
        if (const auto match=allStates.match(t);match.hasMatch()) {
            const auto idx=passNumber(match.captured(1),match.captured(2));
            if (!idx)return Invalid("Keyboard steering",cap,"Name a pass from 1 to 128.");
            return Command{"Keyboard steering",cap,{{"pass_number",*idx},{"directions",7}}, {}, false};
        }
        static const QRegularExpression noPass(
            QStringLiteral(R"(^(?:use|steer with|switch to) )")+keys+u'$');
        if (noPass.match(t).hasMatch())return Invalid("Keyboard steering",cap,"Say which pass to change.");
    }
    if (LastCarMention(t)) {
        static constexpr auto cap="setup.last_improvement_condition_v1";
        const auto make=[](const QString &field,const QString &op) {
            return Command{"Last-improvement conditions","setup.last_improvement_condition_v1",
                {{"expr",QStringLiteral("car.%1 %2 last_improvement.%1").arg(field,op)}}, {}, false};
        };
        static const QRegularExpression addExpression(
            R"(^(?:add|set) (?:a|the) condition:? (car[.](?:x|y|z|speed|yaw|pitch|roll) *(?:>=|<=|>|<|==|=|!=) *last_improvement[.](?:x|y|z|speed|yaw|pitch|roll))[.!?]*$)");
        if (const auto m=addExpression.match(surface);m.hasMatch())
            return ParseCanonical(QStringLiteral("require ")+m.captured(1),t);
        if (t.contains("forevertas")) {
            static const QRegularExpression angleComparison(
                R"(^(?:(?:using forevertas angles|in (?:the )?forevertas angle convention),? )?(?:require|keep (?:a|the) candidate only if) (?:the car(?:'s)?|its) (forevertas )?(yaw|pitch|roll) (?:to |is )?(no greater than|no less than|exceed|be above|be below|equal|greater than|less than|at least|at most) (?:the )?last (?:accepted )?improvement's (?:forevertas )?(yaw|pitch|roll)$)");
            if (const auto m=angleComparison.match(t);m.hasMatch() &&
                (t.startsWith(QLatin1String("using forevertas ")) || t.startsWith(QLatin1String("in the forevertas ")) ||
                 t.startsWith(QLatin1String("in forevertas ")) || !m.captured(1).isEmpty()) && m.captured(2)==m.captured(4)) {
                const auto op=m.captured(3);
                return make(m.captured(2),op=="no greater than"||op=="at most"?QStringLiteral("<="):
                    op=="no less than"||op=="at least"?QStringLiteral(">="):
                    op=="exceed"||op=="be above"||op=="greater than"?QStringLiteral(">"):
                    op=="equal"?QStringLiteral("="):QStringLiteral("<"));
            }
        }
        static const QString accepted=QStringLiteral(R"((?:the )?last (?:accepted )?improvement(?:'s speed| (?:car|run))?)");
        static const QString speedOrder=QStringLiteral(
            R"((faster than|slower than|at least as fast as|at most as fast as|no slower than|no faster than|as fast as))");
        static const QRegularExpression faster(
            QStringLiteral(R"rx(^(?:only (?:keep|score|count|accept) (?:runs?|attempts?|candidates?) (?:that (?:are|go) |when (?:the )?car (?:is )?)|(?:require|only (?:score|count|accept) if) (?:the )?car (?:to be |is )?|only (?:accept|score|count) (?:it )?when (?:the )?car (?:is )?))rx")+
            speedOrder+QStringLiteral(" ")+accepted+u'$');
        if (const auto m=faster.match(t);m.hasMatch()) {
            const auto phrase=m.captured(1);
            const auto op=phrase=="faster than"?QStringLiteral(">"):phrase=="slower than"?QStringLiteral("<"):
                    phrase=="at least as fast as" || phrase=="no slower than"?QStringLiteral(">="):
                    phrase=="at most as fast as" || phrase=="no faster than"?QStringLiteral("<="):QStringLiteral("=");
            return make(QStringLiteral("speed"),op);
        }
        static const QRegularExpression axis(
            R"(^(?:require|only (?:count|score|accept) (?:runs?|attempts?|candidates?) (?:with|where)) (?:the )?(?:car(?:'s)? )?(?:current )?(altitude|height|speed|[xyz](?: position)?) (?:to be |is )?(greater than|higher than|lower than|less than|above|below|at least|at most|equal to|different from) (?:the )?last (?:accepted )?improvement(?:'s)?(?: (altitude|height|speed|[xyz](?: position)?))?$)");
        if (const auto m=axis.match(t);m.hasMatch()) {
            const auto alias=[](const QString &s) {
                if (s=="altitude" || s=="height")return QStringLiteral("y");
                return s.endsWith(QLatin1String(" position"))?s.left(1):s;
            };
            const auto field=alias(m.captured(1));
            const auto order=m.captured(2);
            if (!m.captured(3).isEmpty() && field!=alias(m.captured(3)))
                return Invalid("Last-improvement conditions",cap,"Compare the same field on both runs.");
            return make(field,order=="greater than" || order=="higher than" || order=="above"?QStringLiteral(">"):
                    order=="at least"?QStringLiteral(">="):order=="at most"?QStringLiteral("<="):
                    order=="equal to"?QStringLiteral("="):order=="different from"?QStringLiteral("!="):QStringLiteral("<"));
        }
        static const QRegularExpression sameAxis(
            R"(^(?:require|add a condition:? (?:requiring |that )?) (?:the )?(?:car|candidate)(?:'s)? ([xyz]) (?:to be |is |must be )?(lower than|higher than|above|below|equal to|at least|at most) (?:the )?([xyz]) of (?:the )?last (?:accepted )?improvement$)");
        if (const auto m=sameAxis.match(t);m.hasMatch() && m.captured(1)==m.captured(3)) {
            const auto op=m.captured(2);
            return make(m.captured(1),op=="above"||op=="higher than"?QStringLiteral(">"):
                op=="at least"?QStringLiteral(">="):op=="at most"?QStringLiteral("<="):
                op=="equal to"?QStringLiteral("="):QStringLiteral("<"));
        }
        static const QRegularExpression altitude(
            R"(^(?:add a condition[:,]? |require )(?:the )?car (?:(?:must|to) be |is )?(at least as high as|at most as high as|higher than|lower than) it was (?:on|in|during) (?:the )?last (?:accepted )?improvement$)");
        if (const auto m=altitude.match(t);m.hasMatch()) {
            const auto op=m.captured(1);
            return make(QStringLiteral("y"),op=="at least as high as"?QStringLiteral(">="):
                op=="at most as high as"?QStringLiteral("<="):op=="higher than"?QStringLiteral(">"):QStringLiteral("<"));
        }
        static const QRegularExpression rejectEqual(
            R"(^reject (?:runs|attempts|candidates) whose ([xyz]) equals (?:the )?last improved car's ([xyz])$)");
        if (const auto m=rejectEqual.match(t);m.hasMatch() && m.captured(1)==m.captured(2))
            return make(m.captured(1),QStringLiteral("!="));
    }
    return {};
}

inline std::optional<Command> ParseNatural(const QString &t) {
    const auto canonical=[](QString text) { return ParseCanonical(text,text); };
    if (t.contains("tick")) {
        static const QRegularExpression speed(
            R"(^(?:only (?:count|score|accept) speed that (?:lasts|holds|persists)(?: for)?|require speed to (?:last|persist) for) (?:at least )?([0-9]{1,6}) ticks?$)");
        static const QRegularExpression direction(
            R"(^(?:require (?:the )?direction(?: alignment)? (?:to (?:last|stay aligned) )?for|only (?:count|score|accept) direction(?: alignment)? that (?:lasts|holds|persists)(?: for)?) (?:at least )?([0-9]{1,6}) ticks?$)");
        static const QRegularExpression spikes(
            R"(^(?:ignore|filter out|reject|discard|don't count|do not count) (?:the )?(?:1|one|single)[ -]tick (?:speed (?:spikes?|bursts?)|uber(?:bug)?s?)$)");
        static const QRegularExpression shorter(
            R"(^(?:ignore|filter out|reject|discard|don't count|do not count) (?:the )?speed (?:spikes?|bursts?) (?:shorter than|lasting under|lasting less than) ([0-9]{1,6}) ticks?$)");
        static const QRegularExpression setting(
            R"(^(?:set|change) (?:the )?(speed|direction)(?: hold| persistence) to ([0-9]{1,6}) ticks?$)");
        if (const auto m=speed.match(t);m.hasMatch())
            return canonical(QStringLiteral("make speed hold for %1 ticks").arg(m.captured(1)));
        if (const auto m=direction.match(t);m.hasMatch())
            return canonical(QStringLiteral("make direction hold for %1 ticks").arg(m.captured(1)));
        if (const auto m=setting.match(t);m.hasMatch())
            return canonical(QStringLiteral("make %1 hold for %2 ticks").arg(m.captured(1),m.captured(2)));
        if (spikes.match(t).hasMatch())return canonical(QStringLiteral("reject 1-tick ubers"));
        if (const auto m=shorter.match(t);m.hasMatch())
            return canonical(QStringLiteral("make speed hold for %1 ticks").arg(m.captured(1)));
    }
    if (t.contains("steer") && t.contains("pass")) {
        static const QRegularExpression passRange(
            R"(^(?:on|for) (?:the )?(?:pass ([0-9]{1,3})|([0-9]{1,3}(?:st|nd|rd|th)) pass),? (?:make|keep) (?:inserted )?steering (?:last|hold)(?: for)? between ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)? and ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)$)");
        static const QRegularExpression passBound(
            R"(^(?:on|for) (?:the )?(?:pass ([0-9]{1,3})|([0-9]{1,3}(?:st|nd|rd|th)) pass),? (?:make|keep) (?:inserted )?steering (?:last|hold)(?: for)? (at least|at most) ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)$)");
        static const QString namedPass=QStringLiteral(
            R"((?:the )?(?:pass ([0-9]{1,3})|([0-9]{1,3}(?:st|nd|rd|th)|[a-z]{3,18}) pass))");
        static const QString duration=QStringLiteral(
            R"(([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?))");
        static const QString range=QStringLiteral(
            R"(([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)? (to|and) )")+duration;
        static const QRegularExpression heldRange(QStringLiteral(R"(^(?:on|for) )")+namedPass+
            QStringLiteral(R"(,? hold (?:the )?steering (between|from|for) )")+range+u'$');
        static const QRegularExpression heldSuffix(QStringLiteral(R"(^make (?:the )?steering (?:on|for) )")+namedPass+
            QStringLiteral(R"( (?:stay put|hold|stay unchanged)(?: for)? )")+range+u'$');
        static const QRegularExpression eachValue(QStringLiteral(R"(^(?:on|for) )")+namedPass+
            QStringLiteral(R"(,? (?:keep|hold) each steering (?:value|input) for (at least|at most) )")+duration+u'$');
        static const QRegularExpression boundSuffix(
            R"(^(?:set|make) (?:the )?(minimum|maximum) (?:inserted )?steering (?:hold|duration)(?: time)? (?:on|for) pass ([0-9]{1,3}) (?:to )?([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)$)");
        const auto pass=[](const QRegularExpressionMatch &m) {
            return OrdinalNumber(m.captured(1).isEmpty()?m.captured(2):m.captured(1));
        };
        const auto holdRange=[&](const QRegularExpressionMatch &m,int i,bool between) -> std::optional<Command> {
            if (!m.hasMatch() || pass(m).isEmpty() || between!=(m.captured(i+2)=="and")) return {};
            return canonical(QStringLiteral("set steering hold on pass %1 from %2%3 to %4 %5")
                       .arg(pass(m),m.captured(i),
                            m.captured(i+1).isEmpty()?QString{}:QStringLiteral(" ")+m.captured(i+1),
                            m.captured(i+3),m.captured(i+4)));
        };
        const auto held=heldRange.match(t);
        if (const auto match=holdRange(held,4,held.captured(3)=="between"))return match;
        if (const auto match=holdRange(heldSuffix.match(t),3,false))return match;
        if (const auto m=eachValue.match(t);m.hasMatch() && !pass(m).isEmpty())
            return canonical(QStringLiteral("hold steering on pass %1 for %2 %3 %4")
                       .arg(pass(m),m.captured(3),m.captured(4),m.captured(5)));
        if (const auto m=passRange.match(t);m.hasMatch() && !pass(m).isEmpty())
            return canonical(QStringLiteral("set steering hold on pass %1 from %2%3 to %4 %5")
                       .arg(pass(m),m.captured(3),m.captured(4).isEmpty()?QString{}:QStringLiteral(" ")+m.captured(4),
                            m.captured(5),m.captured(6)));
        if (const auto m=passBound.match(t);m.hasMatch() && !pass(m).isEmpty())
            return canonical(QStringLiteral("hold steering on pass %1 for %2 %3 %4")
                       .arg(pass(m),m.captured(3),m.captured(4),m.captured(5)));
        if (const auto m=boundSuffix.match(t);m.hasMatch())
            return canonical(QStringLiteral("hold steering on pass %1 for %2 %3 %4")
                       .arg(m.captured(2), m.captured(1)=="minimum"?QStringLiteral("at least"):QStringLiteral("at most"),
                            m.captured(3),m.captured(4)));
        static const QRegularExpression digital(
            R"(^(?:switch|change|set) (?:the )?(?:pass ([0-9]{1,3})|([0-9]{1,3}(?:st|nd|rd|th)) pass)(?:'s)?(?: steering)? to (?:digital|keyboard)(?: steering)?$)");
        static const QRegularExpression useDigital(QStringLiteral(
            R"(^(?:steer with (?:the )?keyboard|use digital steering) (?:on|for) )")+namedPass+u'$');
        if (const auto m=useDigital.match(t);m.hasMatch() && !pass(m).isEmpty())
            return canonical(QStringLiteral("use keyboard steering on pass %1").arg(pass(m)));
        static const QRegularExpression subset(
            R"(^(?:on|for) (?:the )?(?:pass ([0-9]{1,3})|([0-9]{1,3}(?:st|nd|rd|th)) pass),? (?:allow|permit|use) only (left|straight|right)(?:(?:,? (?:and|or) |,? )(left|straight|right))?(?:(?:,? (?:and|or) |,? )(left|straight|right))? (?:keyboard|digital) steering(?: inputs?)?$)");
        if (const auto m=digital.match(t);m.hasMatch() && !pass(m).isEmpty())
            return canonical(QStringLiteral("use keyboard steering on pass %1").arg(pass(m)));
        if (const auto m=subset.match(t);m.hasMatch() && !pass(m).isEmpty()) {
            const auto idx=Int(pass(m),1,128);
            auto mask=0;
            for (int i=3;i<=5;++i) {
                if (m.captured(i).isEmpty()) continue;
                const auto bit=m.captured(i)=="left"?1:m.captured(i)=="straight"?2:4;
                if (mask&bit) return Invalid("Keyboard steering","setup.keyboard_steering_v1","Choose distinct directions.");
                mask|=bit;
            }
            if (!idx)return Invalid("Keyboard steering","setup.keyboard_steering_v1","Use a pass number from 1 to 128.");
            return Command{"Keyboard steering","setup.keyboard_steering_v1",{{"pass_number",*idx},{"directions",mask}}, {}, false};
        }
    }
    if (t.contains("trigger")) {
        static const QRegularExpression score(
            R"(^(?:make|let) speed (?:count|account) for ([0-9]{1,4}) *(?:percent|%) of (?:the )?trigger score$)");
        static const QRegularExpression blend(
            R"(^(?:score|judge) (?:the )?trigger (?:using|with|on) ([0-9]{1,4}) *(?:percent|%) (speed|time) and ([0-9]{1,4}) *(?:percent|%) (speed|time)$)");
        static const QRegularExpression blendSpeed(R"(^(?:blend|score|judge) (?:the )?trigger (?:using|with) ([0-9]{1,4}) *(?:percent|%) speed$)");
        static const QRegularExpression fraction(
            R"(^(?:give speed (?:a )?weight of|make (?:the )?speed weight) (?:a |1 )?(half|quarter|fifth|tenth) (?:in|for) (?:the )?trigger$)");
        if (const auto m=blendSpeed.match(t);m.hasMatch())
            return canonical(QStringLiteral("set trigger speed weight to %1 percent").arg(m.captured(1)));
        if (const auto m=fraction.match(t);m.hasMatch()) {
            const auto part=m.captured(1);
            const auto percent=part=="half"?50:part=="quarter"?25:part=="fifth"?20:10;
            return canonical(QStringLiteral("set trigger speed weight to %1 percent").arg(percent));
        }
        if (const auto m=score.match(t);m.hasMatch())
            return canonical(QStringLiteral("set trigger speed weight to %1 percent").arg(m.captured(1)));
        if (const auto m=blend.match(t);m.hasMatch()) {
            const auto a=Int(m.captured(1),0,100),b=Int(m.captured(3),0,100);
            if (!a||!b || *a+*b!=100 || m.captured(2)==m.captured(4))
                return Invalid("Trigger speed weight","setup.trigger_weight_v1","Use one time weight and one speed weight adding up to 100 percent.");
            return canonical(QStringLiteral("set trigger speed weight to %1 percent").arg(m.captured(2)=="speed"?*a:*b));
        }
    }
    if (t.contains("box")) {
        static const QRegularExpression avoid(
            R"(^(?:avoid|keep out of|stay out of|don't (?:touch|enter)) (?:the )?(?:box ([0-9]{1,3})|([a-z]+|[0-9]{1,3}(?:st|nd|rd|th)) box) (from|between) ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)? (to|through|and) ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)$)");
        if (const auto m=avoid.match(t);m.hasMatch() && (m.captured(3)=="between")== (m.captured(6)=="and")) {
            const auto n=OrdinalNumber(m.captured(1).isEmpty()?m.captured(2):m.captured(1));
            if (!n.isEmpty())return canonical(QStringLiteral("add an anti-trigger for box %1 from %2%3 to %4 %5")
                        .arg(n,m.captured(4),m.captured(5).isEmpty()?QString{}:QStringLiteral(" ")+m.captured(5),
                             m.captured(7),m.captured(8)));
        }
    }
    if (t.contains("pose") && (t.contains("tolerance") || t.contains("pose matches"))) {
        static const QRegularExpression secondary(
            R"(^(?:(?:within|inside) (?:the )?pose tolerance|when (?:the )?pose is within (?:the )?tolerance|when we(?: are|\x27re) within (?:the )?pose tolerance|when (?:the )?pose matches),? (?:(?:favor|prefer|aim for|pick|choose|find) )?(?:(?:the )?(highest speed|fastest (?:one|1|result|run)|earliest (?:hit|result|one|1|run)|closest result to (?:the|my) (?:configured )?point|shortest distance to (?:the|my) (?:configured )?point))$)");
        if (const auto m=secondary.match(t);m.hasMatch()) {
            const auto goal=m.captured(1);
            return canonical(QStringLiteral("within pose tolerance ") + (goal.contains("earliest")
                ?QStringLiteral("find the earliest time"):goal.contains("point")
                ?QStringLiteral("go closest to the point"):QStringLiteral("maximize speed")));
        }
    }
    if (t.contains("last improvement")) {
        static const QRegularExpression last(
            R"(^(?:only (?:count|score|accept) (?:the )?runs? (?:with|where) |require )(?:the |a )?(?:car(?:'s)? )?(?:(x|y|z|speed|height) (?:is )?(higher than|lower than|above|below|at least|at most|equal to) |(higher|lower|more|less) (x|y|z|speed|height) than )(?:the )?last improvement(?:'s)?(?: (x|y|z|speed|height))?$)");
        if (const auto m=last.match(t);m.hasMatch()) {
            const auto field=m.captured(1).isEmpty()?m.captured(4):m.captured(1);
            const auto direction=m.captured(2).isEmpty()?m.captured(3):m.captured(2);
            const auto other=m.captured(5);
            const auto alias=[](const QString &f){return f=="height"?QStringLiteral("y"):f;};
            if (!other.isEmpty() && alias(field)!=alias(other))
                return Invalid("Last-improvement conditions","setup.last_improvement_condition_v1","Compare the same field on both runs.");
            const auto op=direction.startsWith("higher")||direction=="more"||direction=="above"?QStringLiteral(">"):
                direction=="at least"?QStringLiteral(">="):direction=="at most"?QStringLiteral("<="):
                direction=="equal to"?QStringLiteral("="):QStringLiteral("<");
            return canonical(QStringLiteral("only if car.%1 %2 last_improvement.%1").arg(alias(field),op));
        }
    }
    if (t.contains("trajectory") || (t.contains("trail") && t.contains("car"))) {
        static const QRegularExpression trail(
            R"(^(?:keep|show|display) (?:only )?(?:the )?(?:past|last) ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?) (?:of|on) (?:the )?trajectory(?: trail| path)?$)");
        static const QRegularExpression reduce(
            R"(^(?:trim|shorten|limit|extend) (?:the )?trajectory (?:trail|path) to ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)$)");
        static const QRegularExpression full(
            R"(^(?:restore|show|display) (?:the )?(?:whole|full) trajectory(?: trail| path)?(?: again)?$)");
        static const QRegularExpression longTrail(
            R"(^(?:make|set) (?:the )?trajectory (?:trail|tail) ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?) long$)");
        static const QRegularExpression trailingCar(
            R"(^(?:show|display) (?:a |the )?([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)[ -](?:trajectory trail|trail behind (?:of )?(?:the |my )?car)$)");
        auto m=trail.match(t);
        if (m.hasMatch() || (m=reduce.match(t)).hasMatch() || (m=longTrail.match(t)).hasMatch() ||
            (m=trailingCar.match(t)).hasMatch())
            return canonical(QStringLiteral("set trajectory trail length to %1 %2").arg(m.captured(1),m.captured(2)));
        if (full.match(t).hasMatch())return canonical(QStringLiteral("set trajectory trail length to 0 ms"));
    }
    if (t.contains("comparison")) {
        static const QRegularExpression shift(
            R"(^(delay|advance) (?:the )?comparison(?: (?:car|replay|ghost))? by ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?) relative to (?:the |its )?(?:original|unshifted) (?:replay|timing)$)");
        static const QRegularExpression timing(
            R"(^(?:(?:shift|move|show) (?:the )?comparison(?: (?:car|replay|ghost))? ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?) (earlier|later) than (?:the |its )?(?:original|unshifted) (?:replay|timing)|set (?:the )?comparison(?: (?:car|replay|ghost))? to (?:run|play) ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?) (earlier|later))$)");
        static const QRegularExpression relative(
            R"(^(?:(?:delay|advance) (?:the )?comparison(?: (?:car|replay|ghost))? by [0-9]{1,7}(?:[.][0-9]{1,3})? *(?:ms|s|milliseconds?|seconds?)|(?:shift|move) (?:the )?comparison(?: (?:car|replay|ghost))? [0-9]{1,7}(?:[.][0-9]{1,3})? *(?:ms|s|milliseconds?|seconds?) (?:earlier|later)|(?:shift|move) (?:the )?comparison(?: (?:car|replay|ghost))? by [0-9]{1,7}(?:[.][0-9]{1,3})? *(?:ms|s|milliseconds?|seconds?)|put (?:the )?comparison(?: (?:car|replay|ghost))? [0-9]{1,7}(?:[.][0-9]{1,3})? *(?:ms|s|milliseconds?|seconds?) (?:ahead|behind))$)");
        static const QRegularExpression zero(
            R"(^(?:reset|clear|zero) (?:the )?comparison(?: (?:car|replay|ghost))? (?:time )?offset$)");
        if (const auto m=shift.match(t);m.hasMatch())
            return canonical(QStringLiteral("set comparison offset to %1%2 %3")
                    .arg(m.captured(1)=="advance"?QStringLiteral("-"):QString{},m.captured(2),m.captured(3)));
        if (const auto m=timing.match(t);m.hasMatch()) {
            const int first=m.captured(1).isEmpty()?4:1;
            return canonical(QStringLiteral("set comparison offset to %1%2 %3")
                    .arg(m.captured(first+2)=="earlier"?QStringLiteral("-"):QString{},m.captured(first),m.captured(first+1)));
        }
        static const QRegularExpression shiftBy(
            R"(^(delay|advance) (?:the )?comparison(?: (?:car|replay|ghost))? by ([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)(?: from (?:the |its )?current timing)?$)");
        static const QRegularExpression moveBy(
            R"(^(?:shift|move) (?:the )?comparison(?: (?:car|replay|ghost))? (?:(by) )?([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?) (earlier|later)(?: (than (?:it is )?now|from (?:the |its )?current timing))?$)");
        static const QRegularExpression signedBy(
            R"(^(?:shift|move) (?:the )?comparison(?: (?:car|replay|ghost))? by ([+-]) *([0-9]{1,7}(?:[.][0-9]{1,3})?) *(ms|s|milliseconds?|seconds?)$)");
        const auto relativeCommand=[](const QString &amount,const QString &unit,bool earlier) -> Command {
            const auto ms=Milliseconds(amount,unit,0,36000000);
            if (!ms)return Invalid("Relative comparison shift",kComparisonShift,
                                    "Use a whole-millisecond shift no longer than ten hours.");
            return Command{"Relative comparison shift",kComparisonShift,{{"delta_ms",earlier?-*ms:*ms}}, {}, false};
        };
        // A signed delta never falls through to the absolute setter. The
        // native host owns the starting offset and validates the final sum.
        if (const auto m=shiftBy.match(t);m.hasMatch())
            return relativeCommand(m.captured(2),m.captured(3),m.captured(1)=="advance");
        if (const auto m=moveBy.match(t);m.hasMatch() && (!m.captured(1).isEmpty() || !m.captured(5).isEmpty()))
            return relativeCommand(m.captured(2),m.captured(3),m.captured(4)=="earlier");
        if (const auto m=signedBy.match(t);m.hasMatch())
            return relativeCommand(m.captured(2),m.captured(3),m.captured(1)=="-");
        // Bare amounts and 'ahead' without a reference don't say whether to
        // move the current offset or set one relative to the original replay.
        if (relative.match(t).hasMatch())
            return Invalid("Comparison offset","setup.comparison_offset_v1",kComparisonNeedsOrigin);
        if (zero.match(t).hasMatch())return canonical(QStringLiteral("set comparison offset to 0 ms"));
    }
    if (t.contains("tminterface") || t.contains("tm interface") || t.contains("forevertas")) {
        static const QRegularExpression angular(
            R"(^(?:(?:add|set) (?:a |the )?condition (?:that |where )?|keep |require |only (?:count|score) if )(?:the )?(yaw|pitch|roll) (?:is |stays? |to stay )?(above|below|under|over|at least|at most|equal to) ([+-]?[0-9]{1,3}(?:[.][0-9]{1,4})?) degrees? (?:using|in|by) (?:the )?(tminterface|tm interface|forevertas) (?:angles|angle convention|convention)$)");
        if (const auto m=angular.match(t);m.hasMatch()) {
            auto n=m.captured(3);
            if (n.startsWith(u'+'))n=n.mid(1);
            return canonical(QStringLiteral("require %1 %2 %3 %4 degrees").arg(m.captured(4),m.captured(1),m.captured(2),n));
        }
    }
    return {};
}

inline bool WrittenQuestion(const QString &source) {
    const auto text=source.trimmed();
    for (auto i=text.size();i>0;) {
        const auto c=text.at(--i);
        if (c==u'?')return true;
        if (c!=u'.' && c!=u'!' && !c.isSpace())return false;
    }
    return false;
}

inline std::optional<Command> ParseUncached(const QString &original, bool preferLegacyGoal, bool preferLegacyPanel) {
    const auto surface=original.trimmed().toLower();
    if (surface.size()>270 || !Potential(surface)) return {};
    const auto text=Clean(surface);
    if (text.isEmpty()) return {};
    auto command=ParseCanonical(surface,text);
    if (!command) command=ParseNatural(text);
    if (!command) command=ParseDedicated60(surface,text);
    if (!command) command=ParseDedicated61(text);
    if (!command) command=ParseDedicated62(text);
    if (!command) command=ParseWindow62(text);
    if (!command) command=ParseTicks63(surface,text);
    if (!command) command=ParseBazooka64(text);
    // Don't turn an established target setter into a .61-only clause when
    // this host has no new goal contract/live readiness. This also keeps
    // older, already-supported command combinations and N-best intact.
    if (command && command->capability=="setup.race_goal_v1" && preferLegacyGoal &&
        LegacyCompatibleGoal61(text,command->arguments.value("goal").toString()))command.reset();
    // On older surfaces the bare name was a Help alias, not permission
    // to change the dock. Explicit panel requests still fail closed.
    if (command && command->capability=="setup.search_controls_panel_v1" && preferLegacyPanel &&
        LegacyBarePanel61(text))command.reset();
    if (!command && Unbound60(text))
        command=Invalid("That feature",{},"That setting has no verified voice control here.");
    if (command) {
        static const QRegularExpression question(
            R"(^(?:(?:can|could|would|should|do|does|did|will|may|is|are|has|have) (?:i|we|you|it|this|that|there|the|pass|requiring|setting)\b|(?:how|what|when|where|why|which)\b))");
        if (WrittenQuestion(surface) ||
            ((New62(command->capability) || IsWindow62(*command) || IsTicks63(*command)) && question.match(surface).hasMatch()) ||
            ((LastCarMention(text) || KeyboardMention(text) || Unbound60(text) || New61(command->capability) || New62(command->capability) ||
              IsBazooka64(*command)) &&
             question.match(text).hasMatch()))
            return Invalid(command->name,command->capability,"That sounds like a question about this setting.");
    }
    return command;
}

// The readings of one final, and the cuts of a compound one, repeat the same clauses: each is parsed once per request.
inline QHash<QString,std::optional<Command>> &ParseMemo(bool legacyGoal,bool legacyPanel) {
    static QHash<QString,std::optional<Command>> memos[4];
    return memos[(legacyGoal?2:0)+(legacyPanel?1:0)];
}
inline void ClearParseMemos() {
    for (const bool goal:{false,true}) for (const bool panel:{false,true}) ParseMemo(goal,panel).clear();
}
inline std::optional<Command> Parse(const QString &original, bool preferLegacyGoal=false, bool preferLegacyPanel=false) {
    auto &memo=ParseMemo(preferLegacyGoal,preferLegacyPanel);
    if (const auto known=memo.constFind(original);known!=memo.cend()) return known.value();
    if (OutOfWork()) return {};
    auto command=ParseUncached(original,preferLegacyGoal,preferLegacyPanel);
    if (memo.size()<512) memo.insert(original,command);
    return command;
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

// Also protect angle conditions reached through the older condition
// grammar: an explicit convention question is not an edit or a proposal.
inline QJsonObject GuardExplicitAngleQuestions(const QJsonObject &request,QJsonObject answer) {
    const auto source=request.value("transcript").toString().toLower();
    if (!WrittenQuestion(source))return answer;
    const bool named=source.contains("tminterface") || source.contains("tm interface") ||
        source.contains(".tmi.") || source.contains("forevertas angle") ||
        source.contains("forevertas convention");
    if (!named)return answer;
    const auto hasCondition=[](const QJsonArray &steps) {
        for (const auto &step:steps) {
            const auto cap=step.toObject().value("capability").toString();
            if (cap=="setup.condition" || cap=="setup.review_condition_v1")return true;
        }
        return false;
    };
    bool writes=hasCondition(answer.value("steps").toArray());
    for (const auto &option:answer.value("options").toArray())
        writes=writes || hasCondition(option.toObject().value("steps").toArray());
    if (writes)return Refusal(request,"That sounds like a question about the angle condition. Nothing changed.","invalid");
    return answer;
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
        } else if (type=="ref") {
            if (command.capability!="setup.comparison_inputs_v1" || arg.value("of")!="comparison_input_sources_v1" ||
                !value.isString() || value.toString().isEmpty() || value.toString().size()>160)return false;
        } else if (type=="enum") {
            bool found=false;
            for (const auto &allowed:arg.value("values").toArray())
                if (allowed==value) {found=true; break;}
            if (!value.isString() || !found) return false;
        } else if (type=="bool" && New62(command.capability)) {
            if (key!="enabled" || !value.isBool() || !arg.value("required").toBool())return false;
        } else if (type=="number" && IsBazooka64(command)) {
            const auto v=value.toDouble();
            if (!value.isDouble() || !std::isfinite(v) || v<arg.value("min").toDouble(v) || v>arg.value("max").toDouble(v)) return false;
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
inline bool ContainsFeatureClause(const QString &source, bool preferLegacyGoal=false, bool preferLegacyPanel=false) {
    const auto surface=source.trimmed().toLower();
    if (!Potential(surface) || surface.size()>1024) return false;
    static const QRegularExpression hard(R"((;|[.][ ]+|,[ ]+(?:and )?then | and then | then ))");
    static const QRegularExpression soft(R"((, | and | or ))");
    const auto contains=[&](const QRegularExpression &boundary) {
        auto parts=boundary.globalMatch(surface);
        int end=0, edges=0;
        while (parts.hasNext() && edges++<16) {
            const auto part=parts.next();
            if (Parse(surface.mid(end,part.capturedStart()-end),preferLegacyGoal,preferLegacyPanel) ||
                (end && Parse(surface.left(part.capturedStart()),preferLegacyGoal,preferLegacyPanel)) ||
                Parse(surface.mid(part.capturedEnd()),preferLegacyGoal,preferLegacyPanel)) return true;
            end=part.capturedEnd();
        }
        return false;
    };
    // A hard "then" separates clauses before a conjunction inside a
    // duration range or permitted-directions list can split its arguments.
    return contains(hard) || contains(soft);
}

// Specific, whole commands only. In particular a generic setter, an
// unreviewed reflective app member, or the release version are not permission.
inline std::optional<QJsonObject> Answer(const QJsonObject &request,
                                        const QJsonObject &descriptors,
                                        const QSet<QString> &contextFields) {
    const QString mode=request.value("mode").toString();
    if (mode!="typed" && mode!="speech" && mode!="readings")return std::nullopt;
    const auto text=request.value("transcript").toString();
    const auto context=request.value("context").toObject();
    const bool preferLegacyGoal=!descriptors.contains("setup.race_goal_v1") ||
                                !context.contains("race_goal_choices_v1");
    const bool preferLegacyPanel=!descriptors.contains("setup.search_controls_panel_v1");
    BindBazooka64(context,descriptors,contextFields);
    auto chosen=Parse(text,preferLegacyGoal,preferLegacyPanel);
    const bool compound=!chosen && ContainsFeatureClause(text,preferLegacyGoal,preferLegacyPanel);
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
    bool targetDisagreement=false;
    for (const auto &row:rows) {
        const auto o=row.toObject();
        const auto score=o.value("logprob").toDouble(-std::numeric_limits<double>::infinity());
        if (!std::isfinite(score) || score<best-3.0)continue;
        const auto alt=o.value("text").toString();
        // A target name competing with explicit Start/Stop is never
        // consensus. Equally grounded paraphrases of one target, however,
        // are already compared by the mature native intent binder.
        const auto targetOrPanel=[](const QString &raw) {
            const auto lower=raw.toLower();
            return LiveTarget60(lower) || NamedStartStopPanel60(lower);
        };
        if ((targetOrPanel(text) && SearchLifecycle60(alt)) ||
            (targetOrPanel(alt) && SearchLifecycle60(text))) targetDisagreement=true;
        const auto other=Parse(alt,preferLegacyGoal,preferLegacyPanel);
        if ((LiveTarget60(text.toLower()) || LiveTarget60(alt.toLower())) && Clean(text)!=Clean(alt) &&
            (!chosen || !other || !Equivalent(*chosen,*other))) targetDisagreement=true;
        const bool altCompound=!other && ContainsFeatureClause(alt,preferLegacyGoal,preferLegacyPanel);
        witness=witness || other.has_value() || altCompound;
        if (other ? !chosen || !Equivalent(*chosen,*other) : chosen.has_value() || altCompound) disagreement=true;
    }
    if (!chosen && !compound && !witness && !targetDisagreement)return std::nullopt;
    if (request.value("pending").isObject() ||
        !request.value("final").toBool(true) || request.value("context").toObject().value("pending_choice").toBool()) {
        auto result=Envelope(request);
        result.insert("kind","none");
        result.insert("status_hint","blocked");
        return result;
    }
    if (compound)
        return Refusal(request,"Give that setting as its own command. Nothing changed.");
    if (disagreement || targetDisagreement || invalid)
        return Refusal(request,"The readings disagree about this setting. Nothing changed.","disagree");
    if (!chosen)return std::nullopt;
    if (IsBazooka64(*chosen)) {
        const auto why=!descriptors.contains(chosen->capability) ? chosen->name+" needs a newer ForeverTAS." :
                       Resolve64(context,contextFields);
        if (!why.isEmpty())return Refusal(request,why+" Nothing changed.");
    }
    if (!chosen->error.isEmpty())return Refusal(request,chosen->error+" Nothing changed.","invalid");
    if (New61(chosen->capability) && descriptors.contains(chosen->capability)) {
        const auto why=Resolve61(*chosen,context,contextFields);
        if (!why.isEmpty())return Refusal(request,why+" Nothing changed.");
    }
    if (New62(chosen->capability) && descriptors.contains(chosen->capability)) {
        const auto why=Resolve62(*chosen,context,contextFields,descriptors.value(chosen->capability).toObject());
        if (!why.isEmpty())return Refusal(request,why+" Nothing changed.");
    }
    if (IsWindow62(*chosen)) {
        const auto key=QStringLiteral("condition_search_windows_v1");
        const auto available=context.value(key);
        if (!contextFields.contains(key) || !available.isBool() || !available.toBool())
            return Refusal(request,"This ForeverTAS can't verify clock or attempt windows. Nothing changed.");
    }
    if (!Advertised(*chosen,descriptors) ||
        (chosen->needsAngleContext && !contextFields.contains("orientation_condition_convention_v1"))) {
        if (chosen->capability==QLatin1String(kComparisonShift))
            return Refusal(request,QString::fromLatin1(kComparisonNeedsOrigin)+" Nothing changed.","invalid");
        return Refusal(request,chosen->name+" needs a newer ForeverTAS. Nothing changed.");
    }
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

#include "module/post061_frames.h"
#include "module/post062_graphics.h"
#include "module/post062_windows.h"
#include "module/post063_ticks.h"
#include "module/post064_bazooka.h"

#endif
