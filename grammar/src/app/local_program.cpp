#include "app/local_program.h"
#include "app/local_number_normalizer.h"
#include "app/local_frames.h"
#include "app/local_pass_window.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include <cmath>
#ifdef FV_PARSE_MEMO
#include "module/work.h"
#endif

namespace forevertas::app {
namespace {

QRegularExpression Rx(const char *pattern) {
    QRegularExpression rx(QString::fromUtf8(pattern), QRegularExpression::CaseInsensitiveOption);
    rx.optimize();
    return rx;
}

QRegularExpression Rx(const QString &pattern) {
    QRegularExpression rx(pattern,QRegularExpression::CaseInsensitiveOption);
    rx.optimize();
    return rx;
}

bool IsNumber(const QString &t) {
    static const auto rx = Rx(R"(^-?\d+(?:\.\d+)?(?:st|nd|rd|th|s|m|ms|x)?$)");
    return rx.match(t).hasMatch();
}
bool IsUnit(const QString &t) {
    static const QSet<QString> units{"m", "meter", "meters", "metre", "metres", "s", "sec", "secs", "second", "seconds",
                                     "ms", "millisecond", "milliseconds", "km/h", "kmh", "kph", "km", "kilometers",
                                     "per", "hour", "minutes", "minute", "ticks", "tick"};
    return units.contains(t);
}
bool IsPunct(const QString &t) { return t == u"," || t == u"." || t == u";" || t == u"!" || t == u"?"; }
bool IsDirection(const QString &t) {
    static const QSet<QString> dirs{"front", "ahead", "behind", "back", "left", "right", "above", "below", "under",
                                    "over", "up", "down", "upwards", "downwards", "forward", "forwards", "backward",
                                    "backwards"};
    return dirs.contains(t);
}

// Stage 1: fillers, self-corrections, restarts and repetitions.
QStringList Repair(QStringList t, bool *retracted) {
    static const QSet<QString> fillers{"um", "umm", "uh", "uhh", "er", "erm", "hmm", "ah", "oh", "basically",
                                       "literally", "like"};
    QStringList out;
    for (int i = 0; i < t.size(); ++i) {
        if (fillers.contains(t[i])) continue;
        if (i + 1 < t.size() && ((t[i] == u"you" && t[i + 1] == u"know") || (t[i] == u"kind" && t[i + 1] == u"of") ||
                                 (t[i] == u"sort" && t[i + 1] == u"of"))) { ++i; continue; }
        out << t[i];
    }
    t = out;
    // Self-corrections: REPARANDUM [,] MARKER [,] REPAIR -> REPAIR.
    static const QList<QStringList> markers{
        {"no", "wait"}, {"wait", "no"}, {"i", "mean"}, {"make", "that"}, {"or", "rather"}, {"scratch", "that"},
        {"let", "me", "rephrase"}, {"no", "no"}, {"no"}, {"sorry"}, {"rather"}, {"correction"}, {"wait"}, {"actually"}};
    for (int guard = 0; guard < 8; ++guard) {
        int at = -1, len = 0;
        for (int i = 1; i < t.size() && at < 0; ++i) {
            for (const auto &m : markers) {
                if (i + m.size() > t.size()) continue;
                bool same = true;
                for (int k = 0; k < m.size(); ++k) same = same && t[i + k] == m[k];
                // A correction marker follows something and is set off by a pause
                // or stands between two values ("5 m no 6 m").
                if (!same) continue;
                const bool pauseBefore = IsPunct(t[i - 1]);
                const bool valueBefore = IsNumber(t[i - 1]) || IsUnit(t[i - 1]) || IsDirection(t[i - 1]);
                if (!pauseBefore && !valueBefore && m.first() != u"i" && m.first() != u"scratch" && m.first() != u"make")
                    continue;
                at = i; len = m.size(); break;
            }
        }
        if (at < 0) break;
        // "..., no sliding": "no" before a state of the car negates it; it corrects nothing.
        static const QSet<QString> states{"sliding", "drifting", "skidding", "falling", "airborne", "braking", "rising",
                                          "climbing", "descending", "dropping", "flying", "gear", "spinning"};
        if (len == 1 && t[at] == u"no" && states.contains(t.value(at + 1))) {
            t[at] = QStringLiteral("not");
            continue;
        }
        // "10 ahead actually , size ...": a weak marker that ends its clause is only an afterthought.
        if (len == 1 && (t[at] == u"wait" || t[at] == u"actually") && (at + 1 >= t.size() || IsPunct(t[at + 1])) &&
            at > 0 && !IsPunct(t[at - 1])) {
            t.removeAt(at);
            continue;
        }
        int r = at + len;
        while (r < t.size() && IsPunct(t[r])) ++r;
        int stop = r;
        while (stop < t.size() && !IsPunct(t[stop])) ++stop;
        QStringList repair = t.mid(r, stop - r);
        // "make it 7.9 behind": the value is the correction.
        if (repair.size() > 2 && repair[0] == u"make" && (repair[1] == u"it" || repair[1] == u"that") &&
            (IsNumber(repair[2]) || IsDirection(repair[2]))) {
            t = t.mid(0, r) + repair.mid(2) + t.mid(stop);
            stop -= 2;
            repair = repair.mid(2);
        }
        // "wait" and "actually" are often only a pause: they correct only what
        // the repair can replace (same shape, a placement, the same verb or noun).
        const bool weak = len == 1 && (t[at] == u"wait" || t[at] == u"actually");
        const auto keepBoth = [&] { t = t.mid(0, at) + t.mid(at + len); };
        static const QSet<QString> giveUp{"forget", "never", "cancel", "nothing", "stop", "don't", "do"};
        if (repair.isEmpty() || giveUp.contains(repair.first())) { *retracted = true; return {}; }
        // "box target 5 m ahead, no, only when sliding": a condition after the marker adds a restriction; it replaces
        // nothing ("5 m, no, 6 m" still corrects, value for value).
        static const QSet<QString> conditionLead{"only", "when", "while", "whenever", "if", "unless", "provided"};
        if (conditionLead.contains(repair.first())) { keepBoth(); continue; }
        int end = at;  // reparandum ends before the marker (and its pause)
        while (end > 0 && IsPunct(t[end - 1])) --end;
        int start = -1;
        if (t[at] == u"scratch" || (t[at] == u"let" && t.value(at + 1) == u"me")) {
            start = 0;  // start over
        } else if (std::any_of(repair.begin(), repair.end(), [](const QString &w) { return IsDirection(w); }) &&
                   std::any_of(repair.begin(), repair.end(), [](const QString &w) { return IsNumber(w); })) {
            // A placement corrects the placement before it, in either order
            // ("behind 12 , wait , 10 ahead"; "behind the car by 8.2 m ... 7.9 behind").
            int dir = -1, num = -1;
            for (int i = end - 1; i >= 0 && !IsPunct(t[i]) && (dir < 0 || num < 0); --i) {
                if (dir < 0 && IsDirection(t[i])) dir = i;
                if (num < 0 && IsNumber(t[i])) num = i;
            }
            if (dir >= 0 && num >= 0) {
                start = std::min(dir, num);
                int last = std::max(dir, num);
                if (last + 1 < end && IsUnit(t[last + 1])) ++last;
                // placement replaced; the rest of that clause stays; the marker and the repair's own place go
                t = t.mid(0, start) + repair + t.mid(last + 1, end - last - 1) + t.mid(stop);
                continue;
            }
            if (weak) { keepBoth(); continue; }
            // "5 m , no , 6 m in front of the car": only the value was said before; the repair places it.
            if (num >= 0 && dir < 0) start = num;
        } else if (IsNumber(repair.first())) {
            // The same shape before the marker ("11 by 4 ; no , 10 by 4"): numbers
            // where the repair has numbers, the same words elsewhere.
            const auto shapeOf = [&](const QString &w) { return IsNumber(w) ? QStringLiteral("#") : w; };
            int span = 1;
            while (span < repair.size() && (IsNumber(repair[span]) || repair[span] == u"by" || repair[span] == u"x" ||
                                            repair[span] == u"to" || repair[span] == u"and" || IsUnit(repair[span]))) ++span;
            // "10 by 4 , no wait , 9.5 by 4 meters": a unit at the end of the repair need not be in what it corrects.
            int shape = span;
            while (shape > 1 && IsUnit(repair[shape - 1])) --shape;
            for (int sp : {span, shape}) {
                for (int i = end - sp; i >= 0 && start < 0 && sp > 1; --i) {
                    bool same = true;
                    for (int k = 0; k < sp && same; ++k) same = shapeOf(t[i + k]) == shapeOf(repair[k]);
                    if (same) start = i;
                }
                if (start >= 0 || sp == shape) break;
            }
            if (start < 0 && weak) { keepBoth(); continue; }
            for (int i = end - 1; i >= 0 && start < 0; --i) if (IsNumber(t[i])) start = i;
        } else if (IsDirection(repair.first())) {
            for (int i = end - 1; i >= 0 && start < 0; --i) if (IsDirection(t[i])) start = i;
            // "5 metres left of the car , left , sorry , right": the same direction said again corrects with it.
            if (start >= 0) {
                int k = start - 1;
                while (k >= 0 && IsPunct(t[k])) --k;
                if (k < start - 1) {
                    for (int j = k, n = 0; j >= 0 && n < 6 && !(t[j] == u"and" || t[j] == u"then"); --j, ++n)
                        if (t[j] == t[start]) {
                            // keep the clause, put the repair's direction in place of the first one
                            t[j] = repair.first();
                            repair = repair.mid(1);
                            t = t.mid(0, k + 1) + repair + t.mid(stop);
                            start = -2;
                            break;
                        }
                }
            }
            if (start == -2) continue;
        } else {
            static const QSet<QString> verbs{"turn", "switch", "set", "show", "hide", "open", "close", "start", "stop", "use",
                                             "make", "play", "pause", "add", "remove", "delete", "enable", "disable", "rename",
                                             "save", "export", "copy", "list", "go", "jump", "select", "change", "put", "clear",
                                             "reset", "undo", "duplicate", "move", "restart", "evaluate", "ping", "share"};
            static const QSet<QString> function{"as", "to", "at", "the", "a", "an", "by", "in", "of", "for", "from", "called",
                                                "named", "into", "on", "with", "and"};
            for (int i = end - 1; i >= 0 && start < 0; --i) if (t[i] == repair.first()) start = i;
            if (start < 0 && verbs.contains(repair.first())) {
                // A new command replaces the clause it corrects.
                start = end;
                while (start > 0 && !IsPunct(t[start - 1]) && t[start - 1] != u"and" && t[start - 1] != u"then") --start;
                if (weak) {
                    // ... unless it is about something else ("timeframe 3 to 6 first ... actually make a box target").
                    static const QSet<QString> nouns{"box", "target", "window", "timeframe", "frame", "size", "condition",
                        "tab", "pass", "passes", "search", "setup", "panel", "replay", "map", "input", "inputs", "camera", "speed"};
                    bool shared = false;
                    for (int i = start; i < end && !shared; ++i)
                        shared = t[i] == repair.first() || (nouns.contains(t[i]) && repair.contains(t[i])) ||
                                 (!function.contains(t[i]) && !verbs.contains(t[i]) && t[i].size() > 2 && repair.contains(t[i]));
                    if (!shared) { keepBoth(); continue; }
                }
            }
            if (start < 0) {
                start = end;
                for (int k = 0; k < repair.size() && start > 0 && !function.contains(t[start - 1]) && !IsPunct(t[start - 1]); ++k) --start;
                // A name corrects the whole name after its slot: "save this setup as my test setup , no , speed run".
                int j = start - 1;
                while (j >= 0 && !IsPunct(t[j]) && !function.contains(t[j]) && !verbs.contains(t[j])) --j;
                if (j >= 0 && j < start - 1 && (t[j] == u"as" || t[j] == u"called" || t[j] == u"named" || t[j] == u"to")) start = j + 1;
            }
        }
        if (start < 0) { *retracted = true; return {}; }
        // "in front" is one direction: "5 m in front of the car , no , behind" replaces both words.
        if (start > 0 && t[start] == u"front" && t[start - 1] == u"in") --start;
        t = t.mid(0, start) + t.mid(r);
    }
    // Restarts and repetitions: "set a , set a box" / "the the box".
    for (bool changed = true; changed;) {
        changed = false;
        for (int n = 4; n >= 1 && !changed; --n)
            for (int i = 0; i + 2 * n <= t.size() && !changed; ++i) {
                int j = i + n;
                const bool pause = j < t.size() && IsPunct(t[j]);
                if (pause) ++j;
                if (j + n > t.size()) continue;
                bool same = true;
                for (int k = 0; k < n; ++k) same = same && t[i + k] == t[j + k] && !IsNumber(t[i + k]);
                if (same) { t = t.mid(0, i) + t.mid(j); changed = true; }
            }
    }
    return t;
}

// A statement is context, not a command: "i m recording", "this run is faster", "i m done with this
// workspace". Not when it holds a negation, condition, hedge, wish, time or number the request would lose.
bool IsStatement(const QString &c) {
    static const auto statement = Rx(
        R"(^(?:i\s*'?\s*m|i am|we\s*'?\s*re|we are|it\s*'?\s*s|it is|this is|that\s*'?\s*s|that is|thats|there\s*'?\s*s|there is|because|cause|since)\b(?!\s+(?:going to|about to)\b)|^(?:this|that|the|my|our|these|those)(?:\s+\w+){1,3}\s+(?:is|are|was|were|seems|looks|feels)\b)");
    static const auto risk = Rx(
        R"(\b(?:not|never|no|don|didn|won|if|unless|only|when|whenever|until|wait|cancel|instead|but|or|tomorrow|tonight|later|soon|want|need|like)\b|n't|\d)");
    return statement.match(c).hasMatch() && !risk.match(c).hasMatch();
}

// Stage 2: clauses. Joiners split, except "and" between two numbers
// ("between 6.3 and 7 seconds") and a pause inside a size ("5 m , by 2").
struct ProgramClause {QStringList words;bool joinedByAnd;};
QList<ProgramClause> Clauses(const QStringList &t) {
    QList<ProgramClause> out;
    QStringList cur;
    bool joined=false;
    const auto flush = [&](bool soft=false) {
        if (!cur.isEmpty()) {out.append(ProgramClause{cur,joined});cur.clear();joined=soft;}
        else if(!soft)joined=false; // a comma before "and" remains a hard boundary
    };
    for (int i = 0; i < t.size(); ++i) {
        const auto &w = t[i];
        if (IsPunct(w)) { flush(); continue; }
        if (w == u"and") {
            const bool numberBefore = i > 0 && (IsNumber(t[i - 1]) || IsUnit(t[i - 1]));
            const bool numberAfter = i + 1 < t.size() && IsNumber(t[i + 1]);
            if (numberBefore && numberAfter) { cur << w; continue; }  // "6.3 and 7 seconds"
            const bool then=i+1<t.size() && t[i+1]==u"then";
            flush(!then);
            if(then)++i;
            continue;
        }
        // "after that", "afterwards", "next", "finally", "once that is done", "followed by".
        if (w == u"after" && i + 1 < t.size() && (t[i + 1] == u"that" || t[i + 1] == u"this")) { flush(); ++i; continue; }
        if (w == u"once" && i + 2 < t.size() && t[i + 1] == u"that" && (t[i + 2] == u"is" || t[i + 2] == u"done")) {
            flush(); i += t.value(i + 3) == u"done" ? 3 : 2; continue; }
        if (w == u"followed" && i + 1 < t.size() && t[i + 1] == u"by") { flush(); ++i; continue; }
        static const QSet<QString> nextVerbs{"set", "make", "show", "hide", "open", "close", "list", "start", "stop", "add",
            "remove", "use", "put", "go", "play", "pause", "enable", "disable", "save", "rename", "change", "switch", "turn",
            "place", "create", "give", "let", "i", "we", "please", "can", "could"};
        if (w == u"next" && !(i + 1 >= t.size() || IsPunct(t[i + 1]) || nextVerbs.contains(t[i + 1]))) { cur << w; continue; }
        if ((w == u"afterwards" || w == u"afterward" || w == u"finally" || w == u"lastly" || w == u"next") &&
            (cur.isEmpty() || i == 0 || IsPunct(t[i - 1]) || t[i - 1] == u"and" || t[i - 1] == u"then")) { flush(); continue; }
        if ((w == u"then" || w == u"also" || w == u"plus") && !cur.isEmpty()) { flush(); continue; }
        // "this run is faster so use ...": the statement before "so" is context.
        if (w == u"so" && !cur.isEmpty() && t.value(i + 1) != u"that" && IsStatement(cur.join(u' '))) { cur.clear(); continue; }
        if (w == u"also" || w == u"then" || w == u"plus" || w == u"so" || w == u"and" || w == u"first") continue;
        cur << w;
    }
    flush();
    return out;
}

// Comparison words -> operator; "not" flips.
QString Operator(QString words, bool *ok) {
    words = words.simplified();
    *ok = true;
    static const QList<QPair<QRegularExpression, QString>> ops{
        {Rx(R"(^(?:greater than or equal to|more than or equal to|higher than or equal to|above or equal to|at least|no less than|not less than|not lower than|no lower than|no smaller than|not below|>=)$)"), ">="},
        {Rx(R"(^(?:less than or equal to|lower than or equal to|below or equal to|at most|no more than|not more than|not higher than|no higher than|no greater than|no bigger than|not above|<=)$)"), "<="},
        {Rx(R"(^(?:not equal to|not|different from|other than|!=)$)"), "!="},
        {Rx(R"(^(?:higher than|greater than|bigger than|larger than|more than|above|over|exceeding|exceeds|beyond|>)$)"), ">"},
        {Rx(R"(^(?:lower than|less than|smaller than|below|under|beneath|<)$)"), "<"},
        {Rx(R"(^(?:equal to|equals|equal|exactly|=|==)$)"), "="}};
    for (const auto &[rx, op] : ops)
        if (rx.match(words).hasMatch()) return op;
    *ok = false;
    return {};
}

QString Flip(const QString &op) {
    static const QHash<QString, QString> f{{">", "<="}, {"<", ">="}, {">=", "<"}, {"<=", ">"}, {"=", "!="}, {"!=", "="}};
    return f.value(op);
}

// Native Y-up orientation. CarAnglesFromRotation sets cosRoll's
// denominator to Ryy and pitch in [-pi/2, pi/2]; outside gimbal lock
// the sign of the physical up vector's world-Y equals cos(roll).
QString UpDirection(bool up,bool negated) {
    if (up) return negated
        ? QStringLiteral("(abs(deg(car.roll)) >= 90 or abs(deg(car.pitch)) >= 90)")
        : QStringLiteral("(abs(deg(car.roll)) < 90 and abs(deg(car.pitch)) < 90)");
    return negated
        ? QStringLiteral("(abs(deg(car.roll)) <= 90 or abs(deg(car.pitch)) >= 90)")
        : QStringLiteral("(abs(deg(car.roll)) > 90 and abs(deg(car.pitch)) < 90)");
}

// One condition clause -> condition-language expression, or empty.
QString Condition(QString c, bool negated) {
    c = c.simplified();
    static const auto negativeWord = Rx(R"(\b(?:negative|minus)\s+(?=\d))");
    c.replace(negativeWord, QStringLiteral("-"));
    auto posture=c;
    if(posture.startsWith("be "))posture=posture.mid(3);
    else if (posture.startsWith("to be ")) posture=posture.mid(6);
    static const auto roofOrientation=Rx(R"(^(?:(?:has |is )?(?:flipped|rolled) (?:onto|on to) (?:its|the) roof|(?:has |is )?flipped upside down)$)");
    if (posture=="upside down" || posture=="inverted" || posture=="belly up" || posture=="on its roof" ||
        roofOrientation.match(posture).hasMatch()) return UpDirection(false,negated);
    if (posture=="upright" || posture=="right side up") return UpDirection(false,!negated);
    static const auto attitude=Rx(R"(^(?:(?:the |my )?car(?:'s)? )?(roll|pitch|yaw)(?: (?:of (?:(?:the|my|our) )?car|angle(?: of (?:(?:the|my|our) )?car)?))? (?:(?:should|must|has to|needs to) be |(?:is|stays|sits|remains) )?(strictly above|strictly below|above|below|over|under|greater than|higher than|less than|smaller than|lower than|at least|at most|no more than|no less than|exceeds?|equal to|not equal to|equals|[<>]=?|!?=) (-?\d+(?:\.\d+)?)(?: (degrees?|deg|radians?|rad))?$)");
    // A named signed Euler angle is not an inverted-car predicate.
    // Preserve the host's raw radians and strict zero boundary.
    static const auto signedAngle=Rx(R"(^(?:a )?(positive|negative) (roll|pitch|yaw)(?: angle)?$)");
    if (const auto m=signedAngle.match(c);m.hasMatch()) {
        const auto op=m.captured(1)==QLatin1String("positive")?QStringLiteral(">"):QStringLiteral("<");
        return QStringLiteral("car.")+m.captured(2)+" "+(negated?Flip(op):op)+" 0";
    }
    static const auto signedAttitude=Rx(R"(^(?:(?:the |my )?car(?:'s)? )?(roll|pitch|yaw)(?: angle)? (?:(?:should|must) be |(?:is|stays) )?(positive|negative)$)");
    if(const auto m=signedAttitude.match(c);m.hasMatch()) {
        const auto op=m.captured(2)=="positive"?QStringLiteral(">"):QStringLiteral("<");
        return QStringLiteral("car.")+m.captured(1)+" "+(negated?Flip(op):op)+" 0";
    }
    if(const auto m=attitude.match(c);m.hasMatch()){
        const auto op=m.captured(2),n=m.captured(3),unit=m.captured(4);
        const auto axis=QStringLiteral("car.")+m.captured(1);
        static const QHash<QString, QString> comparisons{
            {"strictly above",">"},{"strictly below","<"},{"above",">"},{"over",">"},
            {"greater than",">"},{"higher than",">"},{"exceed",">"},{"exceeds",">"},{"below","<"},{"under","<"},{"less than","<"},{"smaller than","<"},{"lower than","<"},
            {"at least",">="},{"at most","<="},{"no more than","<="},{"no less than",">="},{"equals","="},{"equal to","="},{"not equal to","!="}};
        const auto cmp=comparisons.value(op,op);
        return (unit.startsWith("rad") || (unit.isEmpty() && n.toDouble()==0.)?axis:"deg("+axis+")")+
                " "+(negated?Flip(cmp):cmp)+" "+n;
    }
    // "z is 3 or more" / "speed 100 or less": the operator after its value.
    static const auto orMore = Rx(R"(\b(?:is\s+)?(-?\d+(?:\.\d+)?)\s+or\s+(?:more|greater|higher|above|over|bigger|larger)\b)");
    static const auto orLess = Rx(R"(\b(?:is\s+)?(-?\d+(?:\.\d+)?)\s+or\s+(?:less|lower|below|under|smaller|fewer)\b)");
    c.replace(orMore, QStringLiteral("at least \\1"));
    c.replace(orLess, QStringLiteral("at most \\1"));
    // The axis said after its value: "above 20 on z" is "z above 20".
    static const auto axisAfter = Rx(R"(^(.*?)(-?\d+(?:\.\d+)?)\s+(?:on|in|along)\s+(?:the\s+)?(x|y|z)(?:\s+axis)?$)");
    if (const auto m = axisAfter.match(c); m.hasMatch() && !m.captured(1).contains(QRegularExpression(QStringLiteral("\\b[xyz]\\b"))))
        c = QStringLiteral("%1 %2%3").arg(m.captured(3), m.captured(1), m.captured(2)).simplified();
    static const auto aheadOfAxis=Rx(R"(^(?:(?:to )?be )?((?:strictly )?(?:above|below|over|under|greater than|less than|at least|at most|greater than or equal to|less than or equal to))\s+(?:(?:the )?(?:car[' ]?s? )?(?:position |coordinate )?)?([xyz])(?:\s+(?:of|value of|coordinate of))?\s+(-?\d+(?:\.\d+)?)(\s*(?:m|meters?|metres?))?$)");
    if(const auto m=aheadOfAxis.match(c);m.hasMatch())
        c=m.captured(2)+u' '+QString(m.captured(1)).remove(QStringLiteral("strictly "))+u' '+m.captured(3)+m.captured(4);
    static const auto explicitAxis=Rx(R"(^(?:the )?(?:car[' ]?s? )?(position|coordinate|velocity|speed)\s+(?:on |along |in )?(?:the )?([xyz])(?:[ -](?:axis|component|direction))?\s+(.+)$)");
    if(const auto m=explicitAxis.match(c);m.hasMatch())
        c=m.captured(2)+(m.captured(1)=="velocity"||m.captured(1)=="speed"?QStringLiteral(" velocity "):QStringLiteral(" "))+m.captured(3);
    // Comparisons on car quantities: "car y higher than 87", "x to be greater than or equal to 3".
    static const auto cmp = Rx(
        R"((?:the\s+)?(?:car\s*(?:'s\s*)?)?(?:(x|y|z)|(height|altitude|elevation)|(speed|velocity))(?:\s+(?:position|coordinate|coord|value|component|axis))?(?:\s+(x|y|z))?(?:\s+(speed|velocity))?\s+(?:is\s+|be\s+|being\s+|must\s+be\s+|should\s+be\s+|has\s+to\s+be\s+|to\s+be\s+|of\s+|stays?\s+|remains?\s+)?((?:not\s+)?(?:greater|higher|bigger|larger|more|less|lower|smaller|above|over|below|under|beneath|exceeding|exceeds|beyond|equal|equals|exactly|at least|at most|no less|no more|no lower|no higher|no smaller|no greater|no bigger|different|other)(?:\s+than)?(?:\s+or\s+equal)?(?:\s+to)?|>=|<=|!=|==|=|>|<)\s*)" "(-?\\d+(?:\\.\\d+)?)" R"((?:\s*(km/h|kmh|kph|kilometers per hour|m/s|meters per second|metres per second|mph|miles per hour|m|meters|metres))?$)");
    if (const auto m = cmp.match(c); m.hasMatch() && m.capturedStart() == 0) {
        bool ok = false;
        QString op = Operator(m.captured(6), &ok);
        if (!ok) return {};
        if (negated) op = Flip(op);
        QString value = m.captured(7);
        const QString unit = m.captured(8);
        const bool speedUnit = !unit.isEmpty() && (unit.contains(u'/') || unit.contains(QLatin1String("per")) || unit.startsWith(u'k') || unit == u"mph");
        const bool lengthUnit = !unit.isEmpty() && !speedUnit;
        const bool aboutSpeed = !m.captured(3).isEmpty() || !m.captured(5).isEmpty();
        if ((aboutSpeed && lengthUnit) || (!aboutSpeed && speedUnit)) return {};  // "speed above 18 metres": not a speed
        if (unit == u"mph" || unit.startsWith(QLatin1String("miles"))) value = QString::number(value.toDouble() * 1.609344, 'g', 12);
        // Signed component expressions read metres/second even when the
        // spoken unit is km/h (or mph converted above). A bare component is SI.
        const bool component=(!m.captured(1).isEmpty()&&!m.captured(5).isEmpty()) ||
                             (!m.captured(3).isEmpty()&&!m.captured(4).isEmpty());
        if(component && speedUnit && !(unit.startsWith(u"m/") || unit.startsWith(u"meters per") || unit.startsWith(u"metres per")))
            value=QString::number(value.toDouble()/3.6,'g',12);
        if (!m.captured(1).isEmpty() && !m.captured(5).isEmpty())  // "y velocity above 2"
            return QStringLiteral("car.velocity.%1 %2 %3").arg(m.captured(1).toLower(), op, value);
        if (!m.captured(3).isEmpty()) {  // speed / velocity
            if (!m.captured(4).isEmpty()) return QStringLiteral("car.velocity.%1 %2 %3").arg(m.captured(4), op, value);
            if (unit.startsWith(u"m/") || unit.startsWith(u"meters per") || unit.startsWith(u"metres per"))
                return QStringLiteral("car.speed %1 %2").arg(op, value);
            return QStringLiteral("kmh(car.speed) %1 %2").arg(op, value);
        }
        const QString axis = !m.captured(1).isEmpty() ? m.captured(1).toLower() : QStringLiteral("y");
        return QStringLiteral("car.position.%1 %2 %3").arg(axis, op, value);
    }
    // "less than 200 km/h": a speed comparison without its subject.
    static const auto bareSpeed = Rx(R"(^((?:not\s+)?(?:greater|higher|more|faster|less|lower|slower|above|over|below|under|at least|at most)(?:\s+than)?(?:\s+or\s+equal)?(?:\s+to)?)\s+)" "(-?\\d+(?:\\.\\d+)?)" R"(\s*(km/h|kmh|kph|mph)$)");
    if (const auto m = bareSpeed.match(c); m.hasMatch()) {
        bool ok = false;
        QString words = m.captured(1);
        words.replace(QStringLiteral("faster"), QStringLiteral("greater")).replace(QStringLiteral("slower"), QStringLiteral("less"));
        QString op = Operator(words, &ok);
        if (ok) {
            if (negated) op = Flip(op);
            const QString v = m.captured(3) == u"mph" ? QString::number(m.captured(2).toDouble() * 1.609344, 'g', 12) : m.captured(2);
            return QStringLiteral("kmh(car.speed) %1 %2").arg(op, v);
        }
    }
    // Curated conditions.
    struct Phrase { QRegularExpression rx; const char *expr; const char *negatedExpr; };
    static const QList<Phrase> table{
        {Rx(R"(\b(?:travel(?:l)?ing|moves?|goes|moving|going|heading|driving|flying)\s+(?:up|upwards|upward|uphill)\b|\b(?:upwards|upward|uphill|climbing|rising|ascending)\b|^(?:up|going up)$|\b(?:upward|upwards|vertical up)\s+motion\b)"),
         "car.velocity.y > 0", "car.velocity.y <= 0"},
        // Falling = in the air and going down (no wheel on the ground, vertical speed below 0); going down a slope is
        // "descending" / "downhill" below.
        {Rx(R"(\b(?:falling|dropping|free\s*falling)\b)"),
         "car.wheels.frontleft.groundcontact = 0 AND car.wheels.frontright.groundcontact = 0 AND car.wheels.backleft.groundcontact = 0 AND car.wheels.backright.groundcontact = 0 AND car.velocity.y < 0",
         "car.wheels.frontleft.groundcontact = 1 OR car.wheels.frontright.groundcontact = 1 OR car.wheels.backleft.groundcontact = 1 OR car.wheels.backright.groundcontact = 1 OR car.velocity.y >= 0"},
        {Rx(R"(\b(?:travel(?:l)?ing|moves?|goes|moving|going|heading|driving)\s+(?:down|downwards|downward|downhill)\b|\b(?:downwards|downward|downhill|descending)\b|^(?:down|going down)$|\b(?:downward|downwards)\s+motion\b)"),
         "car.velocity.y < 0", "car.velocity.y >= 0"},
        {Rx(R"(\b(?:sliding|drifting|skidding)\b)"), "car.sliding = 1", "car.sliding = 0"},
        // Airborne = no wheel touches the ground (docs/CONDITIONS.md: car.wheels.*.groundcontact); on the ground = one does.
        {Rx(R"(\b(?:airborne|in the air|off the ground|not touching the ground|no wheels? on the ground)\b)"),
         "car.wheels.frontleft.groundcontact = 0 AND car.wheels.frontright.groundcontact = 0 AND car.wheels.backleft.groundcontact = 0 AND car.wheels.backright.groundcontact = 0",
         "car.wheels.frontleft.groundcontact = 1 OR car.wheels.frontright.groundcontact = 1 OR car.wheels.backleft.groundcontact = 1 OR car.wheels.backright.groundcontact = 1"},
        {Rx(R"(\b(?:on the ground|grounded|touching the ground)\b)"),
         "car.wheels.frontleft.groundcontact = 1 OR car.wheels.frontright.groundcontact = 1 OR car.wheels.backleft.groundcontact = 1 OR car.wheels.backright.groundcontact = 1",
         "car.wheels.frontleft.groundcontact = 0 AND car.wheels.frontright.groundcontact = 0 AND car.wheels.backleft.groundcontact = 0 AND car.wheels.backright.groundcontact = 0"},
        {Rx(R"(\bon (?:all )?(?:four|4) wheels\b)"),
         "car.wheels.frontleft.groundcontact = 1 AND car.wheels.frontright.groundcontact = 1 AND car.wheels.backleft.groundcontact = 1 AND car.wheels.backright.groundcontact = 1",
         "car.wheels.frontleft.groundcontact = 0 OR car.wheels.frontright.groundcontact = 0 OR car.wheels.backleft.groundcontact = 0 OR car.wheels.backright.groundcontact = 0"},
    };
    // A phrase holds the whole condition: what is left must be filler
    // ("the car must be happy while travelling upward" is not "upward").
    static const QSet<QString> filler{"the", "car", "is", "but", "be", "being", "must", "should", "when", "while", "it", "we",
        "are", "goes", "moves", "moving", "going", "travelling", "traveling", "heading", "driving", "flying", "still", "always", "only",
        "in", "a", "an", "keep", "keeps", "stay", "stays", "its", "has", "have", "to", "needs", "need", "so", "that",
        "were", "was", "currently", "condition", "motion", "require", "required", "once", "i", "am", "i'm", "im", "we", "we're"};
    const auto onlyFiller = [&](const QRegularExpressionMatch &m) {
        for (const auto &w : (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).split(u' ', Qt::SkipEmptyParts))
            if (!filler.contains(w)) return false;
        return true;
    };
    for (const auto &p : table)
        if (const auto m = p.rx.match(c); m.hasMatch() && onlyFiller(m)) return QString::fromLatin1(negated ? p.negatedExpr : p.expr);
    static const auto gear = Rx(R"(\b(?:in\s+)?gear\s+(?:is\s+|=\s*|equals\s+|of\s+)?(\d)\b|\b(\d)(?:st|nd|rd|th)\s+gear\b)");
    if (const auto m = gear.match(c); m.hasMatch() && onlyFiller(m))
        return QStringLiteral("car.gear %1 %2").arg(negated ? QStringLiteral("!=") : QStringLiteral("="),
                                                    m.captured(1).isEmpty() ? m.captured(2) : m.captured(1));
    static const auto cps = Rx(R"(\b(after|past|before)\s+(?:the\s+)?(?:checkpoint|cp)\s*(\d+)\b|\b(after|past|before)\s+(?:the\s+)?(\d+)(?:st|nd|rd|th)\s+(?:checkpoint|cp)\b)");
    if (const auto m = cps.match(c); m.hasMatch() && onlyFiller(m)) {
        const auto when = m.captured(1).isEmpty() ? m.captured(3) : m.captured(1);
        const auto n = m.captured(2).isEmpty() ? m.captured(4) : m.captured(2);
        QString op = when == u"before" ? QStringLiteral("<") : QStringLiteral(">=");
        if (negated) op = Flip(op);
        return QStringLiteral("car.cps %1 %2").arg(op, n);
    }
    // "after reaching / passing / going through checkpoint 2", "beyond checkpoint 2", "from checkpoint 2 on".
    static const auto reaching = Rx(R"(\b(?:after\s+(?:reaching|passing|taking|crossing|hitting|getting|collecting|going\s+through|getting\s+(?:to|through|past))|beyond|from|following|post|later\s+than)\s+(?:the\s+)?(?:checkpoint|cp)\s*(\d+)(?:\s+(?:on|onwards|onward))?\b)");
    // "(when / once) it reaches checkpoint 2", "2 checkpoints passed", "checkpoint 2 or later", "at least checkpoint 2".
    static const auto reaches = Rx(R"(^(?:(?:it|the car|we|i|you)\s+)?(?:reaches|reached|gets\s+to|got\s+to|hits|hit|passes|passed|crosses|crossed|takes|took|collects|collected|pass|reach|hit|get\s+to)\s+(?:the\s+)?(?:checkpoint|cp)\s+(\d+)$|^(\d+)\s+checkpoints?\s+(?:passed|taken|reached|crossed|done|collected)$|^(?:checkpoint|cp)\s+(\d+)\s+or\s+(?:later|after|beyond|more)$|^at\s+least\s+(?:checkpoint|cp)\s+(\d+)$|^after\s+(?:the\s+car|it|we|i)\s+(?:reaches|passes|hits|gets\s+to|crosses)\s+(?:checkpoint|cp)\s+(\d+)$|^after\s+(?:checkpoint|cp)\s+(\d+)\s+is\s+(?:done|passed|reached|taken)$|^(?:checkpoint|cp)\s+(\d+)\s+(?:onwards|onward|on)$)");
    if (const auto m = reaches.match(c); m.hasMatch()) {
        QString n;
        for (int k = 1; k <= 7 && n.isEmpty(); ++k) n = m.captured(k);
        return QStringLiteral("car.cps %1 %2").arg(negated ? QStringLiteral("<") : QStringLiteral(">="), n);
    }
    if (const auto m = reaching.match(c); m.hasMatch() && onlyFiller(m) &&
        (!m.captured(0).startsWith(QLatin1String("from")) || m.captured(0).contains(QRegularExpression(QStringLiteral(R"(\s(?:on|onwards|onward)$)")))))
        return QStringLiteral("car.cps %1 %2").arg(negated ? QStringLiteral("<") : QStringLiteral(">="), m.captured(1));
    static const auto reached = Rx(R"(\b(?:checkpoint|cp)\s+(\d+)\s+(?:is\s+|has\s+been\s+|was\s+)?(?:reached|passed|taken|crossed)\b)");
    if (const auto m = reached.match(c); m.hasMatch() && onlyFiller(m))
        return QStringLiteral("car.cps %1 %2").arg(negated ? QStringLiteral("<") : QStringLiteral(">="), m.captured(1));
    static const auto inside = Rx(R"(\b(?:inside|in|within)\s+(box\s*\d+|shape\s*\d+)\b)");
    if (const auto m = inside.match(c); m.hasMatch() && !negated && onlyFiller(m))
        return QStringLiteral("inside(%1)").arg(QString(m.captured(1)).remove(u' '));
    return {};
}

struct Parsed {
    QList<LocalProgramStep> steps;
    QString unknown;
    QString problem;  // the reason to show when a clause was understood but has two meanings
    bool declaresBox = false;  // an explicit declaration in this same program
    int dropped = 0;  // statement clauses left out
};

// "2 to 4 seconds before checkpoint 2": race times and a condition, or times counted from the checkpoint? `rest` is
// what follows the window's times in its clause. A comma, "only", "while" or "and" keeps the condition apart.
QString WindowOffsetProblem(const QString &rest) {
    static const auto counted = Rx(R"(^\s*(before|after|past|beyond|following|post|from|prior to|later than)\b.*\b(?:checkpoints?|cp)\b)");
    const auto m = counted.match(rest);
    if (!m.hasMatch()) return {};
    static const auto number = Rx(R"(\b(\d+)(?:st|nd|rd|th)?\b)");
    const auto n = number.match(rest);
    const auto side = m.captured(1);
    // The words offered are ones that work.
    return QStringLiteral("Is the window in race time, or counted from the checkpoint? For race time, say “…, only %1 checkpoint %2”. Nothing changed.")
        .arg(side == u"before" || side == u"prior to" ? QStringLiteral("before") : QStringLiteral("after"),
             n.hasMatch() ? n.captured(1) : QStringLiteral("2"));
}

// The same command said twice ("previous tab, uh, go back one tab") is one command.
bool SameCommand(const LocalIntent &a, const LocalIntent &b) {
    const bool plain = !a.replayEvent && !a.replayChoice && !a.passWindow && !a.openedReplaySeek &&
                       !b.replayEvent && !b.replayChoice && !b.passWindow && !b.openedReplaySeek;
    return plain && a.action == b.action && a.argument == b.argument && a.integer == b.integer && a.rate == b.rate &&
           a.optionValue == b.optionValue && a.predicate.channel == b.predicate.channel &&
           a.predicate.access == b.predicate.access && a.pickupReference == b.pickupReference &&
           a.replayFollowup == b.replayFollowup;
}

// Converse about dimensions without conflating them with position, and
// about a named Point without treating its measured placement as a nudge.
// These rewrites are complete clauses. They feed the existing validated
// geometry and selection paths rather than creating new host operations.
QString GroundGeometryWording(const QString &c) {
    if (c.size()>192) return {};
    const auto amount=[](const QString &value) {
        return value.isEmpty()||value=="a"?QStringLiteral("1"):
               value.startsWith("half")?QStringLiteral("0.5"):value;
    };
    if (c.contains(QLatin1String("box"))) {
        static const auto physical=Rx(R"(^(?:shift (?:the |my )?box (up(?:wards?)?|down(?:wards?)?) by (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?)\s*,? (?:same size|same dimensions)|(?:raise|lower) (?:the |my )?whole box (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?)\s*,? (?:don't|do not) stretch it|(?:the |my )?box is a bit (?:high|low)\s*,? (raise|lower) it by (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?)|make (?:the |my )?box (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?) (higher|lower)|i want (?:the |my )?box (higher|lower) by (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?)\s*,? (?:same size|same dimensions))$)");
        if (const auto m=physical.match(c);m.hasMatch()) {
            const auto direction=m.captured(1)+m.captured(4)+m.captured(7)+m.captured(8);
            const bool lower=direction.startsWith("down") || direction=="lower" || c.startsWith("lower ");
            return QStringLiteral("move the box ")+(lower?"down ":"up ")+
                amount(m.captured(2)+m.captured(3)+m.captured(5)+m.captured(6)+m.captured(9))+" m";
        }
        static const auto addDimension=Rx(R"(^(?:add|subtract) (\d+(?:\.\d+)?|half(?: a)?|a)\s*(?:m|metres?|meters?) (to|from) (?:the |my )?(?:(width|length|height) of (?:the |my )?(?:selected |current )?(?:target )?box|(?:selected |current )?(?:target )?box (width|length|height))$)");
        if (const auto m=addDimension.match(c);m.hasMatch()) {
            const bool add=c.startsWith("add ");
            if (add!=(m.captured(2)=="to")) return {};
            return (add?QStringLiteral("increase"):QStringLiteral("reduce"))+" the box "+
                (m.captured(3).isEmpty()?m.captured(4):m.captured(3))+" by "+
                amount(m.captured(1))+" m";
        }
        static const auto changeBy=Rx(R"(^(?:(widen|narrow|lengthen|shorten) (?:the |my )?(?:selected |current )?(?:target )?box by (?:another )?(\d+(?:\.\d+)?|half(?: a)?|a)(?: more)?\s*(?:m|metres?|meters?)|(raise|lower|increase|reduce|decrease) (?:only )?(?:the |my )?(?:selected |current )?(?:target )?box (width|length|height) by (\d+(?:\.\d+)?|half(?: a)?|a)\s*(?:m|metres?|meters?)(?: without moving it)?)$)");
        if (const auto m=changeBy.match(c);m.hasMatch()) {
            const auto v=m.captured(1).isEmpty()?m.captured(3):m.captured(1);
            const auto dim=m.captured(1).isEmpty()?m.captured(4):(v=="widen"||v=="narrow"?"width":"length");
            if ((v=="raise" || v=="lower") && dim!="height") return {};
            const auto n=m.captured(2).isEmpty()?m.captured(5):m.captured(2);
            return (v=="narrow"||v=="shorten"||v=="lower"||v=="reduce"||v=="decrease"?QStringLiteral("reduce"):QStringLiteral("increase"))+
                " the box "+dim+" by "+amount(n)+" m";
        }
        static const auto extra=Rx(R"(^give (?:the |my )?(?:selected |current )?(?:target )?box (?:an extra (\d+(?:\.\d+)?|half(?: a)?|a)?\s*(?:m|metres?|meters?) of |(\d+(?:\.\d+)?|half(?: a)?|a) more\s*(?:m|metres?|meters?) on (?:the )?)(width|length|height)$)");
        if (const auto m=extra.match(c);m.hasMatch()) {
            const auto n=m.captured(1).isEmpty()?m.captured(2):m.captured(1);
            return "increase the box "+m.captured(3)+" by "+amount(n)+" m";
        }
        static const auto comparative=Rx(R"(^(?:(?:the |my )?box (?:should|must) be (\d+(?:\.\d+)?|half(?: a)?|a)\s*(?:m|metres?|meters?) (wider|narrower|longer|shorter|taller)|make (?:the |my )?box (wider|narrower|longer|shorter|taller) by (?:another )?(\d+(?:\.\d+)?|half(?: a)?|a)(?: more)?\s*(?:m|metres?|meters?)|change it to be (\d+(?:\.\d+)?|half(?: a)?|a)\s*(?:m|metres?|meters?) (wider|narrower|longer|shorter|taller) than (?:the |my )?box is(?: now)?)$)");
        if (const auto m=comparative.match(c);m.hasMatch()) {
            const auto n=!m.captured(1).isEmpty()?m.captured(1):!m.captured(4).isEmpty()?m.captured(4):m.captured(5);
            const auto dim=!m.captured(2).isEmpty()?m.captured(2):!m.captured(3).isEmpty()?m.captured(3):m.captured(6);
            return QStringLiteral("make the box ")+amount(n)+" m "+dim;
        }
        // A footprint edit has two named axes and an explicitly retained
        // height. Don't infer a third dimension or a new target.
        static const auto namedFootprint=Rx(R"(^(?:set|change) (?:the |my )?(?:selected |current )?(?:target )?box(?:'s)? (length|width) to (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?\s*[,;]? (?:and )?(?:the )?(length|width) to (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?\s*[,;]? (?:without changing (?:the |its )?height|keep (?:the |its )?height (?:unchanged|the same)|keeping (?:the |its )?height (?:unchanged|the same))$)");
        if (const auto m=namedFootprint.match(c);m.hasMatch() && m.captured(1)!=m.captured(3)) {
            const bool lengthFirst=m.captured(1)==QLatin1String("length");
            return QStringLiteral("resize the box to ")+m.captured(lengthFirst?2:4)+" by "+m.captured(lengthFirst?4:2);
        }
        if (c.contains(QLatin1String(" by ")) || c.contains(QLatin1String(" x ")) || c.contains(QLatin1String(" long ")) || c.contains(QLatin1String(" wide "))) {
            static const auto footprint=Rx(R"(^(?:give (?:the |my )?box (?:a )?|(?:i want )?(?:the |my )?box (?:to be |(?:should|must) be )?|make it |(?:set|resize) (?:the |my )?(?:selected |current )?(?:target )?box to )(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)? (?:by|x) (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?(?: footprint| again for (?:the |my )?target box|\s*,?\s*(?:same height(?: as before)?|with the same height|keeping (?:the )?height the same))$)");
            if (const auto m=footprint.match(c);m.hasMatch())
                return "resize the box to "+m.captured(1)+" by "+m.captured(2);
            static const auto orthogonal=Rx(R"(^(?:(?:i want )?(?:the |my )?box(?: to be| should be| must be)?|make (?:the |my )?box) (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)? (long|wide) (?:and|by) (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)? (long|wide)(?:\s*,?\s+(?:keeping|with) (?:the )?same height)?$)");
            if (const auto m=orthogonal.match(c);m.hasMatch() && m.captured(2)!=m.captured(4)) {
                if (m.captured(2)=="long") return "resize the box to "+m.captured(1)+" by "+m.captured(3);
                return "resize the box to "+m.captured(3)+" by "+m.captured(1);
            }
        }
    }
    if (c.contains(QLatin1String("target")) && (c.contains("toward")||c.contains("away")||c.contains("between"))) {
        static const auto approach=Rx(R"(^(?:pull|bring|move) (?:the |my )?(?:selected |current )?target toward(?:s)? (?:the |my )?car by (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?)$)");
        static const auto diverge=Rx(R"(^(?:move|push) (?:the |my )?(?:selected |current )?target (?:away from (?:me|(?:my |the )?car) by (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?)|(?:another )?(\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?) away from (?:me|(?:my |the )?car))$)");
        static const auto apart=Rx(R"(^put (\d+(?:\.\d+)?|a) more\s*(?:m|metres?|meters?) between (?:the |my )?car and (?:the |my )?(?:selected |current )?target$)");
        if (const auto m=approach.match(c);m.hasMatch())
            return "move the target closer by "+amount(m.captured(1))+" m";
        if (const auto m=diverge.match(c);m.hasMatch())
            return "move the target further by "+amount(m.captured(1)+m.captured(2))+" m";
        if (const auto m=apart.match(c);m.hasMatch())
            return "move the target further by "+amount(m.captured(1))+" m";
    }
    if (c.contains(QLatin1String("point"))) {
        static const auto carForward=Rx(R"(^(?:(?:i want|make|drop|put|place|position) (?:a |the |my )?(?:target point|point target|point)(?: that is| to be| back to)?|(?:change|switch) to (?:the )?point\s*,? and (?:put|place) that point) (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?) (?:in front of (?:the |my )?car|ahead of (?:the |my )?car|ahead of me|forward from where (?:the |my )?car is|down (?:the |my )?car heading)$)");
        static const auto directionFirst=Rx(R"(^(?:put|place|position) (?:a |the |my )?(?:target point|point target|point) in front of (?:the |my )?car by (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)$)");
        for (const auto *form : {&carForward,&directionFirst})
            if (const auto m=form->match(c);m.hasMatch())
                return "place a point "+m.captured(1)+" m ahead of the car";
    }
    return {};
}

// Anchored, unit-bearing geometry requests. A bare pronoun edits the active
// object; unlike box_place/box_size this must NEVER allocate a new box.
bool CoreGeometry(const QString &source, Parsed &out) {
    const auto grounded=GroundGeometryWording(source);
    const auto &c=grounded.isEmpty()?source:grounded;
    // Signed displacement along the actual car↔target ray is a distinct
    // host capability; it is not car-forward/backward translation.
    static const auto radial = Rx(R"(^(?:(?:move|shift|nudge|bring|push|pull) (?:it|(?:the |my )?(?:current |selected )?target) )?(?:(?:a (?:little|bit)|slightly|a little bit) )?(closer|nearer|further|farther)(?: (?:to|from|away from) (?:the |my )?car| away)?(?: (?:by |like |about |another )?(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?))?$)");
    static const auto radialAfter = Rx(R"(^(?:move|shift|nudge|bring|push|pull) (?:it|(?:the |my )?(?:current |selected )?target) (?:(?:a bit|a little|a little bit)|(?:by |like |about )?(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)) (closer|nearer|further|farther)(?: (?:to|from|away from) (?:the |my )?car| away)?$)");
    const auto ra=radial.match(c),rb=radialAfter.match(c);
    if(ra.hasMatch()||rb.hasMatch()){
        const auto dir=ra.hasMatch()?ra.captured(1):rb.captured(2);
        const auto amount=ra.hasMatch()?ra.captured(2):rb.captured(1);
        const double n=amount.isEmpty()?1.:amount.toDouble();
        if(n<0.0001||n>2000)return false;
        out.steps.append({QStringLiteral("target_radial_v1"),
            QJsonObject{{"direction",(dir=="closer"||dir=="nearer")?"closer":"further"},{"distance_m",n}},{}});
        return true;
    }
    static const auto slight=Rx(R"(^(?:(?:move|shift|nudge) (?:it|(?:the |my )?(?:current |selected )?target) )?(?:a little bit|a bit|a little|slightly) (?:to (?:the )?)?(left|right|up|down|forward|back)$)");
    if(const auto m=slight.match(c);m.hasMatch()){
        const auto d=m.captured(1);
        const auto axis=d=="left"||d=="right"?"left_m":d=="up"||d=="down"?"up_m":"ahead_m";
        const double sign=d=="right"||d=="down"||d=="back"?-1.:1.;
        out.steps.append({QStringLiteral("target_translate_v1"),QJsonObject{{"frame","car"},{axis,sign}},{}});
        return true;
    }
    static const auto point = Rx(R"(^(?:put|place|set|position) (?:a |the |my )?(?:target point|point target|point)(?: at)? (.+)$)");
    static const auto move = Rx(R"(^(?:move|shift|translate|nudge|push|pull) (it|(?:the |my |that )?(?:current |selected )?(?:target point|point target|target box|target|box|point)) (.+)$)");
    static const auto relative = Rx(R"(^(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?\s*(?:to (?:the )?)?(in front(?: of)?|ahead(?: of)?|forward(?:s| of)?|behind|back(?:ward(?:s)?)?|left(?: of)?|right(?: of)?|up(?:wards?)?|above|higher|down(?:wards?)?|below|lower)(?: (?:the |my )?(?:car|vehicle))?$)");
    static const auto directionFirst = Rx(R"(^(ahead|forward(?:s)?|back(?:ward(?:s)?)?|left|right|up(?:wards?)?|down(?:wards?)?) (?:by )?(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?$)");
    static const auto xyz = Rx(R"(^(?:x\s*)(-?\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?\s+(?:y\s*)(-?\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?\s+(?:z\s*)(-?\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?$)");
    static const auto worldTriplet = Rx(R"(^(?:world (?:coordinates|position)|coordinates) ?(-?\d+(?:\.\d+)?)\s+(-?\d+(?:\.\d+)?)\s+(-?\d+(?:\.\d+)?)$)");
    static const auto delta = Rx(R"(^make (?:it|(?:the |my )?(?:selected |current )?(?:target|box)) (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)? (wider|narrower|longer|shorter|taller|lower)$)");
    static const auto dimension = Rx(R"(^(set|increase|reduce|decrease) (?:its|(?:the |my )?(?:current |selected )?(?:target|box)'?s?) (width|length|height) (by|to) (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?$)");
    static const auto absolute = Rx(R"(^(?:resize|size|shrink|grow|enlarge|set (?:the )?size of) (?:it|(?:the |my )?(?:current |selected )?(?:target|box)) to (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?\s+(?:by|x)\s+(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?(?:\s+(?:by|x)\s+(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)?)?$)");
    // A named selected object, a signed translation, and an optional
    // magnitude. Keep this distinct from setting the object's dimensions.
    static const auto heightVerb=Rx(R"(^(lower|raise|lift) (it|(?:the |my )?(?:selected |current )?(?:box|point|target))(?: (?:by )?(\d+(?:\.\d+)?)\s*(?:m|metres?|meters?))?$)");
    static const auto heightAdjective=Rx(R"(^make (it|(?:the |my )?(?:selected |current )?(?:box|point|target)) (lower|higher)$)");
    static const auto putDelta=Rx(R"(^put (my (?:box|point|target)|the (?:selected |current )?(?:box|point|target)|it) (up|down|left|right|back|forward) (?:by )?(\d+(?:\.\d+)?)\s*(m|metres?|meters?)(?: again)?$)");
    static const auto putDeltaReversed=Rx(R"(^(?:put|place) (my (?:box|point|target)|the (?:selected |current )?(?:box|point|target)|it) (\d+(?:\.\d+)?)\s*(m|metres?|meters?) (up|down|left|right|back|backward|backwards|forward|forwards)(?: again)?$)");
    static const auto relativeToCurrent=Rx(R"(^(it|(?:my |the )?(?:target|box|point)) (?:must|should|needs to) be (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?) (above|below|ahead(?: of)?|behind|left of|right of) where (it|(?:my |the )?(?:target|box|point)) is(?: now)?$)");
    // Existing-object aliases always use a measured delta and the same
    // selected-object capability; they never fall back to box allocation.
    static const auto heldHeight = Rx(R"(^(?:i want )?(it|(?:the |my |that )?(?:box|point|target)) (?:should be|must be|needs to be|to be) (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?) (lower|higher|(?:more )?backwards?|further forward than it is)$)");
    static const auto dropBy = Rx(R"(^(drop|back) ((?:the |my |that )?(?:box|point|target))(?: (?:up|by))? (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?)$)");
    static const auto takeSide = Rx(R"(^take ((?:the |my |that )?(?:box|point|target)) (?:over )?to the (left|right) by (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)$)");
    static const auto offsetCurrent = Rx(R"(^(?:put|shift|move) ((?:the |my |that )?(?:target box|box|point|target)) (\d+(?:\.\d+)?|a)\s*(?:m|metres?|meters?) (?:(behind|above|below) its current spot|(?:farther|further) (left|right) than it is)$)");
    const auto unitAmount = [](const QString &quantity) {
        return quantity == u"a" ? QStringLiteral("1") : quantity;
    };
    auto motion=c;
    if(const auto m=heightVerb.match(c);m.hasMatch())
        motion="move "+m.captured(2)+" "+(m.captured(1)=="lower"?"down":"up")+" "+(m.captured(3).isEmpty()?QStringLiteral("1"):m.captured(3))+" m";
    else if(const auto m=heightAdjective.match(c);m.hasMatch())
        motion="move "+m.captured(1)+" "+(m.captured(2)=="lower"?"down":"up")+" 1 m";
    else if(const auto m=putDelta.match(c);m.hasMatch())
        motion="move "+m.captured(1)+" "+m.captured(2)+" "+m.captured(3)+" m";
    else if(const auto m=putDeltaReversed.match(c);m.hasMatch()) {
        auto direction=m.captured(4);
        if(direction=="backward" || direction=="backwards")direction="back";
        if(direction=="forwards")direction="forward";
        motion="move "+m.captured(1)+" "+direction+" "+m.captured(2)+" m";
    }
    else if(const auto m=relativeToCurrent.match(c);m.hasMatch()) {
        // The subject is the object being moved. The anchor must be its
        // own current position, not a second object we can't read here.
        const auto subject=m.captured(1).section(u' ',-1);
        const auto anchor=m.captured(4).section(u' ',-1);
        if (subject!="it" && anchor!="it" && anchor!=subject) return false;
        // A known shape can ground a deictic subject because the host
        // checks it against the current selection and never switches it.
        const auto selected=subject=="it" && anchor!="it"?m.captured(4):m.captured(1);
        motion="move "+selected+u' '+unitAmount(m.captured(2))+" m "+m.captured(3);
    }
    else if(const auto m=heldHeight.match(c);m.hasMatch()) {
        const auto d=m.captured(3);
        motion="move "+m.captured(1)+" "+(d==u"lower"?"down":d==u"higher"?"up":d.contains("back")?"back":"forward")+" "+unitAmount(m.captured(2))+" m";
    }
    else if(const auto m=dropBy.match(c);m.hasMatch())
        motion="move "+m.captured(2)+" "+(m.captured(1)==u"drop"?"down":"back")+" "+unitAmount(m.captured(3))+" m";
    else if(const auto m=takeSide.match(c);m.hasMatch())
        motion="move "+m.captured(1)+" "+m.captured(2)+" "+m.captured(3)+" m";
    else if(const auto m=offsetCurrent.match(c);m.hasMatch())
        motion="move "+m.captured(1)+" "+unitAmount(m.captured(2))+" m "+
            (m.captured(3).isEmpty()?m.captured(4):m.captured(3));
    const auto p=motion==c?point.match(c):QRegularExpressionMatch(), t=move.match(motion);
    const bool continuation=!out.steps.isEmpty() && (out.steps.last().kind==u"point_place_v1" || out.steps.last().kind==u"target_translate_v1") &&
        out.steps.last().fields.value("frame").toString()=="car" && (relative.match(c).hasMatch() || directionFirst.match(c).hasMatch());
    if(p.hasMatch() || t.hasMatch() || continuation) {
        auto body=continuation?c:(p.hasMatch()?p.captured(1):t.captured(2)).simplified();
        if (t.hasMatch()) {
            static const auto retainSize = Rx(R"( (?:without resizing it|without stretching it|with the same dimensions)$)");
            static const auto oneMore = Rx(R"((\d+(?:\.\d+)?) more (m|meters?|metres?)\b)");
            if (body.contains(QLatin1String("without")) || body.contains(QLatin1String("same dimensions")))
                body.remove(retainSize);
            if (body.contains(QLatin1String(" more ")))
                body.replace(oneMore, QStringLiteral("\\1 \\2"));
            static const auto singleDirection=Rx(R"(^(ahead|forward(?:s)?|back(?:ward(?:s)?)?|left|right|up(?:wards?)?|down(?:wards?)?)$)");
            if(singleDirection.match(body).hasMatch()) body+=" 1 m";
        }
        const auto labelled=xyz.match(body);
        const auto w=labelled.hasMatch() ? labelled : worldTriplet.match(body);
        const auto d=relative.match(body), d2=directionFirst.match(body);
        QJsonObject args;
        if(w.hasMatch()) {
            args=QJsonObject{{"frame","world"},{"x_m",w.captured(1).toDouble()},{"y_m",w.captured(2).toDouble()},{"z_m",w.captured(3).toDouble()}};
            const double limit=p.hasMatch()?1000000.:2000.;
            for(const auto *axis:{"x_m","y_m","z_m"})
                if(std::abs(args.value(axis).toDouble())>limit) return false;
        } else if(d.hasMatch() || d2.hasMatch()){
            const auto dir=d.hasMatch()?d.captured(2):d2.captured(1);
            const auto n=(d.hasMatch()?d.captured(1):d2.captured(2)).toDouble();
            if(n>2000) return false;
            const bool down=dir.startsWith("down")||dir==u"below"||dir==u"lower";
            const auto axis=dir.startsWith("left")||dir.startsWith("right")?"left_m":
                dir.startsWith("up")||dir==u"above"||dir==u"higher"||down?"up_m":"ahead_m";
            const bool negative=dir.startsWith("right")||dir.startsWith("back")||dir==u"behind"||down;
            args=QJsonObject{{"frame","car"},{axis,negative?-n:n}};
        } else return false;
        if(continuation) {
            for(const auto *axis:{"ahead_m","left_m","up_m"}) if(args.contains(axis)) {
                if(out.steps.last().fields.contains(axis)) return false;
                out.steps.last().fields.insert(axis,args.value(axis));
            }
            return true;
        }
        if(t.hasMatch()) {
            const auto named=t.captured(1);
            if(named.contains("point")) args.insert("target_kind","point");
            else if(named.contains("box")) args.insert("target_kind","box");
        }
        out.steps.append({p.hasMatch()?QStringLiteral("point_place_v1"):QStringLiteral("target_translate_v1"),args,{}});
        return true;
    }
    const auto sz=absolute.match(c), ds=delta.match(c), one=dimension.match(c);
    QJsonObject args;
    if(sz.hasMatch()){
        args=QJsonObject{{"mode","set"},{"length_m",sz.captured(1).toDouble()},{"width_m",sz.captured(2).toDouble()}};
        if(!sz.captured(3).isEmpty()) args.insert("height_m",sz.captured(3).toDouble());
    } else if(one.hasMatch()) {
        const auto verb=one.captured(1), prep=one.captured(3), dim=one.captured(2)+"_m";
        if((verb=="set") != (prep=="to")) return false;
        const double n=one.captured(4).toDouble();
        args=QJsonObject{{"mode",verb=="set"?"set":"add"},{dim,(verb=="reduce"||verb=="decrease")?-n:n}};
    } else if(ds.hasMatch()){
        const auto dim=ds.captured(2);
        const auto axis=dim=="wider"||dim=="narrower"?"width_m":dim=="longer"||dim=="shorter"?"length_m":"height_m";
        const bool negative=dim=="narrower"||dim=="shorter"||dim=="lower";
        args=QJsonObject{{"mode","add"},{axis,ds.captured(1).toDouble()*(negative?-1.:1.)}};
    } else return false;
    for(const auto *axis:{"length_m","width_m","height_m"}) if(args.contains(axis)) {
        const double n=args.value(axis).toDouble();
        if(std::abs(n)>2000. || (args.value("mode").toString()=="set" && n<0.01)) return false;
    }
    out.steps.append({QStringLiteral("target_resize_v1"),args,{}});return true;
}

// One independent interval with a named input-change subject; never
// interpret a readback, camera time, or search evaluation range as pass edits.
std::optional<std::pair<double,double>> ConversationalWindow(const QString &c) {
    if(c.size()>192)return {};
    static const QString object=QStringLiteral(
        R"((?:(?:the|my|our) )?(?:(?:input pass |input |pass )?(?:time ?frame|time window|window|time range)|(?:input )?(?:passes|modifications|changes)|modification time|input(?:s| (?:modification )?time)|(?:the )?time frame of (?:my |the )?input changes))");
    static const QString quantity=QStringLiteral(R"((?:the )?(-?\d+(?:\.\d{1,6})?)\s*(milliseconds?|msecs?|ms|seconds?|secs?|s|minutes?|mins?)?(?: mark)?)");
    static const QString join=QStringLiteral(R"((to|through|up until|until|till|and))");
    static const QString interval=QStringLiteral(R"((?:(between|from) )?)")+quantity+" "+join+" "+quantity;
    static const auto bySubject=Rx(QStringLiteral(
        R"(^(?:(?:set|shift|change|adjust|make|put|use|have|limit|want|i want|do) )?)")+object+
        QStringLiteral(R"((?:(?: should| must| needs to)? (?:be|go|run|cover|touch(?:ing)? (?:the )?run|change inputs|modified)| (?:back )?to(?: be(?:ing)?| cover)?| from)? (?:only )?)")+interval+QStringLiteral("$"));
    static const auto byVerb=Rx(QStringLiteral(
        R"(^(?:it should |i want to )?(?:only )?(?:touch|change|modify|alter) (?:my |the )?inputs?(?: to be (?:modified|changed))? )")+interval+QStringLiteral("$"));
    static const auto changeInterval=Rx(QStringLiteral(R"(^(?:do|allow|apply) (?:the |my )?input (?:changes|modifications) only )")+interval+QStringLiteral("$"));
    static const auto byRange=Rx(QStringLiteral(R"(^(?:use |set )?)")+interval+
        QStringLiteral(R"( (?:(?:as|for|on)(?: the| my)? (?:input changes|input modifications|pass window|passes)|(?:only )?(?:modify|change) (?:my |the )?inputs)$)"));
    QRegularExpressionMatch m;
    for(const auto &pattern:{bySubject,byVerb,byRange,changeInterval}){m=pattern.match(c);if(m.hasMatch())break;}
    if(!m.hasMatch())return {};
    const auto separator=m.captured(4),intro=m.captured(1);
    if((intro=="between")!=(separator=="and"))return {};
    const auto scale=[](const QString &unit){return unit=="ms"||unit.startsWith("millis")||unit.startsWith("msec")?.001:unit.startsWith("min")?60.:1.;};
    const auto lo=m.captured(2).toDouble()*scale(m.captured(3).isEmpty()?m.captured(6):m.captured(3));
    const auto hi=m.captured(5).toDouble()*scale(m.captured(6).isEmpty()?m.captured(3):m.captured(6));
    return std::pair{lo,hi};
}
QString GroundCoordinateWording(const QString &source) {
    QString c=source;
    if (c.size()>160 || (!c.contains(" x ") && !c.contains(" y ") && !c.contains(" z ") &&
                        !c.startsWith("x ") && !c.startsWith("y ") && !c.startsWith("z ") &&
                        !c.endsWith(" x") && !c.endsWith(" y") && !c.endsWith(" z"))) return {};
    if (c.contains(QLatin1String(" a hundred "))) {
        // PrepareSpoken may already have converted the trailing value to
        // digits while leaving the article scale in words.
        static const auto articleScale=Rx(R"(\ba hundred and ([1-9][0-9]?)\b(?!\.))");
        if (const auto m=articleScale.match(c);m.hasMatch())
            c.replace(m.capturedStart(),m.capturedLength(),QString::number(100+m.captured(1).toInt()));
        else {
            c.replace(QLatin1String(" a hundred "),QStringLiteral(" one hundred "));
            c=language::NormalizeSpoken(c);
        }
    }
    static const QString op=QStringLiteral(R"((at least|at most|greater than or equal to|less than or equal to|greater than|less than|above|below|over|under))");
    static const QString n=QStringLiteral(R"((-?\d+(?:\.\d+)?))");
    static const auto direct=Rx(QStringLiteral(R"(^(?:(?:the |my )?car (?:must|should|needs to) have |only accept (?:the |my )?car |i (?:want|need) |(?:add|require|set) (?:a |the )?(?:condition that )?|(?:(?:the|my) )?(?:condition|rule) should be |(?:the |my )?(?=[xyz] cutoff is ))([xyz])(?: coordinate| values of| cutoff is)? )")+op+
                                 " "+n+QStringLiteral(R"((?: for (?:the |my )?car)?$)"));
    static const auto height=Rx(QStringLiteral(R"(^(?:set|change) (?:the |my )?(?:car )?(?:height|coordinate) (?:condition|rule) to )")+
                                op+QStringLiteral(R"( ([xyz]) )")+n+QStringLiteral("$"));
    static const auto onAxis=Rx(QStringLiteral(R"(^(?:set|change) (?:the |my )?(?:condition|rule) to (?:be )?that (?:the |my )?car is )")+
                                op+" "+n+QStringLiteral(R"( on ([xyz])$)"));
    const auto asCondition=[](const QString &axis,const QString &cmp,const QString &value) {
        bool ok=false;
        const auto sign=Operator(cmp,&ok);
        return ok?QStringLiteral("car.position.")+axis+u' '+sign+u' '+value:QString{};
    };
    if (const auto m=direct.match(c);m.hasMatch()) return asCondition(m.captured(1),m.captured(2),m.captured(3));
    if (const auto m=height.match(c);m.hasMatch()) return asCondition(m.captured(2),m.captured(1),m.captured(3));
    if (const auto m=onAxis.match(c);m.hasMatch()) return asCondition(m.captured(3),m.captured(1),m.captured(2));
    static const auto compareEcho=Rx(QStringLiteral(R"(^(?:i (?:want|need) |(?:the |my )?condition should be |(?:the |my )?car (?:must|should) have )?(?:the |my )?([xyz])(?: coordinate)? (?:must be |should be )?)")+
        op+" "+n+QStringLiteral(R"(\s*,\s*(strictly (?:over|above|under|below)|including (-?\d+(?:\.\d+)?)|not equal)$)"));
    if (const auto m=compareEcho.match(c);m.hasMatch()) {
        bool ok=false;
        const auto sign=Operator(m.captured(2),&ok);
        const auto echo=m.captured(4);
        const bool compatible=(sign==">" && (echo=="strictly over" || echo=="strictly above" || echo=="not equal")) ||
                              (sign=="<" && (echo=="strictly under" || echo=="strictly below" || echo=="not equal")) ||
             ((sign==">=" || sign=="<=") && echo.startsWith("including ") && m.captured(3).toDouble()==m.captured(5).toDouble());
        if (ok && compatible) return asCondition(m.captured(1),m.captured(2),m.captured(3));
    }
    static const auto counted=Rx(R"(^for the condition\s*,\s*let (-?\d+(?:\.\d+)?) count as well\s*,\s*so ([xyz]) (-?\d+(?:\.\d+)?) or (higher|lower)$)");
    if (const auto m=counted.match(c);m.hasMatch() && m.captured(1).toDouble()==m.captured(3).toDouble())
        return asCondition(m.captured(2),m.captured(4)=="higher"?"at least":"at most",m.captured(3));
    return {};
}
std::optional<LocalIntent> ConversationalTarget(const QString &c) {
    if(c.size()>128)return {};
    // Objectives are explicit; "speed" with no target/objective wording
    // remains a playback fragment or a query, not a setting change.
    if (c.contains("finish")) {
        static const auto finish=Rx(R"(^(?:optimi[sz]e for finish time(?: instead)?|i want (?:the )?quickest finish\s*,? not top speed|(?:can we )?score by finish time(?: now)?|switch (?:that|the|my) objective back to finish time|make finish time (?:the|my) objective\s*,? not velocity|i need it to search for finish time\s*,? which i had before|(?:the |my )?target (?:should|must) be the finish time(?: again)?)$)");
        if (finish.match(c).hasMatch()) return LocalIntent{LocalAction::SetTarget,QStringLiteral("finish time")};
    }
    if (c.startsWith("for the target")) {
        static const auto speed=Rx(R"(^for the target\s*,? i want it to be speed(?: again)?$)");
        if (speed.match(c).hasMatch()) return LocalIntent{LocalAction::SetTarget,QStringLiteral("velocity")};
    }
    static const QString label=QStringLiteral(R"((finish time|velocity|speed))");
    static const auto frame=Rx(QStringLiteral(R"(^(?:(?:set|put|change|switch) (?:the |my )?(?:search )?target (?:back )?(?:to |on )|(?:the |my )?(?:search )?target (?:should be |must be |is )?|(?:use |i want |switch to )?))")+
        label+QStringLiteral(R"((?: (?:as|for) (?:the |my )?(?:search )?target)?(?: again| instead)?$)"));
    const auto m=frame.match(c);
    // Bare "speed" is a viewer command fragment, not consent to edit a setup.
    if(!m.hasMatch() || (!c.contains("target") && !c.startsWith("switch to ")))return {};
    return LocalIntent{LocalAction::SetTarget,m.captured(1)=="speed"?QStringLiteral("velocity"):m.captured(1)};
}
// Stage 3: one clause.
bool Clause(const QString &clause, Parsed &out) {
    QString c = clause.simplified();
    static const auto courtesy = Rx(R"(^(?:please|thanks|thank you|cheers|ok|okay|right|alright|so|well|now|yeah|yes)$|^(?:(?:ok|okay|alright|right|so|hey|yo|hi)\s+)?(?:yo|hey|chat|stream|streamer|viewers|everyone|everybody|folks)$|^for (?:the )?(?:stream|chat|viewers)$|^(?:late night|real quick|quick one|one sec)$|^of (?:the car|it)$|^set (?:it|this|things) up$)");
    if (c.isEmpty() || courtesy.match(c).hasMatch()) return true;
    if (!out.steps.isEmpty() && out.steps.last().kind == u"target_translate_v1" &&
        (c == u"same size" || c == u"same dimensions" || c == u"do not stretch it"))
        return true;  // A constraint the preceding translation already satisfies.
    static const auto lead = Rx(R"(^(?:and\s+|also\s+|then\s+|oh\s+|plus\s+|please\s+|can you\s+|could you\s+|set (?:this|it|things) up(?: so(?: that)?)?\s+(?=(?:only|when|whenever|while|if|that|the|a|with|then|and)\b)|i want(?: you)? to\s+|i need(?: you)? to\s+|i would like(?: you)? to\s+|let us\s+|go ahead and\s+|(?:the\s+)?command\s+(?=[a-z]))+)");
    c.remove(lead);
    static const auto colon = Rx(R"(:\s+)");
    c.replace(colon, QStringLiteral(" "));
    // "dimensions 8 4 2": the numbers of a size said without "by".
    static const auto sizeNoBy = Rx(R"(^((?:(?:set|make)\s+)?(?:the\s+)?(?:box\s+)?(?:size|dimensions?))\s+(\d+(?:\.\d+)?)\s+(\d+(?:\.\d+)?)(?:\s+(\d+(?:\.\d+)?))?$)");
    if (const auto m = sizeNoBy.match(c); m.hasMatch())
        c = QStringLiteral("%1 %2 by %3").arg(m.captured(1), m.captured(2), m.captured(3)) +
            (m.captured(4).isEmpty() ? QString() : QStringLiteral(" by ") + m.captured(4));
    // "first" said as a word of order ("first set the box ...", "size first: 2 by 6") is no value.
    static const auto firstWord = Rx(R"(^(?:1st|first|firstly)\s*[:,]?\s+(?=(?:set|make|put|place|add|use|create|give|change|switch|turn|the box|a box|box|size|dimensions?|window|timeframe|time frame)\b)|\s*\b(?:1st|first)\s*:\s*)");
    c.replace(firstWord, QStringLiteral(" "));
    c = c.simplified();
    static const auto tail = Rx(R"(\s+(?:please|for me|thanks|as well|too|also|afterward|afterwards|after that|quick|quickly|now|right now|then|i guess|i suppose|i think|again|let us move|let us go|go|first|1st|at first|to start|to begin)$)");
    c.remove(tail);
    static const auto ownCarBox=Rx(R"(^(?:(?:put|place|add) (?:a )?|(?:make|create) (?:a |the )?)(?:target )?box(?: target)? (.+) (?:my|our) car$)");
    if(const auto m=ownCarBox.match(c);m.hasMatch())c="put a box "+m.captured(1)+" the car";
    static const auto onAxis=Rx(R"(^with (?:the |my )?car (higher than|lower than|above|below) (-?\d+(?:\.\d+)?) on ([xyz])$)");
    if(const auto m=onAxis.match(c);m.hasMatch()){
        const auto op=m.captured(1)=="higher than"?QStringLiteral("above"):m.captured(1)=="lower than"?QStringLiteral("below"):m.captured(1);
        c="the car must be "+op+" "+m.captured(3)+" "+m.captured(2);
    }
    // A couple of clauses can be joined without an explicit sequencing word:
    // "use Finish time as my target with input changes between ...".
    if(const auto i=c.indexOf(" with ");i>0) {
        const auto left=ConversationalTarget(c.left(i));
        const auto right=ConversationalWindow(c.mid(i+6));
        if(left&&right) {
            if(right->first<0 || right->second<=right->first)return false;
            out.steps.append({"command",{},*left});
            out.steps.append({"window",{{"from_s",right->first},{"to_s",right->second}},{}});
            return true;
        }
    }
    if(const auto window=ConversationalWindow(c)) {
        if(window->first<0 || !(window->second>window->first))return false;
        out.steps.append({"window",{{"from_s",window->first},{"to_s",window->second}},{}});
        return true;
    }
    if(const auto target=ConversationalTarget(c)) {
        out.steps.append({"command",{},*target});return true;
    }
    if (const auto expr=GroundCoordinateWording(c);!expr.isEmpty()) {
        out.steps.append({"condition",{{"expr",expr}},{}});
        return true;
    }
    static const auto declaredBoxPlacement = Rx(
        R"(^(?:put|place|position) (?:it|the (?:target )?box(?: centre| center)?|its (?:centre|center)) (?:(?:about|roughly|approximately) |(?:ahead|behind|left|right|up|down|above|below) (?:by )?)?\d)");
    static const auto explicitNudge = Rx(R"(\b(?:farther|further|again|current spot|where it is|where the box is|than it is)\b)");
    // The box named by another clause in this program has a car-relative
    // placement, not a displacement from its previous position. In an
    // isolated command the same pronoun still edits the selected object.
    const bool placeDeclaredBox = out.declaresBox && declaredBoxPlacement.match(c).hasMatch() &&
                                   !explicitNudge.match(c).hasMatch();
    if (!placeDeclaredBox && CoreGeometry(c, out)) return true;
    // A reference to an existing target is never permission to allocate a
    // new box. Unsupported absolute or incomplete requests stay uncommitted.
    static const auto existingGeometry=Rx(R"(^(?:(?:put|place|position) (?:(?:my |the (?:selected |current )?)(?:box|point|target)|it) (?:.*\b(?:up|down|left|right|back|forward|behind|ahead|above|below|front|where)\b)|(?:it|(?:my |the )?(?:target|box|point)) (?:must|should|needs to) be .*where (?:it|(?:my |the )?(?:target|box|point)) is\b))");
    // Keep the established car-relative "put the box N metres ahead"
    // placement, including when a spoken self-correction changes N.
    static const auto plainAhead=Rx(R"(^(?:put|place|position) the box \d+(?:\.\d+)?\s*(?:m|meters?|metres?) ahead$)");
    if (!placeDeclaredBox && existingGeometry.match(c).hasMatch() && !plainAhead.match(c).hasMatch()) {
        out.unknown = c;
        return false;
    }

    // An unsupported point placement isn't a box placement missing its
    // target. Refuse the entire clause, without stripping the object.
    static const auto namedPointGeometry=Rx(R"(^(?:put|place|position|move|set) (?:a |the |my )?(?:target point|point target|point) .*(?:m\b|metres?\b|meters?\b|ahead|left|right|behind|world|front|\bx\s*-?\d))");
    if(namedPointGeometry.match(c).hasMatch()) {out.unknown=c;return false;}

    bool matched = false;
    // Placement relative to the car.
    static const auto place = Rx(
        R"((?:(?:that\s+is|that's|which\s+is|placed|place\s+it|put\s+it|set\s+it|centred|centered|positioned)\s+)?(?:about\s+|roughly\s+|around\s+)?)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:meters?|metres?|m)?(?![a-z])\s+(in front of|ahead of|forward of|before|behind|back from|to the left of|left of|on the left of|to the right of|right of|on the right of|above|over|on top of|below|under|beneath|underneath)\s+(?:the\s+)?(?:car|vehicle|it|me|us)\b)");
    // Without "the car" ("4 m ahead", "ahead 8", "centred 4 overhead"): only about a box.
    const bool aboutBox = c.contains(QRegularExpression(QStringLiteral(R"(\b(?:box|centre|center|centred|centered|it|its)\b)"))) ||
                          std::any_of(out.steps.begin(), out.steps.end(), [](const LocalProgramStep &s) {
                              return s.kind == u"target" || s.kind == u"box_place" || s.kind == u"box_size"; });
    static const auto placeLoose = Rx(
        R"((?:(?:centred|centered|positioned|placed|place|put|set)\s+(?:it\s+|its\s+cent(?:re|er)\s+)?)?(?:(?:about|around|roughly|approximately)\s+)?(?:(-?\d+(?:\.\d+)?)\s*(?:meters?|metres?|m)?(?![a-z])\s*(?:to\s+the\s+)?(ahead|forward|forwards|in front|behind|back|backwards|above|overhead|over|up|upwards|vertically|below|under|beneath|down|downwards|left|right)|(ahead|forward|in front|behind|back|above|overhead|up|below|under|down|left|right)\s+(?:by\s+)?(\d+(?:\.\d+)?)\s*(?:meters?|metres?|m)?(?![a-z]))(?:\s+(?:of|from)\s+(?:the\s+)?(?:car|vehicle|it|me|us))?\b(?!\s*(?:km|kph|kmh|mph|kilomet|per|an hour|seconds?|secs?|s\b|ms|ticks?)))");
    for (int again = 0; again < 3 && aboutBox && !place.match(c).hasMatch(); ++again) {
        // "y above 42", "with speed under 200": a comparison of a car quantity, not a place.
        static const auto quantityBefore = Rx(R"(\b(?:x|y|z|height|altitude|elevation|speed)(?:\s+(?:is|be|must be|should be|stays?|remains?|not|isn't|of the car))*\s*$)");
        const auto mm = placeLoose.match(c);
        if (mm.hasMatch() && quantityBefore.match(c.left(mm.capturedStart())).hasMatch()) break;
        // "under 150" with no unit and no box in its clause ("speed above 100 and under 150"): a comparison, not a place.
        static const auto vertical = Rx(R"(^(?:above|over|below|under|beneath)$)");
        static const auto unit = Rx(R"(\d\s*(?:meters?|metres?|m)(?![a-z/]))");
        static const auto boxHere = Rx(R"(\b(?:box|cent(?:re|er)|centred|centered|it|its|place|put|set)\b)");
        if (mm.hasMatch() && vertical.match((mm.captured(2).isEmpty() ? mm.captured(3) : mm.captured(2)).toLower()).hasMatch() &&
            !unit.match(mm.captured(0)).hasMatch() && !boxHere.match(c).hasMatch()) break;
        if (const auto m = mm; m.hasMatch() && !c.contains(QRegularExpression(QStringLiteral(R"(\b(?:seconds?|secs?|ticks?|ms|minutes?)\b)")))) {
            const double d = (m.captured(1).isEmpty() ? m.captured(4) : m.captured(1)).toDouble();
            const auto where = (m.captured(2).isEmpty() ? m.captured(3) : m.captured(2)).toLower();
            double ahead = 0, up = 0, left = 0;
            if (where == u"left") left = d;
            else if (where == u"right") left = -d;
            else if (where.contains(u"ahead") || where.contains(u"forward") || where.contains(u"front")) ahead = d;
            else if (where.contains(u"behind") || where.contains(u"back")) ahead = -d;
            else if (where.contains(u"above") || where.contains(u"over") || where.startsWith(u"up") || where == u"vertically") up = d;
            else up = -d;
            out.steps.append({QStringLiteral("box_place"), QJsonObject{{"ahead_m", ahead}, {"left_m", left}, {"up_m", up}}, {}});
            c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
            matched = true;
        } else break;
    }
    if (const auto m = place.match(c); m.hasMatch()) {
        const double d = m.captured(1).toDouble();
        const auto where = m.captured(2).toLower();
        double ahead = 0, left = 0, up = 0;
        if (where.contains(u"front") || where.contains(u"ahead") || where.contains(u"forward") || where == u"before") ahead = d;
        else if (where.contains(u"behind") || where.contains(u"back")) ahead = -d;
        else if (where.contains(u"left")) left = d;
        else if (where.contains(u"right")) left = -d;
        else if (where.contains(u"above") || where.contains(u"over") || where.contains(u"top")) up = d;
        else up = -d;
        out.steps.append({QStringLiteral("box_place"), QJsonObject{{"ahead_m", ahead}, {"left_m", left}, {"up_m", up}}, {}});
        c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
        matched = true;
    }
    // Size "A by B [by C]".
    static const auto size = Rx(
        R"((?:(?:with\s+)?(?:a\s+)?(?:size|dimensions?)\s+(?:of\s+)?|(?:make\s+it\s+|it\s+is\s+|that\s+is\s+|and\s+)?)?)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:meters?|metres?|m)?(?![a-z])\s*(?:long\s*)?(?:by|x|times)\s*)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:meters?|metres?|m)?(?![a-z])\s*(?:wide\s*)?(?:(?:by|x|times)\s*)" "(\\d+(?:\\.\\d+)?)" R"(\s*(?:meters?|metres?|m)?(?![a-z])\s*(?:high|tall)?)?(?:\s+(?:in\s+)?size|\s+big|\s+wide)?)");
    if (const auto m = size.match(c); m.hasMatch()) {
        QJsonObject f{{"length_m", m.captured(1).toDouble()}, {"width_m", m.captured(2).toDouble()}};
        f.insert(QStringLiteral("height_m"), m.captured(3).isEmpty() ? QJsonValue() : QJsonValue(m.captured(3).toDouble()));
        out.steps.append({QStringLiteral("box_size"), f, {}});
        c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
        matched = true;
    }
    // Size with each value named: "3 wide by 7 long", "7 long and 3 wide by 2 high".
    static const auto sizeNamed = Rx(
        R"((?:(?:with\s+)?(?:a\s+)?(?:size|dimensions?)\s+(?:of\s+)?|make\s+it\s+)?)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:meters?|metres?|m)?\s*(wide|long|high|tall)\s*(?:by|x|and|,)?\s*)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:meters?|metres?|m)?\s*(wide|long|high|tall)(?:\s*(?:by|x|and|,)?\s*)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:meters?|metres?|m)?\s*(wide|long|high|tall))?\b)");
    if (!std::any_of(out.steps.begin(), out.steps.end(), [](const LocalProgramStep &s) { return s.kind == u"box_size"; }))
        if (const auto m = sizeNamed.match(c); m.hasMatch()) {
            QHash<QString, double> v;
            bool clash = false;
            for (int k : {2, 4, 6}) {
                if (m.captured(k).isEmpty()) continue;
                QString name = m.captured(k).toLower();
                if (name == u"tall") name = QStringLiteral("high");
                clash = clash || v.contains(name);
                v.insert(name, m.captured(k - 1).toDouble());
            }
            if (!clash && v.contains(QStringLiteral("long")) && v.contains(QStringLiteral("wide"))) {
                QJsonObject f{{"length_m", v.value(QStringLiteral("long"))}, {"width_m", v.value(QStringLiteral("wide"))}};
                f.insert(QStringLiteral("height_m"), v.contains(QStringLiteral("high")) ? QJsonValue(v.value(QStringLiteral("high"))) : QJsonValue());
                out.steps.append({QStringLiteral("box_size"), f, {}});
                c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
                matched = true;
            }
        }
    // One dimension per clause ("ten long, five wide, three high"): it completes the program's size.
    static const auto dims = Rx(R"(^(?:(?:and|with|make\s+it|it\s+is|its?|size\s+it|sized?)\s+)?(?:(\d+(?:\.\d+)?)\s*(?:meters?|metres?|m)?\s*(long|wide|high|tall)(?:\s*(?:,|and|by)?\s*)){1,3}$)");
    if (dims.match(c).hasMatch() && aboutBox) {
        static const auto dim = Rx(R"((\d+(?:\.\d+)?)\s*(?:meters?|metres?|m)?\s*(long|wide|high|tall))");
        auto it = std::find_if(out.steps.begin(), out.steps.end(), [](const LocalProgramStep &st) { return st.kind == u"box_size"; });
        if (it == out.steps.end()) {
            out.steps.append({QStringLiteral("box_size"), QJsonObject{{"height_m", QJsonValue()}}, {}});
            it = out.steps.end() - 1;
        }
        auto global = dim.globalMatch(c);
        while (global.hasNext()) {
            const auto m = global.next();
            const auto name = m.captured(2).toLower();
            const QString field = name == u"long" ? QStringLiteral("length_m") : name == u"wide" ? QStringLiteral("width_m") : QStringLiteral("height_m");
            if (it->fields.value(field).isDouble()) { out.unknown = clause; return false; }  // said twice
            it->fields.insert(field, m.captured(1).toDouble());
        }
        return true;
    }
    // Target window.
    static const auto window = Rx(
        R"((?:\b(?:set|make|put|change)\s+)?(?:the\s+|a\s+)?\b(?:time\s*frame|timeframe|time window|evaluation window|target window|window|time range|range|times?(?=\s+(?:from\s+|between\s+)?-?\d+(?:\.\d+)?\s*(?:seconds?|secs?|s)?\s*(?:to|until|till|through|-)\s*\d))\s*(?:to|of|from|at|between|is|as)?\s*(?:from\s+|between\s+)?)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:to|until|till|through|and|-)\s*)" "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z]))");
    static const auto window2 = Rx(
        R"((?:\b(?:set|make)\s+)?(?:\bthe\s+)?\b(?:inputs?|input changes?|changes?|modifications?)\s+(?:can\s+|may\s+|should\s+|only\s+)*(?:change\s+|be changed\s+|happen\s+|vary\s+)?(?:only\s+)?(?:from\s+|between\s+)?)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:to|until|till|through|and|-)\s*)" "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z]))");
    // "show inputs from 5 to 6 seconds" shows inputs: a clause that views something sets no window.
    static const auto viewing = Rx(R"(^(?:(?:and\s+)?then\s+)?(?:show|list|display|see|view|give me|let me see|print)\b)");
    if (!window.match(c).hasMatch() && !viewing.match(c).hasMatch()) {
        if (const auto m = window2.match(c); m.hasMatch()) {
            const double a = m.captured(1).toDouble(), b = m.captured(2).toDouble();
            if (!(b > a)) { out.unknown = clause; return false; }
            if (const auto problem = WindowOffsetProblem(c.mid(m.capturedEnd())); !problem.isEmpty()) { out.unknown = clause; out.problem = problem; return false; }
            out.steps.append({QStringLiteral("window"), QJsonObject{{"from_s", a}, {"to_s", b}}, {}});
            c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
            matched = true;
        }
    }
    // In a program that sets up a search, a time range is the input window: "from 3 to 4.6 seconds",
    // "between 13.4 and 16.9", "in the 2.3 to 7 window".
    const bool setupBefore = std::any_of(out.steps.begin(), out.steps.end(), [](const LocalProgramStep &s) { return s.kind != u"command"; });
    static const auto windowBare = Rx(
        R"(^(?:(?:with|and|only)\s+)?(?:the\s+)?(?:inputs?\s+(?:changing|changes?|can\s+change|may\s+change|to\s+change|change)\s+)?(?:(?:from|between|over|during|at|in|within|for)\s+(?:from\s+)?)?)" "(-?\\d+(?:\\.\\d+)?)"
        R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:to|until|till|through|and|-)\s*)" "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z])$)");
    static const auto windowAfter = Rx(
        R"(^(?:in\s+|with\s+|use\s+)?(?:the\s+|a\s+)?)" "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:to|until|till|through|-)\s*)"
        "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:input\s+|time\s+|modification\s+)?window$)");
    // A bare range right after a command belongs to it ("show inputs, 5 to 6 seconds").
    const bool afterCommand = !out.steps.isEmpty() && out.steps.last().kind == u"command";
    if (!window.match(c).hasMatch() && (setupBefore || matched) && !afterCommand)
        for (const auto *rx : {&windowBare, &windowAfter})
            if (const auto m = rx->match(c); m.hasMatch()) {
                const double a = m.captured(1).toDouble(), b = m.captured(2).toDouble();
                if (!(b > a)) { out.unknown = clause; return false; }
                out.steps.append({QStringLiteral("window"), QJsonObject{{"from_s", a}, {"to_s", b}}, {}});
                c.clear();
                matched = true;
                break;
            }
    if (const auto m = window.match(c); m.hasMatch()) {
        const double a = m.captured(1).toDouble(), b = m.captured(2).toDouble();
        if (!(b > a)) { out.unknown = clause; return false; }
        if (const auto problem = WindowOffsetProblem(c.mid(m.capturedEnd())); !problem.isEmpty()) { out.unknown = clause; out.problem = problem; return false; }
        out.steps.append({QStringLiteral("window"), QJsonObject{{"from_s", a}, {"to_s", b}}, {}});
        c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
        matched = true;
    }
    // Inside a clause of a setup: "during the 7.1 to 10.2 window", "with the 12.9 through 17.1 input window",
    // "use 12.3 to 15 seconds for the timeframe", "use 5.3 to 9.9 for when inputs can change".
    static const auto windowMid = Rx(
        R"(\b(?:(?:in|with|use|during|for|over|within)\s+)?(?:the\s+|a\s+)?)" "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:to|until|till|through|-)\s*)"
        "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:second\s+)?(?:input\s+|time\s+|modification\s+)?window\b)");
    static const auto windowUse = Rx(
        R"(\buse\s+)" "(\\d+(?:\\.\\d+)?)" R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s*(?:to|until|till|through|-)\s*)" "(\\d+(?:\\.\\d+)?)"
        R"(\s*(?:seconds?|secs?|s)?(?![a-z])\s+(?:for|as)\s+(?:the\s+)?(?:time\s*frame|timeframe|window|input window|time window|when\s+(?:the\s+)?inputs?\s+(?:can|may)\s+change)\b)");
    if (!window.match(c).hasMatch() && (setupBefore || matched || aboutBox))
        for (const auto *rx : {&windowMid, &windowUse})
            if (const auto m = rx->match(c); m.hasMatch()) {
                const double a = m.captured(1).toDouble(), b = m.captured(2).toDouble();
                if (!(b > a)) { out.unknown = clause; return false; }
                if (const auto problem = WindowOffsetProblem(c.mid(m.capturedEnd())); !problem.isEmpty()) { out.unknown = clause; out.problem = problem; return false; }
                out.steps.append({QStringLiteral("window"), QJsonObject{{"from_s", a}, {"to_s", b}}, {}});
                c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
                matched = true;
                break;
            }
    // Box target (after the size and placement are taken out: "put a 4 by 3 box").
    static const auto box = Rx(R"(^(?:set|make|use|add|put|place|create|draw|give me|i want|we need|need|switch to|change to|go with|target|configure|set up|setup)?\s*(?:(?:the|this|my|our)\s+)?(?:target\s+(?:shape\s+|kind\s+|type\s+)?(?:to\s+|as\s+|is\s+)?|it\s+)?(?:a|an|the|one)?\s*(?:new\s+)?(?:box|cube|cuboid)(?:\s+(?:target|trigger|goal))?(?:\s+(?:as\s+)?(?:the\s+)?target)?\b)");
    if (const auto m = box.match(c); m.hasMatch()) {
        out.steps.append({QStringLiteral("target"), QJsonObject{{"kind", "box"}}, {}});
        c = (c.left(m.capturedStart()) + u' ' + c.mid(m.capturedEnd())).simplified();
        matched = true;
    }
    // Framing words left around the extracted values ("put the box centre",
    // "set the box size", "make the target", "set the input change window").
    if (matched) {
        static const QSet<QString> framing{"put", "place", "set", "make", "the", "a", "an", "box", "centre", "center", "its",
            "it", "size", "sized", "dimensions", "dimension", "to", "of", "at", "target", "input", "inputs", "change",
            "changes", "window", "timeframe", "time", "frame", "can", "only", "from", "require", "required", "with", "be",
            "is", "should", "must", "centred", "centered", "positioned", "position", "located", "location", "metres",
            "meters", "m", "please", "this", "that", "up", "new", "trigger", "goal", "as", "my", "our", "range",
            "evaluation", "modification", "modifications", "where", "go", "goes", "here", "there", "now", "use", "let", "allow",
            "allowed", "permit"};
        bool onlyFraming = true;
        for (const auto &w : c.split(u' ', Qt::SkipEmptyParts)) onlyFraming = onlyFraming && framing.contains(w);
        if (onlyFraming) c.clear();
    }
    // Conditions: "the car must be travelling upwards", "having condition for x to be ...".
    // Only where the clause says so (condition words, the car as subject) or
    // other setup steps came first: "slow down" is a playback command.
    if (c.isEmpty()) return matched;
    // Strip only a complete restriction lead (nothing after the comparison
    // may be dropped), then preserve its exact inclusive/strict operator.
    static const auto acceptance=Rx(R"(^(?:only (?:accept|take|count)(?: it| (?:an |the )?attempts?)? (?:if|when|where)|count it only (?:if|when)) )");
    const auto acceptedIf=acceptance.match(c);
    if (acceptedIf.hasMatch()) c=c.mid(acceptedIf.capturedLength());
    static const auto minimumY=Rx(R"(^(?:make|set) (?:my |the )?(minimum|maximum) (?:allowed )?([xyz]) (?:to |be )?(-?\d+(?:\.\d+)?)$)");
    static const auto dimensionRule=Rx(R"(^(?:set|change) (?:my |the )?([xyz]) (?:condition|rule) (?:to |to be )?(strictly under|strictly over|at least|at most|above|below|under|over) (-?\d+(?:\.\d+)?)$)");
    static const auto includedLimit=Rx(R"(^(?:now )?(?:the |my )?car(?:'s)? ([xyz])(?: coordinate)? (?:should be|must be|has to be|is) (-?\d+(?:\.\d+)?) or (above|higher|below|lower)$)");
    if(const auto m=minimumY.match(c);m.hasMatch())
        c=QStringLiteral("the car must be ")+(m.captured(1)=="minimum"?"at least ":"at most ")+m.captured(2)+" "+m.captured(3);
    else if(const auto m=dimensionRule.match(c);m.hasMatch()) {
        const auto op=m.captured(2)=="strictly under"?"under":m.captured(2)=="strictly over"?"over":m.captured(2);
        c=QStringLiteral("the car must be ")+op+" "+m.captured(1)+" "+m.captured(3);
    } else if(const auto m=includedLimit.match(c);m.hasMatch())
        c=QStringLiteral("the car must be ")+(m.captured(3)=="above"||m.captured(3)=="higher"?"at least ":"at most ")+m.captured(1)+" "+m.captured(2);
    static const auto guardedCoordinate=Rx(R"(^(?:now )?(?:(?:set|change|make) (?:my |the )?(?:condition|conditions|rule) (?:to be |to )?|make |i (?:want|need) )?(?:(?:the |my )?car(?:'s)? (?:position )?)?([xyz])(?: coordinate| position)? (?:(?:should|must|has to|needs to) be |(?:to be|is|stays) )?(?:strictly )?(higher than|lower than|greater than|less than|above|below|over|under|at least|at most|no lower than|no higher than) (-?\d+(?:\.\d+)?)(?: (?:as a condition|for the condition))?$)");
    if(const auto m=guardedCoordinate.match(c);m.hasMatch()){
        const auto op=m.captured(2)=="higher than"?QStringLiteral("above"):m.captured(2)=="lower than"?QStringLiteral("below"):m.captured(2)=="no lower than"?QStringLiteral("at least"):m.captured(2)=="no higher than"?QStringLiteral("at most"):m.captured(2);
        // Keep the existing condition combiner rather than adding a second Boolean grammar.
        c=QStringLiteral("the car must be ")+op+" "+m.captured(1)+" "+m.captured(3);
    }
    static const auto condLead = Rx(
        R"(^(?:(?:with|having|add|set|put|use|make sure|ensure|enforce|make|require|requires|required|conditioned on|conditional on|on condition that)\s+)?(?:a\s+|the\s+)?(?:(?:condition|conditions|constraint|requirement)\b)?\s*(?:(?:that|where|of|for|so that)\b|:)?\s*(?:the\s+)?(?:(?:car|it)\b)?\s*(?:(?:must|should|has to|needs to|need to|have to|to be|is|be|are|stays?|keeps?|remains?)\b)?\s*(?:(?:be|being|keep|stay)\b)?\s*)");
    static const auto conditionWords = Rx(R"(\b(?:condition|conditions|constraint|must|should|has to|needs to|while|only when|only if|the car is|the car must|car must|car should|ensure|enforce|make sure|require|requires|required|requirement|need|needs)\b|^(?:car\s+)?(?:x|y|z|speed|velocity|height|roll|pitch|yaw)\b|[<>=]|^(?:after|past|before)\s+(?:the\s+)?(?:checkpoint|cp|\d))");
    const bool setupContext = std::any_of(out.steps.begin(), out.steps.end(),
                                          [](const LocalProgramStep &s) { return s.kind != u"command"; });
    static const auto upVector=Rx(R"(^(?:(?:require|ensure|make sure)(?: that)? )?(?:the |my )?car(?:'s)? (?:local )?up (?:direction|axis|vector) (?:(?:should|must|to) )?(?:(not) )?(?:points? |is pointed |faces? )(down(?:wards?)?|up(?:wards?)?|below horizontal|above horizontal)$)");
    const auto asCondition = [&]() -> QString {
        if (const auto m=upVector.match(c);m.hasMatch())
            return UpDirection(m.captured(2).startsWith("up") || m.captured(2)=="above horizontal",!m.captured(1).isEmpty());
        static const auto restated = Rx(R"(\s*\([^()]{1,30}\))");  // "moving downwards (falling)": the same said again
        QString body = QString(c).remove(restated).remove(condLead).simplified();
        static const auto personalAngle=Rx(R"(^i (?:want|need) (?:the |my )?(roll|pitch|yaw)(?: angle)? to be (.+)$)");
        if (const auto m=personalAngle.match(body);m.hasMatch())
            body=m.captured(1)+" "+m.captured(2);

        static const auto onlyWhen = Rx(R"(^(?:but\s+)?(?:only\s+)?(?:while|when|whenever|if|once|after(?=\s+(?:the\s+car|it|we|i)\s))\s+(?:the\s+)?(?:car\s+)?(?:is\s+)?)");
        body.remove(onlyWhen);
        static const auto notWord = Rx(R"(\b(?:not|never|isn't|is not|mustn't|must not|shouldn't)\b)");
        bool negated = false;
        if (auto it=notWord.globalMatch(body); it.hasNext()) { it.next(); if (it.hasNext()) return {}; negated = true; body.remove(notWord); body = body.simplified(); }
        return Condition(body, negated);
    };
    static const auto personalAngleRequest=Rx(R"(^i (?:want|need) (?:the |my )?(?:roll|pitch|yaw)(?: angle)? to be )");
    if (acceptedIf.hasMatch() || upVector.match(c).hasMatch() || conditionWords.match(c).hasMatch() ||
        personalAngleRequest.match(c).hasMatch() || matched || setupContext) {
        QString expr;
        static const auto orWord = Rx(R"(\s+or\s+(?!equal\s+to\b|(?:more|less|greater|higher|lower|above|below|over|under|bigger|smaller|fewer)(?:\s*$)))");
        if (orWord.match(c).hasMatch()) {
            // "falling or gear 2": one condition; every part must be one.
            QStringList parts;
            const auto whole = c;
            for (const auto &part : whole.split(orWord, Qt::SkipEmptyParts)) {
                c = part.simplified();
                const auto e = asCondition();
                if (e.isEmpty()) { parts.clear(); break; }
                parts << e;
            }
            c = whole;
            if (parts.size() >= 2) expr = parts.join(QStringLiteral(" or "));
        } else {
            expr = asCondition();
        }
        if (!expr.isEmpty()) {
            out.steps.append({QStringLiteral("condition"), QJsonObject{{"expr", expr}}, {}});
            return true;
        }
        // Two conditions said without "and": "over 250 km/h in gear 1", "speed under 205 sliding". Each half must be
        // a whole condition on its own; exactly one split may work.
        const QStringList words = c.split(u' ', Qt::SkipEmptyParts);
        if (words.size() >= 2 && words.size() <= 12) {
            const auto whole = c;
            QStringList found;
            for (int i = 1; i < words.size(); ++i) {
                c = words.mid(0, i).join(u' ');
                const QString a = asCondition();
                c = words.mid(i).join(u' ');
                const QString b = asCondition();
                if (!a.isEmpty() && !b.isEmpty() && a != b) found << a + QChar(0) + b;
            }
            c = whole;
            if (found.size() == 1) {
                for (const QString &e : found.first().split(QChar(0)))
                    out.steps.append({QStringLiteral("condition"), QJsonObject{{"expr", e}}, {}});
                return true;
            }
        }
    }
    if (matched) { out.unknown = clause; return false; }
    // In a setup, a checkpoint named without a verb ("..., then checkpoint 2") could be its condition or a seek:
    // not understood rather than guessed.
    static const auto bareCheckpoint = Rx(R"(^(?:(?:and|then|and then)\s+)*(?:the\s+)?(?:checkpoint|cp)\s*\d+$)");
    if (setupContext && bareCheckpoint.match(c).hasMatch()) { out.unknown = clause; return false; }
    // Thanks for something is no command ("thank you for the status; move to checkpoint time").
    static const auto thanks = Rx(R"(^(?:thanks|thank\s+you|cheers|ta)(?:\s+(?:so\s+much|a\s+lot|for\b.*))?$)");
    if (thanks.match(c).hasMatch()) { ++out.dropped; return true; }
    // A statement is context, not a command: "i m recording", "i m done with this workspace".
    // Not once setup steps came first ("..., when y is over 250 and i m falling": "i" is the car), and never a
    // state of the car: such a clause must parse or the request is not understood.
    static const auto carState = Rx(R"(\b(?:falling|flying|airborne|in the air|rising|climbing|dropping|landing|sliding|drifting|skidding|spinning|turning|braking|accelerating|slowing|moving|going|on the ground|upside down|over|under|above|below|faster|slower|speed|gear)\b)");
    const bool afterSetup = std::any_of(out.steps.begin(), out.steps.end(), [](const LocalProgramStep &s) { return s.kind != u"command"; });
    if (IsStatement(c)) {
        static const auto firstPerson = Rx(R"(^(?:i\s*'?\s*m|i am|we\s*'?\s*re|we are)\b)");
        if (!afterSetup && !(firstPerson.match(c).hasMatch() && carState.match(c).hasMatch())) { ++out.dropped; return true; }
        out.unknown = clause;  // never a command ("i m recording" is not "export a video")
        return false;
    }
    // "set strategy to tree search and make it faster": "it" is the thing just named, not the playback.
    static const auto itFaster = Rx(R"(^(?:make|set|turn|get)\s+(?:it|that|this|them)\s+(?:faster|slower|quicker|go faster|go slower)\b)");
    if (itFaster.match(c).hasMatch() && std::any_of(out.steps.begin(), out.steps.end(), [](const LocalProgramStep &s) {
            return s.kind != u"command" || (s.command && !QString::fromLatin1(LocalActionId(s.command->action)).startsWith(QLatin1String("viewer.")));
        })) { out.unknown = clause; return false; }
    // A whole catalog command.
    QString problem;
    if (auto intent = ParseLocalIntent(c, problem)) {  // the clause without courtesy ("too", "please")
        out.steps.append({QStringLiteral("command"), QJsonObject{}, intent});
        return true;
    }
    out.unknown = clause;
    return false;
}

