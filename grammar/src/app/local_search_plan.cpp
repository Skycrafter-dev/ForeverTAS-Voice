
#include "app/local_search_plan.h"
#include "app/replay_event_reference.h"

#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <array>
#include <cmath>

namespace forevertas::app {
namespace {

QString Normalize(QStringView view) {
    QString text = view.toString().toLower();
    text.replace(u'’', u'\'');
    // A comma can be a decimal separator. Do not silently turn 0,005s
    // into 5s or 0,082 into 82. The sole grouped-integer slot is attempts.
    static const QRegularExpression groupedAttempts(QStringLiteral(
        R"(\b[1-9]\d{0,2}(?:,\d{3}){1,3}(?=\s+(?:iterations?|attempts?)\b))"));
    const auto integral = groupedAttempts.match(text);
    if (integral.hasMatch()) {
        auto digits = integral.captured();
        text.replace(integral.capturedStart(), integral.capturedLength(), digits.remove(u','));
    }
    static const QRegularExpression checkpointWords(QStringLiteral(R"(\bcheck point\b)"));
    static const QRegularExpression pickup(QStringLiteral(R"((?:pick-up|pick up))"));
    static const QRegularExpression bruteForce(QStringLiteral(R"((?:brute-force|brute force))"));
    static const QRegularExpression speedUnit(QStringLiteral(R"((?:km\s*/\s*h|kilomet(?:re|er)s per hour))"));
    static const QRegularExpression attachedUnit(QStringLiteral(R"((?<=\d)(?=(?:kph|seconds?|secs?|s|ms|meters?|metres?|m)(?:\W|$)))"));
    static const QRegularExpression punctuation(QStringLiteral(R"([.,?!;:](?!\d))"));
    static const QRegularExpression cpu(QStringLiteral(R"(\bc p u\b)"));
    text.replace(checkpointWords, QStringLiteral("checkpoint"));
    text.replace(pickup, QStringLiteral("pickup"));
    text.replace(bruteForce, QStringLiteral("bruteforce"));
    text.replace(speedUnit, QStringLiteral(" kph "));
    text.replace(attachedUnit, QStringLiteral(" "));
    text.replace(punctuation, QStringLiteral(" "));
    text.replace(cpu, QStringLiteral("cpu"));
    text.replace(u'+', QStringLiteral(" plus "));
    return text.simplified();
}

QRegularExpressionMatch Take(QString &source, const QRegularExpression &pattern) {
    const auto match = pattern.match(source);
    if (match.hasMatch()) source = source.mid(match.capturedEnd()).trimmed();
    return match;
}

const QRegularExpression &Checkpoint() {
    static const QRegularExpression pattern(QStringLiteral(
        R"(^(?:please )?(?:(?:put|move|set) (?:(?:the )?(?:race|replay|playhead)|me) (?:at|to)|(?:go|jump|seek) (?:to|at)|at) (?:the )?(?:(next) |(first|second|third|fourth) )?checkpoint(?: (?:number )?(\d{1,2}|one|two|three|four|five|six|seven|eight|nine|ten))?(?: (?:pickup )?time)?(?:\b|$))"));
    return pattern;
}

std::optional<PlanCheckpoint> CheckpointValue(const QRegularExpressionMatch &m, bool allowTimeAdjunct=false) {
    if (!m.hasMatch()) return std::nullopt;
    const auto clause = m.captured();
    // A temporal phrase may qualify a fully specified search plan, but
    // "at checkpoint" by itself doesn't establish a timeline command.
    if ((clause.startsWith(QLatin1String("at ")) || clause.startsWith(QLatin1String("please at "))) &&
        (!allowTimeAdjunct || !clause.endsWith(QLatin1String(" time")))) return std::nullopt;
    const auto modifier = m.captured(1), ordinal = m.captured(2), n = m.captured(3);
    if ((!modifier.isEmpty() || !ordinal.isEmpty()) && !n.isEmpty()) return std::nullopt;
    if (!modifier.isEmpty()) return PlanCheckpoint{PlanCheckpointKind::Next, 0};
    static const QStringList words{QStringLiteral("zero"), QStringLiteral("one"),
        QStringLiteral("two"), QStringLiteral("three"), QStringLiteral("four"),
        QStringLiteral("five"), QStringLiteral("six"), QStringLiteral("seven"),
        QStringLiteral("eight"), QStringLiteral("nine"), QStringLiteral("ten")};
    static const QStringList ordinals{QStringLiteral("first"), QStringLiteral("second"),
        QStringLiteral("third"), QStringLiteral("fourth")};
    if (!ordinal.isEmpty())
        return PlanCheckpoint{PlanCheckpointKind::Ordinal, static_cast<int>(ordinals.indexOf(ordinal)) + 1};
    if (n.isEmpty()) return PlanCheckpoint{};
    bool okay = false;
    const auto numeric = n.toInt(&okay);
    const auto value = okay ? numeric : static_cast<int>(words.indexOf(n));
    if (value <= 0 || value > 99) return std::nullopt;
    return PlanCheckpoint{PlanCheckpointKind::Number, value};
}

const QRegularExpression &WindowStart() {
    static const QRegularExpression pattern(QStringLiteral(
        R"(^(?:(?:and|then|and then) )?(?:(?:make|set|limit|restrict|keep) (?:the )?(?:(?:input )?(?:modifications|mutations)|(?:mutation|modification|input modification) window)|(?:modify|change) (?:the |my )?inputs|let (?:the |my )?(?:input )?passes (?:change|modify) inputs|use (?:an? |the |my )?(?:input |pass )window) (?:from|to|between)(?: |$))"));
    return pattern;
}

bool UnsafeOrUnknown(const QString &source) {
    static const QRegularExpression forbidden(QStringLiteral(
        R"(\b(?:no|not|never|cancel|abort|except|unless|without|instead|don't|stop|neither|nor|wait|hold on|forget (?:it|that)|do nothing|i meant|scratch that|changed my mind)\b|\[unk\])"));
    return forbidden.match(source).hasMatch();
}

std::optional<int> SmallNumber(QStringView v) {
    static const std::array<const char *, 20> units{"zero","one","two","three","four","five",
        "six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen",
        "sixteen","seventeen","eighteen","nineteen"};
    for (int i=0; i<static_cast<int>(units.size()); ++i)
        if (v == QLatin1String(units[i])) return i;
    return std::nullopt;
}

std::optional<double> Number(QStringView field) {
    auto text = field.toString().simplified();
    static const QRegularExpression spokenHyphen(QStringLiteral(R"((?<=[a-z])-(?=[a-z]))"));
    if (text.contains(u'-')) text.replace(spokenHyphen, QStringLiteral(" "));
    if (text.contains(u',')) return std::nullopt;
    bool okay = false;
    const double numeric = text.toDouble(&okay);
    if (okay && std::isfinite(numeric)) return numeric;
    if (text == QLatin1String("half") || text == QLatin1String("half a")) return 0.5;
    const auto parts = text.split(u' ');
    if (parts.size() > 5 || parts.empty()) return std::nullopt;
    const int dot = static_cast<int>(parts.indexOf(QStringLiteral("point")));
    int limit = dot < 0 ? static_cast<int>(parts.size()) : dot;
    double sum = 0;
    int cursor = 0;
    if (limit > 1 && (parts[1] == "hundred" || parts[1] == "thousand")) {
        const auto digit = SmallNumber(parts[0]);
        if (!digit || *digit < 1 || *digit > 9) return std::nullopt;
        sum = *digit * (parts[1] == "hundred" ? 100 : 1000);
        cursor = 2;
        if (cursor < limit && parts[cursor] == "and" && ++cursor == limit) return std::nullopt;
    }
    static const std::array<const char *, 8> tens{"twenty","thirty","forty","fifty",
        "sixty","seventy","eighty","ninety"};
    if (cursor < limit) {
        const auto unit = SmallNumber(parts[cursor]);
        if (unit) { sum += *unit; ++cursor; }
        else {
            const auto term = parts[cursor];
            int i = 0;
            while (i < static_cast<int>(tens.size()) && term != QLatin1String(tens[i])) ++i;
            if (i == static_cast<int>(tens.size())) return std::nullopt;
            sum += 20 + i * 10; ++cursor;
            if (cursor < limit) {
                const auto ones = SmallNumber(parts[cursor]);
                if (!ones || *ones > 9 || *ones == 0) return std::nullopt;
                sum += *ones; ++cursor;
            }
        }
    }
    if (cursor != limit || (!limit && dot < 0)) return std::nullopt;
    if (dot >= 0) {
        if (static_cast<qsizetype>(dot+1) >= parts.size()) return std::nullopt;
        double scale = 0.1;
        for (auto i = dot + 1; i < parts.size(); ++i, scale *= 0.1) {
            const auto digit = SmallNumber(parts[i]);
            if (!digit || *digit > 9) return std::nullopt;
            sum += *digit * scale;
        }
    }
    return sum;
}

const QRegularExpression &WindowRange() {
    // Capture the entire end reference, even if it is unsupported by this
    // plan. The independent reading must not hide a different endpoint
    // behind the old partial match of "checkpoint" in "checkpoint two".
    static const QString checkpoint=QStringLiteral(
        R"((?:(?:same )?(?:(?:(?:next|previous|last|first|second|third|fourth) )?checkpoint(?: (?:number )?(?:\d{1,3}|one|two|three|four|five|six|seven|eight|nine|ten))?(?: pickup)?|(?:(?:next|previous|last|first|second|third|fourth) )?pickup)|cp ?\d{1,3}|finish)(?: time)?)");
    static const QString clock=QStringLiteral(
        R"((?:\d{1,8}(?:\.\d{1,3})?|\.\d{1,3}|(?:(?:zero|one|two|three|four|five|six|seven|eight|nine|ten|half|point|hundred|thousand|twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety) ){0,4}(?:zero|one|two|three|four|five|six|seven|eight|nine|ten|half|hundred|thousand|twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety)) (?:milliseconds?|ms|seconds?|secs?|s))");
    static const QRegularExpression pattern(QStringLiteral(
        R"(^(.{1,40}?) (milliseconds?|ms|seconds?|secs?|s) (?:to|and|until|through|up to) ((?:the |that )?(?:)")
        +checkpoint+u'|'+clock+QStringLiteral(R"())(?:\b|$))"));
    return pattern;
}

bool WindowEndMatches(const QRegularExpressionMatch &range, const PlanCheckpoint &selected) {
    auto endpoint=range.captured(3);
    if (endpoint.startsWith(QLatin1String("the "))) endpoint=endpoint.mid(4);
    else if (endpoint.startsWith(QLatin1String("that "))) endpoint=endpoint.mid(5);
    const bool same=endpoint.startsWith(QLatin1String("same "));
    if (same) endpoint=endpoint.mid(5);
    if (endpoint.endsWith(QLatin1String(" time"))) endpoint.chop(5);
    if (endpoint==QLatin1String("checkpoint") || endpoint==QLatin1String("checkpoint pickup") ||
        endpoint==QLatin1String("pickup")) return true; // resolved from this plan's seek, never a new lookup
    if (endpoint==QLatin1String("next checkpoint") || endpoint==QLatin1String("next pickup"))
        return same && selected.kind==PlanCheckpointKind::Next;
    if (endpoint.startsWith(QLatin1String("cp"))) {
        bool ok=false;
        const auto n=endpoint.mid(2).trimmed().toInt(&ok);
        return ok && selected.kind==PlanCheckpointKind::Number && selected.number==n;
    }
    if (endpoint.endsWith(QLatin1String(" pickup"))) {
        endpoint.chop(7);
        if (!endpoint.contains(QLatin1String("checkpoint"))) endpoint+=QStringLiteral(" checkpoint");
    }
    // Reuse the seek's typed reference and require the whole explicit
    // endpoint. Ordinal "second pickup" is not necessarily numbered CP2.
    const auto probe=QStringLiteral("go to ")+endpoint;
    const auto match=Checkpoint().match(probe);
    const auto end=CheckpointValue(match);
    return end && match.capturedLength()==probe.size() && *end==selected;
}

bool WindowEndHasQualifier(const QString &tail) {
    static const QRegularExpression altered(QStringLiteral(R"(^\s*(?:plus|minus|before|after|or|offset)\b)"));
    return altered.match(tail).hasMatch();
}

const QRegularExpression &MaximumSpeed() {
    static const QRegularExpression pattern(QStringLiteral(
        R"(^(?:(?:and|then|and then) )?(?:bruteforce (?:for )?(?:maximum|max|top) speed|(?:use|run) (?:basic )?bruteforce (?:for|to find) (?:maximum|max|top) speed|maximize (?:the )?speed (?:with|using) (?:basic )?bruteforce|(?:look|search|aim) for (?:the )?(?:maximum|max|top) speed (?:with|using) (?:basic )?bruteforce|maximize (?:the )?speed)(?:\b|$))"));
    return pattern;
}

const QString &PlanCpu() {
    static const QString device=QStringLiteral(R"((?:the )?(?:optimi[sz]ed (?:local )?cpu|local optimi[sz]ed cpu|(?:local )?cpu optimi[sz]ed)(?: (?:backend|engine))?)");
    return device;
}

const QString &PlanLaunchVerb() {
    static const QString launch=QStringLiteral(R"((?:start|launch|run) (?:(?:the )?(?:search|(?:basic )?bruteforce)))");
    return launch;
}

const QString &PlanYLead() {
    static const QString lead=QStringLiteral(R"((?:(?:though|and|but|then|with) )?(?:(?:add|set|require) (?:a |the )?|only accept (?:runs|attempts) where )?(?:world |(?:the )?car )?(?:y|why))");
    return lead;
}

const QRegularExpression &OptimizedStart() {
    static const QRegularExpression pattern(QStringLiteral(
        R"(^(?:(?:and|then|and then) )?(?:(?:start|launch|run) (?:(?:the )?(?:search|(?:basic )?bruteforce) )?(?:on|using|with) )")
        +PlanCpu()+QStringLiteral(R"(|(?:on|using|with|use) )")
        +PlanCpu()+QStringLiteral(R"((?: and then| and| then)? )")+PlanLaunchVerb()+QStringLiteral(R"()(?:\b|$))"));
    return pattern;
}

const QRegularExpression &MinimumWorldY() {
    // A launch head closes the number, even if its device is wrong.
    // Device validation remains the next full clause, so errors never
    // turn a supported minimum into an alternate interpretation.
    static const QRegularExpression pattern(u'^'+PlanYLead()+QStringLiteral(
        R"( (?:(?:condition )?(?:to be |is )?(?:at least|>=)|minimum of) (.{1,36}?)(?: (?:metres?|meters?|m))?(?= (?:(?:and|then|and then) )?(?:start|launch|run) | )")
        +OptimizedStart().pattern().mid(1)+QStringLiteral(R"(|$))"));
    return pattern;
}

const QRegularExpression &WorldYClause() {
    static const QRegularExpression pattern(u'^'+PlanYLead()+QStringLiteral(R"(\b)"));
    return pattern;
}

std::optional<int> WindowStartMilliseconds(const QRegularExpressionMatch &times) {
    const auto start = Number(times.captured(1));
    const auto unit = times.captured(2);
    const double ms = start.value_or(-1) * ((unit == "ms" || unit.startsWith("millisecond")) ? 1 : 1000);
    if (ms < 0 || ms > 600000 || std::abs(ms / 10 - std::round(ms / 10)) > 1e-8)
        return std::nullopt;
    return static_cast<int>(std::llround(ms));
}

// Free recognition is the independent witness, not a second closed grammar.
// If another clause is garbled, an explicitly closed value still vetoes a
// different executable value. Unknown words alone are not new instructions.
QRegularExpression AtWordBoundary(const QRegularExpression &anchored) {
    return QRegularExpression(QStringLiteral(R"(\b)") + anchored.pattern().mid(1));
}

std::optional<double> EdgeNumber(QStringView phrase, bool fromStart) {
    const auto words = phrase.toString().simplified().split(u' ', Qt::SkipEmptyParts);
    const auto maximum = std::min<qsizetype>(5, words.size());
    for (auto size = maximum; size > 0; --size) {
        const auto start = fromStart ? 0 : words.size() - size;
        // Don't interpret the recognizable tail of a malformed quantity
        // ("twenty two hundred" -> "two hundred") as independent evidence.
        const auto adjacent = fromStart ? size : start - 1;
        if (adjacent >= 0 && adjacent < words.size()) {
            const auto term = words[adjacent];
            if (Number(term) || term == "point" || term == "hundred" || term == "thousand")
                continue;
        }
        if (const auto value = Number(words.mid(start, size).join(u' ')); value) return value;
    }
    return {};
}

std::optional<PlanCheckpoint> ClosedReference(QString remaining, bool allowTimeAdjunct) {
    if (UnsafeOrUnknown(remaining)) return std::nullopt;
    const auto checkpoint=CheckpointValue(Take(remaining,Checkpoint()),allowTimeAdjunct);
    return checkpoint && WindowStart().match(remaining).hasMatch()?checkpoint:std::nullopt;
}

bool ExplicitWitnessConflict(const LocalSearchPlan &selected, const QString &heard,
                             qsizetype engineStart, qsizetype engineEnd) {
    const auto beforeEngine = heard.left(engineStart).trimmed();
    const auto checkpoint = CheckpointValue(Checkpoint().match(beforeEngine),true);
    // The free recognizer must preserve a named occurrence, number or
    // direction. A missing qualifier is not permission to pick one.
    if (selected.checkpoint.kind!=PlanCheckpointKind::Only) {
        const auto closed=ClosedReference(beforeEngine,true);
        if (!closed || *closed!=selected.checkpoint) return true;
    } else if (checkpoint && *checkpoint!=selected.checkpoint) return true;

    static const auto window = AtWordBoundary(WindowStart());
    static const QRegularExpression differentAnchor(QStringLiteral(
        R"(\b(?:previous|last|before|after|earlier|later|rewind|back|finish|plus|minus)\b)"));
    static const QRegularExpression differentStrategyOrTarget(QStringLiteral(
        R"(\b(?:evolutionary search|genetic (?:search|algorithm)|beam search|random search|tree search|annealing|distance (?:to|remaining|travelled|traveled)|(?:horizontal|lateral|vertical) (?:speed|velocity)|(?:maximum|maximize|top) acceleration|(?:box|point|stunt|pose) target|(?:finish|lap) time|(?:shortest|fastest) time)\b)"));
    static const QRegularExpression differentScope(QStringLiteral(
        R"(\b(?:(?:only|just) (?:the |my )?(?:brake|steering|gas|acceleration|accelerate|throttle)(?: inputs?)?|(?:modify|change|edit) (?:the |my )?(?:brake|steering|gas|acceleration|accelerate|throttle) inputs?|(?:the |my )?(?:selected|highlighted|first|second|third|last|disabled) (?:enabled )?(?:pass(?:es)?|modifiers?)|(?:pass(?:es)?|modifiers?) (?:number )?[0-9]+|(?:including|include) (?:the )?disabled (?:ones|passes|modifiers)|(?:enable|disable|skip|ignore) (?:the |all |any )?(?:pass(?:es)?|modifiers?))\b)"));
    static const QRegularExpression differentCondition(QStringLiteral(
        R"(\b(?:local (?:y|why|x|z)|(?:x|z) (?:is )?(?:condition|above|below|under|over|at least|at most|less than|greater than)|(?:y|why) (?:condition )?(?:to be |is )?(?:above|below|over|under|higher than|lower than|more than|exactly|equals?))\b|\b(?:x|z) *(?:[<>=]=?)|\b(?:y|why) *(?:<=?|>(?!=)|==?|!=|≤|≠))"));
    bool foundWindow=false;
    for (auto matches = window.globalMatch(beforeEngine); matches.hasNext();) {
        const auto clause = matches.next();
        if (!foundWindow && differentAnchor.match(beforeEngine.left(clause.capturedStart())).hasMatch()) return true;
        foundWindow=true;
        const auto windowText=beforeEngine.mid(clause.capturedEnd());
        const auto range=WindowRange().match(windowText);
        if (!range.hasMatch()) continue;
        if (!WindowEndMatches(range,selected.checkpoint) || WindowEndHasQualifier(windowText.mid(range.capturedEnd()))) return true;
        if (Number(range.captured(1)) && WindowStartMilliseconds(range)!=selected.modificationStartMs) return true;
    }
    if (differentStrategyOrTarget.match(beforeEngine).hasMatch() || differentScope.match(beforeEngine).hasMatch() ||
        differentCondition.match(beforeEngine).hasMatch()) return true;

    // Keep the entire field up to "start/launch"; "eighty to start" is an
    // observed free-ASR homophone for "eighty two", not a closed "eighty".
    static const auto minimum = AtWordBoundary(MinimumWorldY());
    for (auto matches = minimum.globalMatch(heard); matches.hasNext();) {
        const auto clause = matches.next();
        if (clause.capturedStart() >= engineStart) break;
        if (const auto y = Number(clause.captured(1)); y && y != selected.minimumWorldY) return true;
    }

    static const QRegularExpression alertIntro(QStringLiteral(R"(\b(?:notify(?: me)?|ping(?: me)?|alert me|tell me)\b)"));
    const auto alert = alertIntro.match(heard, engineEnd);
    static const QRegularExpression anotherDevice(QStringLiteral(
        R"(\b(?:network (?:machines|computers|workers)|distributed|cluster|another (?:backend|engine|computer)|(?:cores|workers|threads))\b)"));
    const auto launchTail=alert.hasMatch()?heard.mid(engineEnd,alert.capturedStart()-engineEnd):heard.mid(engineEnd);
    if (anotherDevice.match(launchTail).hasMatch()) return true;
    if (!alert.hasMatch()) return false;
    const auto watch = heard.mid(alert.capturedEnd()).trimmed();
    static const QRegularExpression differentWatchUnit(QStringLiteral(
        R"(\b(?:percent|percentage|milliseconds?|seconds?|secs?|minutes?|mins?|hours?)\b|%)"));
    if (differentWatchUnit.match(watch).hasMatch()) return true;
    static const QRegularExpression absoluteSpeed(QStringLiteral(
        R"(\b(?:if|when|once) it (?:gets|reaches|hits|finds) (?:a speed of )?(.{1,30}?) (?:kph|kmh)(?= or\b|$))"));
    for (auto matches=absoluteSpeed.globalMatch(watch); matches.hasNext();) {
        if (Number(matches.next().captured(1))) return true;
    }
    // The fallback may tolerate garbling elsewhere, but a closed trigger
    // policy must agree too. A one-shot OR watch cannot represent AND,
    // "whichever comes last", or a deadline *before* a threshold.
    static const QRegularExpression incompatibleWatch(QStringLiteral(
        R"(\b(?:and (?:then )?(?:only )?(?:at|if|when|once|after)|or only (?:at|if|when|once|after)|(?:if|when|once) both|whichever (?:comes|happens) last)\b|^before\b|\b(?:kph|kmh|base|baseline|iterations?|attempts?) (?:speed )?and (?=\d|one\b|two\b|three\b|four\b|five\b|six\b|seven\b|eight\b|nine\b))"));
    if (incompatibleWatch.match(watch).hasMatch()) return true;
    static const QRegularExpression gain(QStringLiteral(
        R"(\bbase(?:line)? (?:by |plus )?(.{1,30}?) (?:kph|kmh)\b)"));
    for (auto matches = gain.globalMatch(watch); matches.hasNext();) {
        const auto clause = matches.next();
        if (const auto speed = Number(clause.captured(1));
            speed && std::abs(*speed - selected.improvementKph) > 1e-10) return true;
    }

    // Accept a closed quantity just before a speed unit followed by
    // "above base" regardless of what leads the trigger (including a
    // bare second OR leg). A malformed number is not agreement or veto.
    static const QRegularExpression gainBeforeBase(QStringLiteral(
        R"(\b(?:kph|kmh) (?:above|over|faster than|better than) (?:the )?base(?:line)?\b)"));
    for (auto matches = gainBeforeBase.globalMatch(watch); matches.hasNext();) {
        const auto clause = matches.next();
        if (const auto speed = EdgeNumber(QStringView(watch).left(clause.capturedStart()), false);
            speed && std::abs(*speed - selected.improvementKph) > 1e-10) return true;
    }

    static const QRegularExpression counted(QStringLiteral(R"(\b(?:iterations?|attempts?)\b)"));
    static const QRegularExpression after(QStringLiteral(R"(\bor (?:after|(?:when|once) it (?:reaches|completes))\b)"));
    const auto differs = [&](const std::optional<double> &value) {
        return value && *value != static_cast<double>(selected.attemptsLimit);
    };
    for (auto matches = counted.globalMatch(watch); matches.hasNext();) {
        const auto clause = matches.next();
        if (differs(EdgeNumber(QStringView(watch).left(clause.capturedStart()), false))) return true;
    }
    for (auto matches = after.globalMatch(watch); matches.hasNext();) {
        const auto clause = matches.next();
        if (differs(EdgeNumber(QStringView(watch).mid(clause.capturedEnd()), true))) return true;
    }
    return false;
}

PlanParseResult Bad(QString why, PlanParseState state=PlanParseState::Invalid) {
    return {state, std::nullopt, std::move(why)};
}

}  // namespace

std::optional<qint64> ResolveLocalPlanCheckpoint(const PlanCheckpoint &checkpoint,
                                                const ReplayEventSnapshot &run) {
    ReplayEventKind kind;
    switch (checkpoint.kind) {
    case PlanCheckpointKind::Only: kind=ReplayEventKind::Only; break;
    case PlanCheckpointKind::Next: kind=ReplayEventKind::Next; break;
    case PlanCheckpointKind::Number: kind=ReplayEventKind::Number; break;
    case PlanCheckpointKind::Ordinal: kind=ReplayEventKind::Ordinal; break;
    default: return std::nullopt;
    }
    const auto resolved=ResolveReplayEvent({kind,checkpoint.number,0},run);
    return resolved.status==ReplayEventStatus::Unique ? resolved.timeMs : std::nullopt;
}

bool ConfirmLocalSearchSpeech(QStringView constrained, QStringView independent) {
    const auto parsed = ParseLocalSearchPlan(constrained);
    if (!parsed.plan || independent.isEmpty() || independent.size() > 900) return false;
    auto heard = Normalize(independent);
    static const QRegularExpression cpuSound(QStringLiteral(
        R"(\b(?:cp (?:u|you)|c p (?:u|you)|see (?:p|pee) (?:u|you))\b)"));
    heard.replace(cpuSound, QStringLiteral("cpu"));
    // This spelling equivalence applies only to the independent acoustic
    // witness, immediately before an explicitly heard CPU. It cannot turn
    // GPU, Reference, or an unspecified device into Optimized CPU.
    static const QRegularExpression optimizedSound(QStringLiteral(
        R"(\boptimi[sz]ed?(?= (?:local )?cpu\b))"));
    heard.replace(optimizedSound, QStringLiteral("optimized"));
    static const QRegularExpression incompatible(QStringLiteral(
        R"(\b(?:gpu|g p (?:u|you)|gp (?:u|you)|gee (?:p|pee) (?:u|you)|graphics(?: card)?|video card|cuda|hip|reference|remote|other computers|miles per hour|mph|meters per second|metres per second|feet|export|upload|delete|less than|at most|above only|minutes?|minimum speed|tree search|adaptive escalation|and after|or before|minus|wait|hold on|scratch that|changed my mind)\b)"));
    static const QRegularExpression engine=AtWordBoundary(OptimizedStart());
    const auto namedDevice = engine.match(heard);
    if (UnsafeOrUnknown(heard) || incompatible.match(heard).hasMatch() || !namedDevice.hasMatch()) return false;
    const auto independentPlan = ParseLocalSearchPlan(heard);
    if (independentPlan.plan) {
        const auto &a = *parsed.plan, &b = *independentPlan.plan;
        if (a.checkpoint != b.checkpoint || a.modificationStartMs != b.modificationStartMs ||
            a.minimumWorldY != b.minimumWorldY || std::abs(a.improvementKph-b.improvementKph) > 1e-10 ||
            a.attemptsLimit != b.attemptsLimit) return false;
    } else if (parsed.strategyOnlyInLaunch && !namedDevice.captured().contains(QLatin1String("bruteforce"))) {
        // A garbled reading must corroborate the launch strategy in its
        // engine clause, not merely contain “bruteforce” elsewhere.
        return false;
    }
    return !ExplicitWitnessConflict(*parsed.plan, heard, namedDevice.capturedStart(), namedDevice.capturedEnd());
}

QStringList LocalSearchVoiceFragments() {
    // Phrase hints cover the typed slots and their boundary words, rather
    // than a rehearsed command. Keep negation, repairs and unknown audio.
    return QStringLiteral(
        "put the race at the checkpoint time|set the race to the checkpoint|move the replay to the checkpoint|"
        "jump to checkpoint|go to checkpoint one|go to next checkpoint|the checkpoint pick up time|"
        "to the checkpoint pickup time|make the input modifications from|set the mutation window from|"
        "limit mutations from|restrict the input modifications from|zero point five seconds|"
        "half a second|one second|seconds|milliseconds|after iterations|after attempts|"
        "and brute force for maximum speed|use basic brute force for top speed|maximize speed using brute force|"
        "though add why condition to be at least|with world why at least|"
        "start the search on optimized c p u|launch search using local optimized c p u|"
        "start basic brute force on optimized c p u|run basic brute force on optimized c p u|maximize speed with y at least|"
        "then start the search using local optimized c p u|"
        "notify me with a ping if it gets|ping me when it reaches|alert me when it gets|"
        "base plus|baseline plus|by two kilometers per hour speed|kilometers per hour|"
        "base plus two kilometers per hour|or after|or after attempts|or after iterations|"
        "first|second|third|fourth|checkpoint number|next|and then|then|and|or|through|until|"
        "do not start the search|no cancel it|no wait|do not|not|except|unless|without|instead|don't|stop|no|cancel|"
        // Acoustic competitors, *not* executable language.
        "start the search on optimized g p u|optimized g p u|start search on the gpu|"
        "launch search using reference c p u|reference c p u|start the search on reference c p u|"
        "start the search using remote|on other computers|use the graphics card|g p u|gpu|cuda|hip|reference|remote|"
        "at most|less than|below|under|more than|minimum speed|tree search|adaptive escalation|"
        "miles per hour|meters per second|and after|stop after|finish time|leave it paused|abort|never mind|forget it|hold on|scratch that|"
        "zero|one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|"
        "fifteen|sixteen|seventeen|eighteen|nineteen|twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety|"
        "hundred|thousand|point|at least|maximum|five thousand iterations|fifty attempts|eighty two|[unk]"
    ).split(u'|');
}

std::optional<PlanCheckpoint> ClosedPlanCheckpointPrefix(QStringView text) {
    if (text.size() > 620) return std::nullopt;
    // A temporal adjunct doesn't ask to move the replay on its own.
    // Preview only a closed imperative; the full staged request may bind
    // either spelling after the rest of the plan has been specified.
    return ClosedReference(Normalize(text),false);
}

std::optional<LocalSearchPrefix> ClosedLocalSearchPrefix(QStringView text) {
    if (text.isEmpty() || text.size() > 620) return std::nullopt;
    auto rest = Normalize(text);
    static const QRegularExpression competing(QStringLiteral(
        R"(\b(?:gpu|g p u|reference|remote|cuda|hip|at most|less than|miles per hour|mph|and after|scratch that|changed my mind|wait|hold on)\b)"));
    if (UnsafeOrUnknown(rest) || competing.match(rest).hasMatch()) return std::nullopt;
    const auto checkpoint = CheckpointValue(Take(rest, Checkpoint()));
    if (!checkpoint || !Take(rest, WindowStart()).hasMatch()) return std::nullopt;
    LocalSearchPrefix result;
    result.checkpoint = *checkpoint;

    const auto range = Take(rest, WindowRange());
    // "… to the checkpoint [two]" is not the same range. Wait until
    // we hear terms of the strategy, not just silence or a guessed "and".
    static const QRegularExpression speedIntro(QStringLiteral(
        R"(^(?:(?:and|then|and then) )?(?:(?:use|run) (?:basic )?bruteforce|bruteforce|maximize (?:the )?speed|(?:look|search|aim) for (?:the )?(?:maximum|max|top) speed)(?:\b|$))"));
    if (!range.hasMatch() || !WindowEndMatches(range,*checkpoint) || !speedIntro.match(rest).hasMatch()) return result;
    result.modificationStartMs = WindowStartMilliseconds(range);
    if (!result.modificationStartMs) return result;
    const auto objective = Take(rest, MaximumSpeed());
    if (!objective.hasMatch()) return result;

    static const QRegularExpression startIntro(QStringLiteral(
        R"(^(?:(?:and|then|and then) )?(?:start|launch|run) (?:the )?(?:search|(?:basic )?bruteforce|on|using|with)(?:\b|$))"));
    const auto beginsLaunch=[&rest] {
        return startIntro.match(rest).hasMatch() || OptimizedStart().match(rest).hasMatch();
    };
    static const QRegularExpression pingIntro(QStringLiteral(
        R"(^(?:(?:and|then|and then) )?(?:notify me|ping me|alert me|tell me)(?:\b|$))"));
    if (!WorldYClause().match(rest).hasMatch() && !beginsLaunch()) return result;
    const bool namedInGoal = objective.captured().contains(QLatin1String("bruteforce"));
    result.maximumSpeed = namedInGoal;
    std::optional<double> statedY;
    const auto y = Take(rest, MinimumWorldY());
    if (y.hasMatch() && beginsLaunch()) {
        const auto min = Number(y.captured(1));
        if (!min || std::abs(*min) > 10000) return result;
        statedY = min;
    }
    else if (WorldYClause().match(rest).hasMatch()) return result;
    const auto launch = Take(rest, OptimizedStart());
    const bool namedInLaunch = launch.hasMatch() && launch.captured().contains(QLatin1String("bruteforce"));
    result.maximumSpeed = namedInGoal || namedInLaunch;
    if (result.maximumSpeed) result.minimumWorldY = statedY;
    result.optimizedCpu = result.maximumSpeed && launch.hasMatch() && pingIntro.match(rest).hasMatch();
    return result;
}

PlanParseResult ParseLocalSearchPlan(QStringView text, bool inspectMissingStrategy) {
    // Normalization does not manufacture "checkpoint". Avoid the plan
    // normalizer entirely on ordinary unrelated commands.
    const auto raw = text.toString();
    if (!raw.contains(QLatin1String("checkpoint"), Qt::CaseInsensitive) &&
        !raw.contains(QLatin1String("check point"), Qt::CaseInsensitive)) return {};
    auto remaining = Normalize(raw);
    // "Search for max speed ... on optimized CPU" is an explicit
    // imperative with a joined launch. "Max speed ... optimized CPU"
    // without the verb is not. Keep this to the no-switch route.
    const bool hasNotification=remaining.contains(QLatin1String("ping")) ||
        remaining.contains(QLatin1String("notify")) || remaining.contains(QLatin1String("tell me")) ||
        remaining.contains(QLatin1String("alert me"));
    const bool mayBeJoined=inspectMissingStrategy && remaining.contains(QLatin1String("search for ")) &&
        remaining.contains(QLatin1String("speed")) && hasNotification;
    const bool mayHaveBadDevice=inspectMissingStrategy && hasNotification &&
        remaining.contains(QLatin1String("maximize")) && remaining.contains(QLatin1String("start"));
    // Keep ordinary short checkpoint queries on their existing narrow paths.
    if (!remaining.contains(QStringLiteral("checkpoint")) ||
        (!remaining.contains(QStringLiteral("mutations")) &&
         !remaining.contains(QStringLiteral("modifications")) &&
         !remaining.contains(QStringLiteral(" window")) &&
         // Avoid treating an ordinary checkpoint-bound pass edit as a plan.
         !((mayBeJoined || mayHaveBadDevice || remaining.contains(QStringLiteral("bruteforce")) ||
            (remaining.contains(QStringLiteral("maximize")) &&
             remaining.contains(QStringLiteral("start")) && remaining.contains(QStringLiteral("cpu")) &&
             (remaining.contains(QStringLiteral("ping")) || remaining.contains(QStringLiteral("notify")) ||
              remaining.contains(QStringLiteral("alert me")) || remaining.contains(QStringLiteral("tell me"))))) &&
           (remaining.contains(QStringLiteral("modify inputs")) ||
            remaining.contains(QStringLiteral("change inputs")))))) return {};
    // A box target is a setup program ("..., window 1.6 to 9.3, before checkpoint 4" is its condition), never a plan.
    static const QRegularExpression box(QStringLiteral(R"(\bbox(?:es)?\b)"));
    if (box.match(remaining).hasMatch()) return {};
    if (remaining.size() > 620 || UnsafeOrUnknown(remaining))
        return Bad(QStringLiteral("Command cancelled or has an unsupported qualifier."));
    LocalSearchPlan plan;
    const bool explicitStrategy = remaining.contains(QLatin1String("bruteforce"));
    // A setup can hold a checkpoint condition ("window 3 to 5 seconds, only when after checkpoint 2") or a
    // checkpoint seek. Without a search goal, a device, a launch or an alert it is no plan: the program grammar
    // reads it.
    static const QRegularExpression searchWords(QStringLiteral(
        R"(\b(?:bruteforce|(?:max|maximum|top|highest|fastest) speed|maximi[sz]e|minimi[sz]e|optimi[sz]ed|cpu|gpu|start|launch|run|search(?:es|ing)?|ping|notify|alert|tell me)\b)"));
    const bool searches = searchWords.match(remaining).hasMatch();
    const auto checkpoint = CheckpointValue(Take(remaining, Checkpoint()),explicitStrategy);
    if (!checkpoint) return searches ? Bad(QStringLiteral("Name a checkpoint to use for this plan.")) : PlanParseResult{};
    plan.checkpoint = *checkpoint;
    if (!Take(remaining, WindowStart()).hasMatch())
        return !searches ? PlanParseResult{} : Bad(QStringLiteral("Specify where to start changing inputs."), PlanParseState::Incomplete);
    const auto times = Take(remaining, WindowRange());
    if (!times.hasMatch() || !WindowEndMatches(times,*checkpoint) || WindowEndHasQualifier(remaining))
        return Bad(QStringLiteral("Use a start time and end the changes at that checkpoint."), PlanParseState::Incomplete);
    const auto ms = WindowStartMilliseconds(times);
    if (!ms) return Bad(QStringLiteral("Use a start time aligned to 10 ms."));
    plan.modificationStartMs = *ms;

    static const QRegularExpression joinedGoal(QStringLiteral(
        R"(^(?:(?:and|then|and then) )?search for (?:the )?(?:maximum|max|top) speed(?:\b|$))"));
    auto objective = Take(remaining, MaximumSpeed());
    const bool joined = !objective.hasMatch() && mayBeJoined && (objective=Take(remaining,joinedGoal)).hasMatch();
    if (!objective.hasMatch())
        return Bad(QStringLiteral("This plan supports Basic bruteforce for maximum speed."), PlanParseState::Incomplete);

    static const QRegularExpression joinedDevice(QStringLiteral(R"(^(?:on|using|with) )")
        +PlanCpu()+QStringLiteral(R"((?:\b|$))"));
    static const QRegularExpression joinedMinimum(u'^'+PlanYLead()+QStringLiteral(
        R"( (?:(?:condition )?(?:to be |is )?(?:at least|>=)|minimum of) (.{1,36}?)(?: (?:metres?|meters?|m))?(?= )")
        +joinedDevice.pattern().mid(1)+u')');
    const auto condition = Take(remaining, joined ? joinedMinimum : MinimumWorldY());
    if (condition.hasMatch()) {
        auto minimum = Number(condition.captured(1));
        if (!minimum || std::abs(*minimum) > 10000)
            return Bad(QStringLiteral("Use a numeric world Y minimum in metres."));
        plan.minimumWorldY = *minimum;
    } else {
        if (WorldYClause().match(remaining).hasMatch())
            return Bad(QStringLiteral("Use a world Y minimum: Y at least a number in metres."));
    }

    const auto launch = Take(remaining, joined ? joinedDevice : OptimizedStart());
    if (!launch.hasMatch())
        return Bad(QStringLiteral("Name the local optimized CPU as the search device."), PlanParseState::Incomplete);
    const bool goalNamedStrategy=objective.captured().contains(QLatin1String("bruteforce"));
    const bool strategyMissing=!goalNamedStrategy && !launch.captured().contains(QLatin1String("bruteforce"));
    if (strategyMissing && !inspectMissingStrategy)
        return Bad(QStringLiteral("Name Basic bruteforce as the strategy. Nothing ran."), PlanParseState::Incomplete);

    static const QString tell=QStringLiteral(
        R"(^(?:(?:and|then|and then) )?(?:notify(?: me)?(?: with a ping)?|ping(?: me)?|alert me|tell me) )");
    static const QString timeCue=QStringLiteral(R"((?:if|when|at|once|as soon as) )");
    static const QString subject=QStringLiteral(R"((?:it (?:gets|reaches|finds|beats|completes) )?)");
    static const QString baseline=QStringLiteral(
        R"((?:(?:the )?base(?:line)? (?:by |plus )?(.{1,30}?) (?:kph|kmh)(?: speed)?))");
    static const QString beforeBaseline=QStringLiteral(
        R"((?:(.{1,30}?) (?:kph|kmh) (?:above|over) (?:the )?base(?:line)?))");
    static const QString tail=QStringLiteral(
        R"((?: whichever (?:comes|happens) first)?(?: (?:and|then|and then) keep searching after (?:the |that )?ping)?$)");
    static const QString count=QStringLiteral(
        R"((?:after |at |(?:when|once) it (?:reaches|completes) )?(.{1,36}?) (?:iterations?|attempts?))");
    static const QRegularExpression ping(tell+timeCue+subject+baseline+QStringLiteral(" or ")+count+tail);
    static const QRegularExpression gainFirst(tell+timeCue+subject+beforeBaseline+QStringLiteral(" or ")+count+tail);
    // Two exact predicates joined by OR. Either order maps to the
    // host's single watch; changing the syntax never changes the policy.
    static const QString leadingCount=QStringLiteral(
        R"((?:after |at |(?:if|when|once) it (?:reaches|completes) )(.{1,36}?) (?:iterations?|attempts?) or )");
    static const QRegularExpression countFirst(tell+leadingCount+QStringLiteral("(?:")+timeCue+
        QStringLiteral(")?")+subject+baseline+tail);
    static const QRegularExpression countBeforeGain(tell+leadingCount+QStringLiteral("(?:")+timeCue+
        QStringLiteral(")?")+subject+beforeBaseline+tail);
    auto alert = Take(remaining, ping);
    if (!alert.hasMatch()) alert = Take(remaining, gainFirst);
    bool reverse = false;
    if (!alert.hasMatch()) {
        reverse = true;
        alert = Take(remaining, countFirst);
        if (!alert.hasMatch()) alert = Take(remaining, countBeforeGain);
    }
    if (!alert.hasMatch() || !remaining.isEmpty())
        return Bad(QStringLiteral("Give both ping thresholds: gain over base in km/h or completed attempts."),
                   PlanParseState::Incomplete);
    const auto speed = Number(alert.captured(reverse?2:1)), attempts = Number(alert.captured(reverse?1:2));
    if (!speed || *speed <= 0 || *speed > 500 || !attempts || *attempts < 1 ||
        *attempts > 1000000000 || std::trunc(*attempts) != *attempts)
        return Bad(QStringLiteral("Use a positive speed gain and a positive whole attempt limit."));
    plan.improvementKph = *speed;
    plan.attemptsLimit = static_cast<std::uint64_t>(*attempts);
    return {PlanParseState::Complete, plan, {}, !goalNamedStrategy && !strategyMissing, strategyMissing};
}

LocalSearchWatch::LocalSearchWatch(double baseMps, double improvementKph, std::uint64_t attemptLimit)
    : baseMps_(baseMps), requiredMps_(baseMps + improvementKph / 3.6), attempts_(attemptLimit) {}

LocalSearchPing LocalSearchWatch::observe(std::uint64_t completedAttempts, std::optional<double> candidateMps) {
    if (fired_) return LocalSearchPing::None;
    if (candidateMps && std::isfinite(*candidateMps) && std::isfinite(requiredMps_) &&
        *candidateMps >= requiredMps_) {
        fired_ = true;
        return LocalSearchPing::Faster;
    }
    if (attempts_ && completedAttempts >= attempts_) {
        fired_ = true;
        return LocalSearchPing::Attempts;
    }
    return LocalSearchPing::None;
}

}  // namespace forevertas::app
