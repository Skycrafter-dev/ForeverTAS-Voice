#ifndef FV_VOICE_POST063_TICKS_H
#define FV_VOICE_POST063_TICKS_H

// Conditions of ForeverTAS 0.5.2 that read the latest ticks (ticks_at_least, ticks_ago, sum_ticks, max_ticks) and the
// spin about the car's own axes (car.velocity.localpitch, localyaw, localroll). They use the setup.condition every host
// has: the host compiles the expression before it changes anything, so one without these names refuses the whole request.

#include "app/local_program.h"

namespace fvoice::post052 {

inline constexpr char kTicksName63[] = "Latest-ticks condition";
inline constexpr char kTicksRange63[] = "The latest ticks go back 1 to 32 ticks (0.32 seconds), in whole ticks of 10 ms.";
inline constexpr char kSpinUnit63[] = "Say the spin in degrees or radians per second.";
inline constexpr char kSpinAxis63[] = "Say which spin: local pitch, local yaw or local roll rate.";

inline bool Literal63(const QString &t) {
    return t.contains("velocity.localpitch") || t.contains("velocity.localyaw") || t.contains("velocity.localroll") || t.contains("ticks_at_least") ||
           t.contains("ticks_ago") || t.contains("sum_ticks") || t.contains("max_ticks");
}

// Only an instruction to add a condition: "what is the local pitch rate" and "how long is a tick" stay questions, and an
// alert or a playback command about ticks stays what it is.
inline QString Rule63(const QString &t) {
    static const QRegularExpression lead(QStringLiteral(
        R"(^(?:(?:add|set) (?:a |the )?condition(?: that| where)?:? |(?:require|ensure|make sure)(?: that)? |only (?:accept|count|keep) runs (?:where|when|if) |only (?:when|if|while|where) )(.+)$)"));
    const auto m=lead.match(t);
    return m.hasMatch() ? m.captured(1) : QString{};
}

// Every reading of every request asks this, search plans too: words first, then the phrase itself. The rule can be
// anywhere in the text, so that one said after another command is not dropped from it.
inline bool Potential63(const QString &t) {
    if (Literal63(t)) return true;
    if (!t.contains("condition") && !t.contains("require") && !t.contains("sure") && !t.contains("only ")) return false;
    if (t.contains("tick") || t.contains("second") || t.contains("ms") || t.contains(" s")) {
        static const QRegularExpression span(QStringLiteral(
            R"(\b(?:(?:last|latest|past) |for (?:at least )?)(?:[a-z0-9.-]+ ){0,3}(?:[0-9.]+ ?)?(?:ticks?|milliseconds?|ms|seconds?|secs?|s)\b|\b(?:ticks?|milliseconds?|ms|seconds?|secs?|s) ago\b)"));
        if (span.match(t).hasMatch()) return true;
    }
    if (!t.contains("pitch") && !t.contains("yaw") && !t.contains("roll") && !t.contains("spin") && !t.contains("flip") &&
        !t.contains("rotat") && !t.contains("turn")) return false;
    static const QRegularExpression spin(QStringLiteral(
        R"(\b(?:body |local ?)(?:pitch|yaw|roll)\b|\b(?:pitch|yaw|roll) (?:rate|spin|velocity|speed|angular|rotation)\b|\b(?:deg|degrees?|rad|radians?) ?(?:per|a|/) ?s)"));
    return spin.match(t).hasMatch();
}

inline Command Condition63(const QString &expr) {
    return Command{QString::fromLatin1(kTicksName63),"setup.condition",{{"expr",expr}},{},false};
}
inline Command Invalid63(const char *why) { return Invalid(QString::fromLatin1(kTicksName63),{},QString::fromLatin1(why)); }

inline bool IsTicks63(const Command &c) { return c.name==QLatin1String(kTicksName63); }

inline QString Compare63(const QString &word) {
    static const QSet<QString> above{"above","over","more than","greater than","higher than","faster than",">"};
    static const QSet<QString> below{"below","under","less than","lower than","slower than","<"};
    if (above.contains(word)) return ">";
    if (below.contains(word)) return "<";
    return word==u"at least" || word==u"no less than" || word==u">=" ? QStringLiteral(">=") : QStringLiteral("<=");
}

// "20 ticks", "0.2 seconds", "200 ms" as ticks; -1 when that is no whole number of them in the range.
inline int Ticks63(const QString &number,const QString &unit,int min,int max) {
    if (unit.startsWith(QLatin1String("tick"))) return Int(number,min,max).value_or(-1);
    const auto ms=Milliseconds(number,unit,min*10,max*10,10);
    return ms ? *ms/10 : -1;
}

inline const QString &Relation63() {
    static const QString s=QStringLiteral(
        R"((above|over|more than|greater than|higher than|faster than|at least|no less than|below|under|less than|lower than|slower than|at most|no more than|>=|<=|>|<))");
    return s;
}
inline const QString &Number63() {
    static const QString s=QStringLiteral(R"((-?[0-9]{1,6}(?:[.][0-9]{1,4})?))");
    return s;
}
inline const QString &Span63() {
    static const QString s=QStringLiteral(R"(([0-9]{1,6}(?:[.][0-9]{1,3})?) ?(ticks?|milliseconds?|ms|seconds?|secs?|s))");
    return s;
}
inline const QString &Latest63() {
    static const QString s=QStringLiteral(R"((?:the )?(?:last|latest|past) )")+Span63();
    return s;
}
inline const QString &Is63() {
    static const QString s=QStringLiteral(R"((?: (?:is|was|be|to be|must be|should be|stays?|to stay))? )");
    return s;
}

// A value a rule names, in the unit it was said in; empty when the words are no such value.
struct Value63 { QString expr; const char *problem=nullptr; };
inline Value63 Quantity63(const QString &words,const QString &unit) {
    if (words==u"speed" || words==u"car speed") {
        static const QRegularExpression kmh(R"(^(?:kmh|km/h|kph|kilometers? (?:per|an) hour|kilometres? (?:per|an) hour)?$)");
        static const QRegularExpression ms(R"(^(?:m/s|met(?:er|re)s? (?:per|a) second)$)");
        if (kmh.match(unit).hasMatch()) return {"kmh(car.speed)"};
        if (ms.match(unit).hasMatch()) return {"car.speed"};
        return {{},"Say the speed in km/h or metres per second."};
    }
    if (words==u"height" || words==u"car height" || words==u"y") {
        static const QRegularExpression metres(R"(^(?:m|met(?:er|re)s?)?$)");
        if (metres.match(unit).hasMatch()) return {"car.y"};
        return {{},"Say the height in metres."};
    }
    static const QRegularExpression spin(QStringLiteral(
        R"(^(?:car )?(?:own )?(body |car-local |local ?|own )?(pitch|yaw|roll)(?: (rate|speed|spin|spin rate|spin speed|velocity|angular (?:velocity|speed|rate)|rotation (?:rate|speed)))?$)"));
    const auto m=spin.match(words);
    if (!m.hasMatch()) return {};
    static const QRegularExpression degrees(R"(^(?:degrees?|deg) ?(?:per|a|1|/) ?(?:second|sec|s)$)");
    static const QRegularExpression radians(R"(^(?:radians?|rad) ?(?:per|a|1|/) ?(?:second|sec|s)$)");
    const bool deg=degrees.match(unit).hasMatch();
    if (!deg && !radians.match(unit).hasMatch()) {
        // "local yaw above 20 degrees" is no spin at all; "yaw rate above 3" is one without its unit.
        if (m.captured(3).isEmpty() && m.captured(1).isEmpty()) return {};
        return {{},kSpinUnit63};
    }
    if (m.captured(1).isEmpty())
        return {{},"Say local pitch, local yaw or local roll rate for the spin about the car's own axis."};
    const auto read=QStringLiteral("car.velocity.local")+m.captured(2);
    return {deg ? QStringLiteral("deg(%1)").arg(read) : read};
}

// "speed above 300", "the car on the ground": the condition those words already are, for one tick.
inline Value63 OneTick63(const QString &words) {
    if (words.contains(u',') || words.contains(u';') || words.contains(" then ")) return {{},"Give that condition as its own command."};
    auto now=words;
    static const QRegularExpression been(R"( (?:has been|have been|had been|was|were) )");
    now.replace(been,QStringLiteral(" is "));
    QString problem;
    const auto program=forevertas::app::ParseLocalProgram(QStringLiteral("require ")+now,problem);
    if (!program || program->steps.isEmpty()) return {};
    QStringList rules;
    for (const auto &step:program->steps) {
        const auto expr=step.fields.value("expr").toString();
        if (step.kind!=u"condition" || expr.isEmpty()) return {};
        if (expr.contains("inside(") || expr.contains("outside(") || expr.contains("avoids("))
            return {{},"By voice, a box can't be checked over the latest ticks."};
        if (expr.contains("last_") || expr.contains("iterations") || expr.contains("time_since"))
            return {{},"The latest ticks can't be read together with the search's own time."};
        rules << expr;
    }
    if (rules.size()>1)
        for (auto &rule:rules)
            if (rule.contains(" or ",Qt::CaseInsensitive)) rule=u'('+rule+u')';
    return {rules.join(" and ")};
}

inline std::optional<Command> ParseLiteral63(const QString &surface) {
    if (!Literal63(surface)) return {};
    auto expr=Rule63(surface.startsWith(QLatin1String("please ")) ? surface.mid(7) : surface).trimmed();
    if (expr.isEmpty()) return {};
    while (expr.endsWith(u'.')) expr.chop(1);
    // One plain rule of the condition language. The host's compiler checks what it says.
    static const QRegularExpression plain(R"(^[a-z0-9_.,()<>=!+*/ -]{3,240}$)");
    static const QRegularExpression compares(R"([<>=]|^ticks_at_least\()");
    int depth=0;
    for (const auto c:expr) {
        depth+=c==u'(' ? 1 : c==u')' ? -1 : 0;
        if (depth<0) break;
    }
    if (depth!=0 || !plain.match(expr).hasMatch() || !compares.match(expr).hasMatch())
        return Invalid63("Write it as one condition, for example car.velocity.localpitch > 3.");
    if (expr.contains("inside(") || expr.contains("outside(") || expr.contains("avoids("))
        return Invalid63("By voice, a box can't be checked over the latest ticks.");
    return Condition63(expr);
}

inline std::optional<Command> ParseTicks63(const QString &surface,const QString &t) {
    if (!Potential63(surface) && !Potential63(t)) return {};
    if (auto literal=ParseLiteral63(surface)) return literal;
    auto r=Rule63(t);
    if (r.isEmpty()) return {};
    r.replace(QStringLiteral("car's "),QStringLiteral("car "));
    if (r.startsWith(QLatin1String("the "))) r=r.mid(4);
    const auto value=[](const Value63 &v,const auto &build) -> std::optional<Command> {
        if (v.problem) return Invalid63(v.problem);
        if (v.expr.isEmpty()) return {};
        return Condition63(build(v.expr));
    };
    const auto num=[](const QString &n) { return n; };
    const QString unit=QStringLiteral(R"((?: ?([a-z/][a-z/ ]{0,30}?(?: 1 second)?))?)");
    const QString over=QStringLiteral(R"( (?:in|over|during|within|for|of|across) )");

    // The car turns over: a direction is a sign, none is either one.
    static const QRegularExpression turnsAt(QStringLiteral(
        R"(^(?:car |it )(?:is )?(flips?|flipping|pitch(?:es|ing)|rolls?|rolling|yaws?|yawing|spins?|spinning|rotates?|rotating|turns?|turning)(?: over)?(?: (forwards?|backwards?))? )")+
        Relation63()+u' '+QStringLiteral(R"(([0-9]{1,6}(?:[.][0-9]{1,4})?))")+unit+u'$');
    if (const auto m=turnsAt.match(r);m.hasMatch()) {
        const auto verb=m.captured(1),way=m.captured(2);
        const auto axis=verb.startsWith(u'f') || verb.startsWith(u'p') || !way.isEmpty() ? "pitch" :
                        verb.startsWith(QLatin1String("rol")) ? "roll" : verb.startsWith(u'y') ? "yaw" : nullptr;
        if (!way.isEmpty() && !(verb.startsWith(u'f') || verb.startsWith(u'p') || verb.startsWith(u's') || verb.startsWith(QLatin1String("ro")) || verb.startsWith(u't')))
            return Invalid63(kSpinAxis63);
        const auto spin=Quantity63(QStringLiteral("body ")+(axis ? axis : "yaw")+QStringLiteral(" rate"),m.captured(5));
        if (spin.problem) return Invalid63(spin.problem);
        if (!axis) return Invalid63(kSpinAxis63);
        const auto op=Compare63(m.captured(3)), n=num(m.captured(4));
        if (way.startsWith(u'b')) return Condition63(spin.expr+u' '+op+u' '+n);
        if (way.startsWith(u'f')) return Condition63(QStringLiteral("0 - ")+spin.expr+u' '+op+u' '+n);
        return Condition63(QStringLiteral("abs(%1) ").arg(spin.expr)+op+u' '+n);
    }

    // How far it turned over the latest ticks.
    static const QRegularExpression turned(QStringLiteral(
        R"(^(?:car |it )(?:to have |has |have )?(flipped|pitched|rolled|yawed|spun|rotated|turned)(?: over)?(?: (forwards?|backwards?))?(?: )")+
        Relation63()+QStringLiteral(R"()? ([0-9]{1,5}(?:[.][0-9]{1,4})?) ?(degrees?|deg|radians?|rad)(?: (forwards?|backwards?))?)")+over+Latest63()+u'$');
    if (const auto m=turned.match(r);m.hasMatch()) {
        const auto verb=m.captured(1);
        const auto way=m.captured(2).isEmpty() ? m.captured(6) : m.captured(2);
        if (!m.captured(2).isEmpty() && !m.captured(6).isEmpty()) return Invalid63("Say one direction, forwards or backwards.");
        const bool sideways=verb==u"rolled" || verb==u"yawed";
        const auto axis=verb==u"flipped" || verb==u"pitched" || (!way.isEmpty() && !sideways) ? "pitch" :
                        way.isEmpty() && verb==u"rolled" ? "roll" : way.isEmpty() && verb==u"yawed" ? "yaw" : nullptr;
        if (!axis) return Invalid63("Say how it turned: flipped forwards or backwards, rolled or yawed.");
        const int n=Ticks63(m.captured(7),m.captured(8),1,32);
        if (n<0) return Invalid63(kTicksRange63);
        auto sum=QStringLiteral("sum_ticks(%1, car.velocity.local%2) * 0.01").arg(n).arg(QLatin1String(axis));
        if (m.captured(5).startsWith(u'd')) sum=QStringLiteral("deg(%1)").arg(sum);
        const auto rest=u' '+(m.captured(3).isEmpty() ? QStringLiteral(">=") : Compare63(m.captured(3)))+u' '+m.captured(4);
        if (way.startsWith(u'b')) return Condition63(sum+rest);
        if (way.startsWith(u'f')) return Condition63(QStringLiteral("0 - ")+sum+rest);
        return Condition63(QStringLiteral("abs(%1)").arg(sum)+rest);
    }

    // Speed or height gained or lost.
    static const QRegularExpression gained(QStringLiteral(
        R"(^(?:car |it )?(?:to have |has |have )?(gained|gains?|lost|loses?|climbed|climbs?|dropped|drops?)(?: )")+Relation63()+
        QStringLiteral(R"()? ([0-9]{1,6}(?:[.][0-9]{1,4})?) ?([a-z/]+(?: (?:per|an|a) (?:hour|second))?)(?: (?:of|in) (speed|height))?)")+over+Latest63()+u'$');
    if (const auto m=gained.match(r);m.hasMatch()) {
        const auto verb=m.captured(1);
        const bool height=verb.startsWith(u'c') || verb.startsWith(u'd') || m.captured(5)==u"height" ||
                          m.captured(4)==u"m" || (m.captured(4).startsWith(QLatin1String("met")) && !m.captured(4).contains(u' '));
        const int n=Ticks63(m.captured(6),m.captured(7),1,31);
        const auto q=Quantity63(height && m.captured(5)!=u"speed" ? "height" : "speed",m.captured(4));
        if (q.problem) return Invalid63(q.problem);
        if (n<0) return Invalid63("A change goes back 1 to 31 ticks (0.31 seconds), in whole ticks of 10 ms.");
        const auto then=QStringLiteral("ticks_ago(%1, %2)").arg(n).arg(q.expr);
        const bool more=verb.startsWith(u'g') || verb.startsWith(u'c');
        return Condition63((more ? q.expr+QStringLiteral(" - ")+then : then+QStringLiteral(" - ")+q.expr)+u' '+
                           (m.captured(2).isEmpty() ? QStringLiteral(">=") : Compare63(m.captured(2)))+u' '+m.captured(3));
    }

    // The average, highest or lowest of the latest ticks.
    static const QRegularExpression of(QStringLiteral(
        R"(^(?:car )?(average|mean|highest|top|maximum|max|peak|largest|lowest|minimum|min|smallest) ([a-z][a-z -]{0,40}?))")+over+Latest63()+Is63()+
        Relation63()+u' '+Number63()+unit+u'$');
    if (const auto m=of.match(r);m.hasMatch()) {
        const auto which=m.captured(1);
        const int n=Ticks63(m.captured(3),m.captured(4),1,32);
        const auto q=Quantity63(m.captured(2),m.captured(7));
        if (q.expr.isEmpty() && !q.problem) return Invalid63("Say speed, height or a local pitch, yaw or roll rate over the latest ticks.");
        if (!q.problem && n<0) return Invalid63(kTicksRange63);
        const auto rest=u' '+Compare63(m.captured(5))+u' '+m.captured(6);
        return value(q,[&](const QString &v) {
            if (which==u"average" || which==u"mean") return QStringLiteral("sum_ticks(%1, %2) / %1").arg(n).arg(v)+rest;
            if (which==u"lowest" || which==u"smallest" || which.startsWith(QLatin1String("min")))
                return QStringLiteral("0 - max_ticks(%1, 0 - %2)").arg(n).arg(v)+rest;
            return QStringLiteral("max_ticks(%1, %2)").arg(n).arg(v)+rest;
        });
    }

    // A value as it was some ticks ago.
    static const QRegularExpression ago(QStringLiteral(R"(^([a-z][a-z -]{0,40}?)(?: was)? )")+Span63()+QStringLiteral(" ago")+Is63()+
        Relation63()+u' '+Number63()+unit+u'$');
    static const QRegularExpression agoLast(QStringLiteral(R"(^([a-z][a-z -]{0,40}?) was )")+Relation63()+u' '+Number63()+
        QStringLiteral(R"( ?([a-z/]+(?: (?:per|an|a) (?:hour|second))?) )")+Span63()+QStringLiteral(" ago$"));
    auto m=ago.match(r);
    const bool last=!m.hasMatch();
    if (last) m=agoLast.match(r);
    if (m.hasMatch()) {
        const int n=Ticks63(m.captured(last?5:2),m.captured(last?6:3),0,31);
        const auto q=Quantity63(m.captured(1),m.captured(last?4:6));
        if (q.expr.isEmpty() && !q.problem) return Invalid63("Say speed, height or a local pitch, yaw or roll rate some ticks ago.");
        if (!q.problem && n<0) return Invalid63("A value can be read 0 to 31 ticks ago (0.31 seconds), in whole ticks of 10 ms.");
        return value(q,[&](const QString &v) {
            return QStringLiteral("ticks_ago(%1, %2) ").arg(n).arg(v)+Compare63(m.captured(last?2:4))+u' '+m.captured(last?3:5);
        });
    }

    // A rule that held on some or all of the latest ticks.
    static const QRegularExpression some(QStringLiteral(
        R"(^(.+?) (?:(?:on|in|for|during) )?at least ([0-9]{1,3}|once)(?: ticks?)?(?: out)? (?:of|in|during|over) )")+Latest63()+u'$');
    static const QRegularExpression every(QStringLiteral(
        R"(^(.+?) (?:for|during|over|throughout|(?:on|in) (?:all|every one)(?: of)?)(?: all(?: of)?)? )")+Latest63()+u'$');
    static const QRegularExpression lasting(QStringLiteral(R"(^(.+?) for (?:at least )?)")+Span63()+u'$');
    static const QRegularExpression unclear(QStringLiteral(R"(^(.+?) (?:in|within|on|of) )")+Latest63()+u'$');
    const auto held=[&](const QString &words,const QString &k,const QString &number,const QString &u) -> std::optional<Command> {
        // The words before the ticks can name a spin or a setting this grammar has no other rule for.
        static const QRegularExpression plain(QStringLiteral(R"(^([a-z][a-z -]{0,40}?))")+Is63()+Relation63()+u' '+Number63()+unit+u'$');
        Value63 rule;
        if (const auto p=plain.match(words);p.hasMatch() && (words.contains("pitch") || words.contains("yaw") || words.contains("roll")))
            if (const auto q=Quantity63(p.captured(1),p.captured(4));q.problem || q.expr.contains("velocity.local"))
                rule=q.problem ? q : Value63{q.expr+u' '+Compare63(p.captured(2))+u' '+p.captured(3)};
        if (rule.expr.isEmpty() && !rule.problem) rule=OneTick63(words);
        if (rule.problem) return Invalid63(rule.problem);
        if (rule.expr.isEmpty()) return {};
        const int n=Ticks63(number,u,1,32);
        if (n<0) return Invalid63(kTicksRange63);
        const int count=k.isEmpty() ? n : k==u"once" ? 1 : Int(k,1,32).value_or(-1);
        if (count<0 || count>n) return Invalid63("Say at least 1 tick, and no more than the latest ticks you name.");
        return Condition63(QStringLiteral("ticks_at_least(%1, %2, %3)").arg(count).arg(n).arg(rule.expr));
    };
    if (const auto s=some.match(r);s.hasMatch()) return held(s.captured(1),s.captured(2),s.captured(3),s.captured(4));
    if (const auto e=every.match(r);e.hasMatch()) return held(e.captured(1),{},e.captured(2),e.captured(3));
    if (const auto l=lasting.match(r);l.hasMatch()) return held(l.captured(1),{},l.captured(2),l.captured(3));
    if (const auto u=unclear.match(r);u.hasMatch())
        if (const auto command=held(u.captured(1),{},u.captured(2),u.captured(3)))
            return command->error.isEmpty() ? Invalid63("Say \"for the last 10 ticks\", or \"on at least 1 of the last 10 ticks\".") : *command;

    // A spin now.
    static const QRegularExpression now(QStringLiteral(R"(^([a-z][a-z -]{0,40}?))")+Is63()+Relation63()+u' '+Number63()+unit+
        QStringLiteral(R"(( (?:in either direction|either way|in any direction))?$)"));
    if (const auto s=now.match(r);s.hasMatch()) {
        const auto q=Quantity63(s.captured(1),s.captured(4));
        if (!q.problem && !q.expr.contains("velocity.local")) return {};  // speed and height have their own rules
        const auto rest=u' '+Compare63(s.captured(2))+u' '+s.captured(3);
        return value(q,[&](const QString &v) {
            return (s.captured(5).isEmpty() ? v : QStringLiteral("abs(%1)").arg(v))+rest;
        });
    }
    return {};
}

}  // namespace fvoice::post052
#endif