// The native condition language has no general Boolean 'not'. Invert
// each closed numeric comparison, then apply De Morgan to one connector
// kind. A bare scope, nested grouping, or mixed AND/OR is never guessed.
QString ScoringNumericComplement(QString body) {
    body=body.simplified();
    body.replace(u'’',u'\'');
    static const auto world=Rx(R"(^(?:(?:the )?car(?:'s)? )?world ([xyz])(?: (?:coordinate|position))? (.+)$)");
    if (const auto m=world.match(body);m.hasMatch())
        body=m.captured(1)+u' '+m.captured(2);
    static const auto justSpeed=Rx(R"(^(?:(?:the )?car is )((?:above|below|under|over|at least|at most) .+ (?:kph|kmh|km/h|mph))$)");
    if (const auto m=justSpeed.match(body);m.hasMatch()) body=m.captured(1);
    static const auto exactAngle=Rx(R"(^(.*\b(?:roll|pitch|yaw)) is exactly (.+)$)");
    if (const auto m=exactAngle.match(body);m.hasMatch())
        body=m.captured(1)+QStringLiteral(" equals ")+m.captured(2);
    const auto expr=Condition(body,false);
    static const auto closed=Rx(R"(^((?:car\.(?:position\.[xyz]|velocity\.[xyz]|speed|roll|pitch|yaw)|kmh\(car\.speed\)|deg\(car\.(?:roll|pitch|yaw)\))) (>=|<=|!=|=|>|<) (-?\d+(?:\.\d+)?(?:e[+-]?\d+)?)$)");
    const auto m=closed.match(expr);
    if (!m.hasMatch()) return {};
    bool ok=false;
    const auto value=m.captured(3).toDouble(&ok);
    if (!ok || !std::isfinite(value) || std::abs(value)>1000000.) return {};
    return m.captured(1)+u' '+Flip(m.captured(2))+u' '+m.captured(3);
}

QString ScoringGuardComplement(const QString &guard) {
    if (const auto atom=ScoringNumericComplement(guard);!atom.isEmpty()) return atom;
    // Keep comparison phrases such as 'less than or equal to' and
    // '82 or more' inside their atomic condition during the split.
    static const auto connector=Rx(R"(\s+(and|or)\s+(?!equal to\b|(?:more|less|higher|lower|above|below|greater|fewer)(?:\s|$)))");
    int start=0;
    QString connective;
    QStringList terms;
    for (auto it=connector.globalMatch(guard);it.hasNext();) {
        const auto m=it.next();
        if (terms.size()>=2 || (!connective.isEmpty() && connective!=m.captured(1))) return {};
        connective=m.captured(1);
        const auto term=ScoringNumericComplement(guard.mid(start,m.capturedStart()-start));
        if (term.isEmpty()) return {};
        terms << QStringLiteral("(")+term+u')';
        start=static_cast<int>(m.capturedEnd());
    }
    if (terms.isEmpty()) return {};
    const auto last=ScoringNumericComplement(guard.mid(start));
    if (last.isEmpty()) return {};
    terms << QStringLiteral("(")+last+u')';
    return terms.join(connective=="and"?QStringLiteral(" or "):QStringLiteral(" and "));
}

int Rank(const QString &kind) {
    if (kind == u"point_place_v1" || kind == u"target_translate_v1" || kind == u"target_resize_v1" || kind == u"target_radial_v1") return 3;
    static const QStringList order{"target", "box_place", "box_size", "window", "condition", "command"};
    return order.indexOf(kind);
}

// Steps placed from the car (a box target alone goes at the car too).
bool PlacedFromCar(const QString &kind) {
    return kind == u"target" || kind == u"box_place" || kind == u"box_size" || kind == u"point_place_v1" ||
           kind == u"target_translate_v1";
}

bool FromPlayhead(const LocalIntent &intent) {
    using A = LocalAction;
    if (intent.action == A::TasBranchHere) return true;
    if (intent.action != A::PassWindow || !intent.passWindow) return false;
    const auto fromHere = [](const std::optional<ReplayEventReference> &event) {
        return event && (event->kind == ReplayEventKind::Current || event->kind == ReplayEventKind::Next ||
                         event->kind == ReplayEventKind::Previous);
    };
    return fromHere(intent.passWindow->startEvent) || fromHere(intent.passWindow->endEvent);
}
}  // namespace

bool IsLocalProgramOrderProblem(const QString &problem) {
    return problem.contains(QLatin1String(" first, then ")) && problem.endsWith(QLatin1String(" on its own. Nothing changed."));
}

bool IsLocalWindowOffsetProblem(const QString &problem) {
    return problem.startsWith(QLatin1String("Is the window in race time, or counted from the checkpoint?"));
}

QString LocalProgramOrderProblem(const QList<LocalProgramStep> &said) {
    using A = LocalAction;
    for (int i = 0; i < said.size(); ++i) {
        if (said[i].kind != u"command" || !said[i].command) continue;
        const A first = said[i].command->action;
        const auto firstEffect = LocalActionEffect(first);
        const bool view = firstEffect == LocalEffect::Read || firstEffect == LocalEffect::View;
        for (int j = i + 1; j < said.size(); ++j) {
            const auto &later = said[j];
            const bool command = later.kind == u"command";
            if (command && !later.command) continue;
            if (command) {
                const auto effect = LocalActionEffect(later.command->action);
                // Views keep their order among themselves, and a changing command already runs before the views.
                if (!view || effect == LocalEffect::Read || effect == LocalEffect::View) continue;
            }
            switch (first) {
            case A::TabNew: case A::TabDuplicate: case A::NextTab: case A::PreviousTab: case A::JumpTab: case A::TabByName:
                return QStringLiteral("Change the tab first, then say the rest on its own. Nothing changed.");
            case A::Seek: case A::Rewind: case A::Step: case A::InputJump: case A::JumpBack: case A::SelectRun:
                if (command ? FromPlayhead(*later.command) : PlacedFromCar(later.kind))
                    return QStringLiteral("Move the replay first, then say the rest on its own. Nothing changed.");
                break;
            case A::HistorySelect:
                if (command && (later.command->action == A::UseHistorySetup || later.command->action == A::HistoryKeep ||
                                later.command->action == A::OpenHistoryCopy))
                    return QStringLiteral("Select the History result first, then say the rest on its own. Nothing changed.");
                break;
            case A::ConditionClear:
                if (later.kind == u"condition")
                    return QStringLiteral("Clear the conditions first, then add the new one on its own. Nothing changed.");
                break;
            case A::PassReset: case A::PassAdd: case A::PassEnable: case A::PassSetOne: case A::PassRange:
                // The window goes to the passes that are on when it is set.
                if (later.kind == u"window" && !(first == A::PassSetOne && said[i].command->argument == u"off") &&
                    !(first == A::PassRange && said[i].command->argument.startsWith(QLatin1String("off"))))
                    return QStringLiteral("Change the passes first, then set the input window on its own. Nothing changed.");
                break;
            case A::SetupUse: case A::UseHistorySetup: case A::TasOpen: case A::TabClose: case A::OpenFirstRun: case A::OpenHistoryCopy:
                return QStringLiteral("Say that change first, then the rest on its own. Nothing changed.");
            default: break;
            }
        }
    }
    return {};
}

QString RepairSpoken(const QString &spoken) {
    bool retracted = false;
    const auto t = Repair(language::PrepareSpoken(spoken, true).split(u' ', Qt::SkipEmptyParts), &retracted);
    return retracted ? QString() : t.join(u' ');
}

namespace {
#ifdef FV_PARSE_MEMO
// How many of these steps are certain to stay in the program: a command said again right after itself is dropped,
// conditions joined by "and" can become one, and a later window, box or target replaces an earlier one.
int CertainSteps(const QList<LocalProgramStep> &steps, const QList<int> &conditionBreaks) {
    int certain = 0;
    for (int i = 0; i < steps.size(); ++i) {
        const auto &s = steps[i];
        if (s.kind == u"command")
            certain += !(i > 0 && steps[i - 1].kind == u"command" && s.command && steps[i - 1].command &&
                         SameCommand(*steps[i - 1].command, *s.command));
        else if (s.kind == u"condition")
            certain += i == 0 || steps[i - 1].kind != u"condition" || conditionBreaks.contains(i);
        else
            certain += s.kind.endsWith(QStringLiteral("_v1"));
    }
    return certain;
}
#endif

// A scored restriction ("only when speed exceeds 150") is not a guard
// on a second imperative. Keep it on the ordinary condition/setup route.
const QRegularExpression &OnlyWhenLead() {
    static const auto lead=QRegularExpression(
        R"(^(?:please\s+)?only\s+when\s+)", QRegularExpression::CaseInsensitiveOption);
    return lead;
}
}  // namespace

bool LooksLikeLocalNumericScope(const QString &spoken) {
    if (spoken.size()>1200)return false;
    static const auto lead=QRegularExpression(
        R"(^(?:please\s+)?(?:only\s+)?(?:if|when|whenever|while|as long as|once)\s+)",
        QRegularExpression::CaseInsensitiveOption);
    static const auto tail=QRegularExpression(
        R"(^(?:please\s+)?(?:require|ensure|make sure)\b.+\s(?:while|when|whenever|as long as|once)\s+)",
        QRegularExpression::CaseInsensitiveOption);
    const auto source=spoken.trimmed();
    const auto match=lead.match(source);
    if (!match.hasMatch())return tail.match(source).hasMatch();
    // Keep casual temporal questions out of this route, but catch unknown
    // guards when the body explicitly asks for a scoped requirement.
    static const auto requirement=QRegularExpression(
        R"((?:,\s*(?:then\s+)?|\s+(?:then\s+)?)(?:require|ensure|make sure)\b)",
        QRegularExpression::CaseInsensitiveOption);
    static const auto state=QRegularExpression(
        R"(^(?:(?:the |my )?car(?:'s)? (?:world |local )?|world )?(?:[xyz]|yaw|pitch|roll|height|speed|velocity|car[.][a-z]+)\b)",
        QRegularExpression::CaseInsensitiveOption);
    const auto body=source.mid(match.capturedEnd());
    const bool hasConsequent=requirement.match(body).hasMatch();
    if (!hasConsequent && OnlyWhenLead().match(source).hasMatch()) return false;
    return hasConsequent || state.match(body).hasMatch();
}

std::optional<LocalProgram> ParseLocalProgram(const QString &spoken, QString &problem, std::optional<LocalIntent> *single) {
    if (single) single->reset();
#ifdef FV_PARSE_MEMO
    if (fvoice::OutOfWork()) { problem = QString::fromLatin1(fvoice::kTooMuchWork); return {}; }
#endif
    if (spoken.size() > 600) { problem = QStringLiteral("That is too long. Say it in parts."); return {}; }
    // Negated or hypothetical as a whole: not a request.
    static const auto refuse = Rx(R"(^\s*(?:don't|do not|never|please don't|i don't want|what if|would it|will it|could it|suppose)\b)");
    if (refuse.match(spoken).hasMatch()) { problem = QStringLiteral("Nothing changed."); return {}; }
    if (AffirmativeReply(spoken)) { problem = QStringLiteral("There is nothing to confirm. Say the command on its own."); return {}; }
    if (OtherAppRequest(spoken)) { problem = QStringLiteral("ForeverTAS cannot do that in another app. Nothing changed."); return {}; }
    // A question back about an argument ("List passes that read... which input?") is not a request.
    static const auto askBack = Rx(R"(\b(?:which|what)\s+\w+(?:\s+number)?\s*\?\s*$)");
    if (askBack.match(spoken.toLower()).hasMatch()) { problem = QStringLiteral("Which one? Say it with its number or name."); return {}; }
    // "How far is checkpoint... what's its number?": trailing off into a question back.
    static const auto trailQuestion = Rx(R"((?:\.\.\.|\x{2026}).*\?\s*$)");
    if (trailQuestion.match(spoken).hasMatch()) { problem = QStringLiteral("Which one? Say it with its number or name."); return {}; }
    static const auto hypothetical = Rx(R"(\b(?:hypothetically|hypothetical|if it were|if it was|if the car were|imagine|pretend|in theory|theoretically)\b)");
    if (hypothetical.match(spoken).hasMatch()) { problem = QStringLiteral("That sounds hypothetical. Nothing changed."); return {}; }
    // A literal coordinate-system name is an explicit choice, not
    // conversational shorthand and not a sentence split at its dots.
    static const auto literalAngle=QRegularExpression(
        R"(^(?:please +)?(?:(?:add|set) (?:(?:a|the) )?condition(?: that)? +|require +)((?:deg[(])?car[.](?:prev[.])?(?:tmi[.])?(?:pitch|roll|yaw))(\)?)[ \t]*(>=|<=|!=|==|=|>|<)[ \t]*(-?\d{1,7}(?:[.]\d{1,6})?)(?: please)?[.]?$)",
        QRegularExpression::CaseInsensitiveOption);
    if (const auto match=literalAngle.match(spoken.trimmed());match.hasMatch()) {
        auto expr=match.captured(1).toLower();
        const auto close=match.captured(2);
        if (expr.startsWith("deg(")!=!close.isEmpty()) return {};
        expr+=close+u' '+match.captured(3)+u' '+match.captured(4);
        return LocalProgram{{LocalProgramStep{"condition",{{"expr",expr}},{}}}};
    }
    bool retracted = false;
    auto normalized=language::PrepareSpoken(spoken, true);
    // A leading physical-state clause qualifies what follows. It is not
    // an extra AND restriction, and cannot defer an ordinary command to
    // execute later. Only an explicit scoring-time implication is supported.
    static const auto conditionalState=Rx(
        R"(^(?:if|when|whenever|while) (?:the )?(?:car )?(?:is )?(airborne|in the air|off the ground|on the ground|grounded|sliding|drifting|skidding|falling|dropping|free falling)(?: (at scoring|at evaluation(?: time)?|when scoring))?\s*(?:,\s*(?:then )?| then )(.+)$)");
    if (const auto scoped=conditionalState.match(normalized);scoped.hasMatch()) {
        const auto scope=QStringLiteral("Say if this is a scoring-time rule. No conditions or actions were applied.");
        if (scoped.captured(2).isEmpty() || normalized.startsWith(QLatin1String("while "))) {
            problem=scope; return {};
        }
        const auto requirement=scoped.captured(3);
        static const auto require=Rx(R"(^(?:require|ensure|make sure)(?: that)?\s+)");
        if (!require.match(requirement).hasMatch()) {problem=scope;return {};}
        Parsed consequent;
        const auto guard=Condition(scoped.captured(1), true);
        if(guard.isEmpty() || !Clause(requirement,consequent) || consequent.steps.size()!=1 ||
           consequent.steps.front().kind!=QLatin1String("condition")) {problem=scope;return {};}
        const auto expr=consequent.steps.front().fields.value(QStringLiteral("expr")).toString();
        if(expr.isEmpty()) {problem=scope;return {};}
        // A implies B is (not A) OR B. These closed guards already have
        // exact negated forms in the condition catalog. No temporal/state
        // history claim or automatic command is implied.
        return LocalProgram{{LocalProgramStep{"condition",{{"expr","("+guard+") or ("+expr+")"}},{}}}};
    }
    // Numeric scoring guards are point-in-time implications only. Do not
    // fall through to splitting the requirement into unconditional edits
    // if the clock or any part of the antecedent was not understood.
    if ((normalized.startsWith("if ") || normalized.startsWith("when ") ||
         normalized.startsWith("whenever ") || normalized.startsWith("while ") ||
         normalized.startsWith("at ")) &&
        (normalized.contains("at scoring") || normalized.contains("at evaluation") ||
         normalized.contains("when scoring"))) {
        static const auto prefix=Rx(R"(^(?:at scoring(?: time)?|at evaluation(?: time)?|when scoring)\s*,?\s+(?:if|when|whenever) ([^,;(){}]{1,190}?)(?:\s*,\s*(?:then )?| then )(.+)$)");
        static const auto suffix=Rx(R"(^(?:if|when|whenever) ([^,;(){}]{1,190}?) (?:at scoring(?: time)?|at evaluation(?: time)?|when scoring)(?:\s*,\s*(?:then )?| then )(.+)$)");
        static const auto scopedLead=Rx(R"(^(?:(?:at scoring(?: time)?|at evaluation(?: time)?|when scoring)\s*,?\s+)?(?:if|when|whenever|while)\s+)");
        static const auto require=Rx(R"(^(?:require|ensure|make sure)(?: that)?\s+)");
        static const auto blockedPunctuation=Rx(R"([;(){}\[\]])");
        const auto scope=QStringLiteral("Say if this is a scoring-time rule. No conditions or actions were applied.");
        if (normalized.size()>390) {problem=scope; return {};}
        auto match=prefix.match(normalized);
        if (!match.hasMatch()) match=suffix.match(normalized);
        if (match.hasMatch()) {
            const auto guard=ScoringGuardComplement(match.captured(1));
            const auto body=match.captured(2);
            Parsed consequent;
            if (guard.isEmpty() || blockedPunctuation.match(body).hasMatch() || !require.match(body).hasMatch() ||
                !Clause(body,consequent) || consequent.steps.size()!=1 ||
                consequent.steps.front().kind!="condition") { problem=scope; return {}; }
            const auto expr=consequent.steps.front().fields.value("expr").toString();
            if (expr.isEmpty()) { problem=scope; return {}; }
            return LocalProgram{{LocalProgramStep{"condition",{{"expr","("+guard+") or ("+expr+")"}},{}}}};
        }
        if (scopedLead.match(normalized).hasMatch()) {problem=scope; return {};}
    }
    // A complete pointwise requirement implies its guard, it does not
    // require the guard on every scored tick. "Once" can mean latch after
    // the first occurrence; the pointwise condition language cannot do
    // that, so ask rather than turning it into two permanent restrictions.
    const bool scopedNumeric=LooksLikeLocalNumericScope(normalized);
    const bool scoreRestriction=!scopedNumeric && OnlyWhenLead().match(normalized).hasMatch();
    if (scopedNumeric) {
        const auto scope=QStringLiteral("Say if this is a scoring-time rule. No conditions or actions were applied.");
        static const auto state=Rx(R"(^(?:when|whenever|while|as long as) ([^,;(){}]{1,190}?)(?:\s*,\s*(?:then )?| then |\s+(?=(?:require|ensure|make sure)\b))(.+)$)");
        static const auto tail=Rx(R"(^(?<need>(?:require|ensure|make sure) .+?) (?<!only )(?:while|when|whenever|as long as) (?<guard>[^,;(){}]{1,190})$)");
        static const auto requirement=Rx(R"(^(?:require|ensure|make sure)(?: that)?\s+)");
        static const auto extraClause=Rx(R"([,;{}\[\]])");
        if (normalized.size()>390) {problem=scope;return {};}
        QString antecedent,body;
        if (const auto match=state.match(normalized);match.hasMatch()) {
            antecedent=match.captured(1);body=match.captured(2);
        } else if (const auto trailing=tail.match(normalized);trailing.hasMatch()) {
            antecedent=trailing.captured("guard");body=trailing.captured("need");
        }
        const auto guard=ScoringGuardComplement(antecedent);
        Parsed consequent;
        if (guard.isEmpty() || extraClause.match(body).hasMatch() || !requirement.match(body).hasMatch() ||
            !Clause(body,consequent) || consequent.steps.size()!=1 ||
            consequent.steps.front().kind!="condition") {problem=scope;return {};}
        const auto expr=consequent.steps.front().fields.value("expr").toString();
        if (expr.isEmpty()) {problem=scope;return {};}
        return LocalProgram{{LocalProgramStep{"condition",{{"expr","("+guard+") or ("+expr+")"}},{}}}};
    }
    // A named finish-time objective together with an explicit input edit
    // interval is one setup, not an instruction to start looking for a run.
    static const auto wantFinish=Rx(R"(^(?:i want|use) (?:the )?finish time and (.+)$)");
    if (const auto joined=wantFinish.match(normalized);joined.hasMatch()) {
        if (const auto interval=ConversationalWindow(joined.captured(1));
            interval && interval->first>=0 && interval->second>interval->first &&
            interval->second<=7200. && std::abs(interval->first*100.-std::round(interval->first*100.))<1e-8 &&
            std::abs(interval->second*100.-std::round(interval->second*100.))<1e-8) {
            return LocalProgram{{LocalProgramStep{"command",{},LocalIntent{LocalAction::SetTarget,QStringLiteral("finish time")}},
                LocalProgramStep{"window",{{"from_s",interval->first},{"to_s",interval->second}}, {}}}};
        }
    }
    // Bind closely joined geometry clauses, rather than losing a size axis
    // at a comma/AND or treating explicit Point placement as two edits.
    if (normalized.contains(u',') || normalized.contains(QLatin1String(" and ")))
        if (const auto shape=GroundGeometryWording(normalized);!shape.isEmpty()) normalized=shape;
    if (normalized.contains(u','))
        if (const auto expr=GroundCoordinateWording(normalized);!expr.isEmpty())
            return LocalProgram{{LocalProgramStep{"condition",{{"expr",expr}}, {}}}};
    if (const auto target=ConversationalTarget(normalized);target && single) {
        *single=target;
        problem=QStringLiteral("A single command.");
        return {};
    }
    // A named window followed by its numeric range, or both endpoints
    // spoken as independent settings, is still one pass-window command.
    static const auto windowPause=Rx(R"(^(?:the |my )?(?:pass|input(?: change)?) window\s*,\s*(\d.*)$)");
    if(const auto m=windowPause.match(normalized);m.hasMatch())normalized="the pass window "+m.captured(1);
    static const auto endPoints=Rx(R"(^(?:start modifying|start (?:the |my )?(?:input |pass )?window|(?:my |the )?input changes should start) at (\d+(?:\.\d+)?\s*(?:ms|seconds?|s)?) and (?:cut (?:that|it) off|end (?:the |my )?(?:input |pass )?window|finish) at (\d+(?:\.\d+)?\s*(?:ms|seconds?|s)?)$)");
    if(const auto m=endPoints.match(normalized);m.hasMatch())normalized="the pass window from "+m.captured(1)+" to "+m.captured(2);
    static const auto afterRange=Rx(R"(^(from \d+(?:\.\d+)?\s*(?:seconds?|s)? (?:to|until|till|through) \d+(?:\.\d+)?\s*(?:seconds?|s)?)\s*,\s*(?:modify|change) (?:my |the )?inputs$)");
    if(const auto m=afterRange.match(normalized);m.hasMatch())normalized="the pass window "+m.captured(1);
    const auto tokens = Repair(normalized.split(u' ', Qt::SkipEmptyParts), &retracted);
    if (retracted) { problem = QStringLiteral("Cancelled. Nothing changed."); return {}; }
    Parsed parsed;
    QString lastVerb, pendingRange, pendingPart;
    // A correction can drop the "of": "12 metres behind the car, no, 10 metres ahead" leaves "10 metres ahead the car".
    static const QSet<QString> sides{"ahead", "behind", "left", "right", "above", "below"};
    auto toks = tokens;
    for (int i = 1; i + 1 < toks.size(); ++i)
        if (sides.contains(toks[i]) && toks[i + 1] == u"the" && i + 2 < toks.size() && toks[i + 2] == u"car") toks.insert(i + 1, QStringLiteral("of"));
    static const QSet<QString> carryVerbs{"show", "hide", "open", "close", "list", "enable", "disable", "start", "stop",
                                          "remove", "delete", "select", "duplicate", "describe", "reset"};
    const auto clauses = Clauses(toks);
    // Allow a defined box to be referred to before or after the declaration,
    // just as window and condition clauses can precede their target.
    // An isolated "my/the box" placement is not a declaration.
    static const auto boxDeclaration = Rx(
        R"(^(?:(?:please|could you|can you|set this up so) )*(?:(?:set |make |use |create |add )?(?:(?:the|this) )?target (?:to |as |is )?(?:a |an )?(?:new )?(?:box|cube|cuboid)|(?:set |make |use |create |add )?(?:(?:a|an|the|this) )?(?:new )?(?:box|cube|cuboid) (?:target|size|window)|(?:set |make |use |create |add )?target (?:box|cube|cuboid))\b)");
    if (clauses.size() > 1) {
        for (const auto &part : clauses) {
            if (boxDeclaration.match(part.words.join(u' ')).hasMatch()) {
                parsed.declaresBox = true;
                break;
            }
        }
    }
    QList<int> conditionBreaks;
    for (const auto &part : clauses) {
#ifdef FV_PARSE_MEMO
        // More steps than one answer holds: refused here, before the other clauses and readings are parsed.
        if (CertainSteps(parsed.steps, conditionBreaks) > fvoice::kMostSteps) {
            fvoice::StopWork();
            problem = QString::fromLatin1(fvoice::kTooMuchWork);
            return {};
        }
#endif
        const auto &clause=part.words;
        if(!part.joinedByAnd)conditionBreaks.append(int(parsed.steps.size()));
        // "show telemetry and then the splits panel": a clause without its verb
        // takes the previous command's verb, only if it then parses whole.
        if (!clause.isEmpty() && !lastVerb.isEmpty() && !carryVerbs.contains(clause.first())) {
            Parsed probe = parsed;
            if (!Clause(clause.join(u' '), probe)) {
                Parsed withVerb = parsed;
                if (Clause(lastVerb + u' ' + clause.join(u' '), withVerb)) { parsed = withVerb; continue; }
            }
        }
        if (!clause.isEmpty() && carryVerbs.contains(clause.first())) lastVerb = clause.first();
        // "From 2.8 to 4.1 seconds, make a box target; ...": a range said before the setup it belongs to waits for
        // the setup's first step.
        static const auto leadingRange = Rx(R"(^(?:(?:from|between|over|during|in|within|at|for)\s+)?-?\d+(?:\.\d+)?\s*(?:seconds?|secs?|s)?\s*(?:to|until|till|through|and|-)\s*\d+(?:\.\d+)?\s*(?:seconds?|secs?|s)?$)");
        if (parsed.steps.isEmpty() && pendingRange.isEmpty() && leadingRange.match(clause.join(u' ')).hasMatch()) {
            pendingRange = clause.join(u' ');
            continue;
        }
        // "Time window first: 5.5 seconds until 7.25", "size 1st: 2 by 6.5": a clause naming only a part takes its
        // value from the next clause.
        static const auto partOnly = Rx(R"(^(?:(?:set|make|change)\s+)?(?:the\s+)?(?:time\s*frame|timeframe|time window|input window|window|size|dimensions?|box size)(?:\s+(?:1st|first))?$)");
        if (partOnly.match(clause.join(u' ')).hasMatch() && pendingPart.isEmpty()) {
            pendingPart = clause.join(u' ').remove(QRegularExpression(QStringLiteral("\\s+(?:1st|first)$")));
            continue;
        }
        QString text = clause.join(u' ');
        static const auto partColon = Rx(R"(^((?:(?:set|make|change)\s+)?(?:the\s+)?(?:time\s*frame|timeframe|time window|input window|window|size|dimensions?|box size))(?:\s+(?:1st|first))?\s*:\s*)");
        text.replace(partColon, QStringLiteral("\\1 "));
        if (!pendingPart.isEmpty()) {
            Parsed joined = parsed;
            if (!Clause(pendingPart + u' ' + text, joined)) {
                if (!joined.problem.isEmpty()) { problem = joined.problem; return {}; }
                problem = QStringLiteral("I did not understand “%1”. Nothing changed.").arg(pendingPart.left(80));
                return {};
            }
            parsed = joined;
            pendingPart.clear();
        } else if (!Clause(text, parsed)) {
            if (!parsed.problem.isEmpty()) { problem = parsed.problem; return {}; }
            problem = QStringLiteral("I did not understand “%1”. Nothing changed.").arg(
                QString(parsed.unknown).replace(QRegularExpression(QStringLiteral("(?<=\\d)_(?=\\d)")), QStringLiteral(",")).left(80));
            return {};
        }
        if (!pendingRange.isEmpty() &&
            std::any_of(parsed.steps.begin(), parsed.steps.end(), [](const LocalProgramStep &st) { return st.kind != u"command"; })) {
            if (!Clause(pendingRange, parsed)) {
                problem = QStringLiteral("I did not understand “%1”. Nothing changed.").arg(pendingRange.left(80));
                return {};
            }
            pendingRange.clear();
        }
    }
    if (!pendingPart.isEmpty()) {
        problem = QStringLiteral("I did not understand “%1”. Nothing changed.").arg(pendingPart.left(80));
        return {};
    }
    if (!pendingRange.isEmpty()) {
        problem = QStringLiteral("I did not understand “%1”. Nothing changed.").arg(pendingRange.left(80));
        return {};
    }
    if (parsed.steps.isEmpty()) { problem = QStringLiteral("Nothing to do."); return {}; }
    if (scoreRestriction) {
        // Preserve independent setup edits alongside the score restriction;
        // never run an action now that could be meant to wait for the state.
        const bool hasCondition=std::any_of(parsed.steps.begin(),parsed.steps.end(),
            [](const LocalProgramStep &step) { return step.kind==u"condition"; });
        const bool onlySetup=std::all_of(parsed.steps.begin(),parsed.steps.end(),[](const LocalProgramStep &step) {
            if (step.kind!=u"command") return true;
            if (!step.command) return false;
            const auto action=step.command->action;
            return action==LocalAction::SetTarget || action==LocalAction::SetStrategy ||
                   action==LocalAction::UseCpu || action==LocalAction::SetBackend || action==LocalAction::CpuWorkers;
        });
        if (!hasCondition || !onlySetup) {
            problem=QStringLiteral("Say if this is a scoring-time rule. No conditions or actions were applied.");
            return {};
        }
    }
    // A contiguous chain of condition atoms joined by spoken AND must keep
    // normal Boolean precedence regardless of unrelated surrounding actions.
    // A sequencing marker (comma/then) instead starts an independent rule.
    static const auto explicitGroup=Rx(R"(\b(?:either|both)\b|[()])");
    if(parsed.steps.size()>1 && !explicitGroup.match(spoken.toLower()).hasMatch()){
        QList<LocalProgramStep> rebuilt;
        for(int i=0;i<parsed.steps.size();){
            if(parsed.steps[i].kind!=u"condition"){rebuilt.append(parsed.steps[i++]);continue;}
            int j=i;bool hasOr=false;QStringList atoms;
            do {
                const auto expr=parsed.steps[j].fields.value(QStringLiteral("expr")).toString();
                hasOr=hasOr || expr.contains(QStringLiteral(" or "));atoms.append(expr);++j;
            } while(j<parsed.steps.size() && parsed.steps[j].kind==u"condition" && !conditionBreaks.contains(j));
            if(hasOr && j>i+1)rebuilt.append({QStringLiteral("condition"),{{QStringLiteral("expr"),atoms.join(QStringLiteral(" and "))}},{}});
            else for(int k=i;k<j;++k)rebuilt.append(parsed.steps[k]);
            i=j;
        }
        parsed.steps=std::move(rebuilt);
    }
    // Send only windows the native editor can apply. In particular a
    // spoken 505 ms boundary is not the 500/510 ms physics tick.
    for (const auto &st : parsed.steps) {
        if (st.kind != u"window") continue;
        const double from=st.fields.value(QStringLiteral("from_s")).toDouble();
        const double to=st.fields.value(QStringLiteral("to_s")).toDouble();
        if (from<0.) {
            problem = QStringLiteral("A run starts at 0. Nothing changed.");
            return {};
        }
        const double fromMs=std::round(from*1000.),toMs=std::round(to*1000.);
        if (!(fromMs<toMs) || std::fmod(fromMs,10.)!=0 || std::fmod(toMs,10.)!=0) {
            problem=QStringLiteral("Use two input times on the 10 ms clock, the first earlier. Nothing changed.");
            return {};
        }
    }
    // Later corrections of the same single-valued step win ("size 5 by 2 ... make it 6 by 2");
    // placements on different axes combine ("9 m ahead and 2.5 down").
    QList<LocalProgramStep> steps;
    int repeated = 0;
    for (auto s : parsed.steps) {
        if (s.kind == u"command" && s.command && !steps.isEmpty() && steps.last().kind == u"command" && steps.last().command &&
            SameCommand(*steps.last().command, *s.command)) { ++repeated; continue; }
        if (s.kind == u"box_place") {
            for (const auto &o : steps) {
                if (o.kind != u"box_place") continue;
                for (const char *axis : {"ahead_m", "left_m", "up_m"})
                    if (s.fields.value(QLatin1String(axis)).toDouble() == 0) s.fields.insert(QLatin1String(axis), o.fields.value(QLatin1String(axis)));
            }
        }
        if (s.kind != u"condition" && s.kind != u"command" && !s.kind.endsWith(QStringLiteral("_v1")))
            steps.erase(std::remove_if(steps.begin(), steps.end(), [&](const LocalProgramStep &o) { return o.kind == s.kind; }), steps.end());
        steps.append(s);
    }
    if (const auto order = LocalProgramOrderProblem(steps); !order.isEmpty()) { problem = order; return {}; }
    // A target change followed by a guard is already in execution order.
    // Moving the change behind the guard may install the guard on the old target.
    const bool targetThenGuard=steps.size()==2 && steps[0].command &&
        steps[0].command->action==LocalAction::SetTarget && (steps[1].kind==u"condition" || steps[1].kind==u"window");
    if(!targetThenGuard) std::stable_sort(steps.begin(), steps.end(), [](const LocalProgramStep &a, const LocalProgramStep &b) {
        return Rank(a.kind) < Rank(b.kind);
    });
    // A size said one dimension at a time needs its length and width.
    for (const auto &st : steps)
        if (st.kind == u"box_size" && (!st.fields.value(QLatin1String("length_m")).isDouble() || !st.fields.value(QLatin1String("width_m")).isDouble())) {
            problem = QStringLiteral("Say the box's length and width.");
            return {};
        }
    // One catalog command alone is not a program (ParseLocalIntent handles it).
    // "a box 5 m ahead": placing or sizing a box means the box target.
    static const auto boxWord = Rx(R"(\b(?:box|cube|cuboid)\b)");
    const bool boxStep = std::any_of(steps.begin(), steps.end(), [](const LocalProgramStep &st) { return st.kind == u"box_place" || st.kind == u"box_size"; });
    const bool targetStep = std::any_of(steps.begin(), steps.end(), [](const LocalProgramStep &st) { return st.kind == u"target"; });
    if (boxStep && !targetStep && boxWord.match(spoken.toLower()).hasMatch()) {
        steps.prepend({QStringLiteral("target"), QJsonObject{{"kind", "box"}}, {}});
        // A target change followed by a guard is already in execution order.
    // Moving the change behind the guard may install the guard on the old target.
    const bool targetThenGuard=steps.size()==2 && steps[0].command &&
        steps[0].command->action==LocalAction::SetTarget && (steps[1].kind==u"condition" || steps[1].kind==u"window");
    if(!targetThenGuard) std::stable_sort(steps.begin(), steps.end(), [](const LocalProgramStep &a, const LocalProgramStep &b) { return Rank(a.kind) < Rank(b.kind); });
    }
    // An explanation inside a compound request is about something ForeverTAS has: it shares a word with the command
    // catalog ("compare the splits and explain why I lose time in the corners" is not a feature question).
    if (steps.size() > 1) {
        static const QSet<QString> catalogWords = [] {
#ifdef FV_PARSE_MEMO
        const QtliteUncounted uncounted;
#endif
            QSet<QString> out;
            for (const QString &e : LocalExamples(QString(), 100000))
                for (const QString &w : e.toLower().split(QRegularExpression(QStringLiteral("[^a-z]+")), Qt::SkipEmptyParts))
                    if (w.size() >= 4) out.insert(w);
            return out;
        }();
        for (const auto &st : steps) {
            if (st.kind != u"command" || !st.command || (st.command->action != LocalAction::Explain && st.command->action != LocalAction::ExamplesAbout)) continue;
            bool known = false;
            for (const QString &w : st.command->argument.toLower().split(QRegularExpression(QStringLiteral("[^a-z]+")), Qt::SkipEmptyParts))
                known = known || (w.size() >= 4 && catalogWords.contains(w));
            if (!known) { problem = QStringLiteral("Ask about one feature on its own. Nothing changed."); return {}; }
        }
    }
    if (steps.size() == 1 && steps.first().kind == u"command") {
        // One command left once restatements and statements are taken out: that command.
        if (single && (repeated || parsed.dropped)) *single = steps.first().command;
        problem = QStringLiteral("A single command.");
        return {};
    }
    // All or nothing: commands cannot be checked before they run, so one
    // request holds at most one command that changes something. It runs in
    // the request's undo step; views and answers run only once it succeeded.
    int changing = 0;
    for (const auto &st : steps)
        if (st.kind == u"command" && st.command) {
            const auto effect = LocalActionEffect(st.command->action);
            if (effect != LocalEffect::Read && effect != LocalEffect::View) ++changing;
        }
    if (changing > 1) { problem = QStringLiteral("Say those changes one at a time. Nothing changed."); return {}; }
#ifdef FV_PARSE_MEMO
    if (steps.size() > fvoice::kMostSteps) {
        fvoice::StopWork();
        problem = QString::fromLatin1(fvoice::kTooMuchWork);
        return {};
    }
#endif
    return LocalProgram{steps};
}

QJsonObject ProgramStepJson(const LocalProgramStep &step) {
    QJsonObject o = step.fields;
    o.insert(QStringLiteral("step"), step.kind);
    return o;
}

}  // namespace forevertas::app
