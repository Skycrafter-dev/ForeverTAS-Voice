#include "app/local_voice_decision.h"

#include "app/local_beam_choices.h"
#include "app/local_nbest.h"
#include "app/local_clarification.h"
#include "app/local_frames.h"
#include "app/local_language.h"
#include "app/local_number_normalizer.h"
#include "app/local_voice_codec.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <vector>
#ifdef FV_PARSE_MEMO
#include "module/work.h"
#endif

namespace forevertas::app {

namespace {

using A = LocalAction;

const QString kProposal = QStringLiteral("Not sure I heard that correctly. Check the text before pressing Enter.");
const QString kNoPlan = QStringLiteral("No clear complete plan. Nothing applied.");
const QString kApplyPlan = QStringLiteral("search.apply_plan");
// Only fv_init can enable these. The module entry point removes caller-supplied
// feature flags before rebuilding them from the host's immutable advertised surface.
const auto kPost052 = QStringLiteral("_fv_advertised_post052");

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

// The catalog command that shares the most words with what was said (at least two that carry meaning), or "".
QString closestCommand(const QString &text)
{
    static const QSet<QString> stop{"the", "a", "an", "to", "of", "in", "on", "at", "for", "by", "and", "or", "my", "this", "that",
        "it", "is", "be", "me", "i", "you", "from", "with", "all", "please", "can", "could", "would", "go", "set", "make"};
    const auto words = [](const QString &t) {
        QSet<QString> out;
        static const QRegularExpression split(QStringLiteral("[^a-z0-9.]+"));
        for (QString w : t.toLower().split(split, Qt::SkipEmptyParts)) {
            if (w.endsWith(u's') && w.size() > 3) w.chop(1);
            if (!stop.contains(w)) out.insert(w);
        }
        return out;
    };
    const QSet<QString> said = words(text);
    QString best;
    int bestCommon = 1;
    double bestShare = 0;
    // Build the inverse word-to-example index once. Accumulate overlap
    // only for words that were spoken; retain the exact catalog order,
    // thresholds, singularization, and fraction tie-break.
    struct Examples {
        QStringList texts;
        std::vector<int> sizes;
        QHash<QString,QList<int>> containing;
    };
    static const auto examples = [&] {
        Examples out;
        for (const QString &example : LocalExamples(QString(), 100000)) {
            const auto e = words(example);
            if (e.isEmpty()) continue;
            const auto index=static_cast<int>(out.sizes.size());
            out.texts.append(example);
            out.sizes.push_back(static_cast<int>(e.size()));
            for (const auto &w:e) out.containing[w].append(index);
        }
        return out;
    }();
    std::vector<int> overlap(examples.sizes.size(),0);
    for (const auto &w : said) {
        const auto found=examples.containing.constFind(w);
        if (found==examples.containing.cend()) continue;
        for (const auto index:found.value()) ++overlap[index];
    }
    for (std::size_t i=0;i<overlap.size();++i) {
        const auto common=overlap[i];
        if (common<bestCommon || common<2) continue;
        const double share=double(common)/double(examples.sizes[i]);
        if (common>bestCommon || share>bestShare) {
            best=examples.texts.at(static_cast<qsizetype>(i));
            bestCommon=common;
            bestShare=share;
        }
    }
    return best;
}
// Heard, but not a command this module knows: say so (the text stays in the box to edit).
QJsonObject notUnderstood(const QString &text)
{
    const QString closest = closestCommand(text);
    QString reason = QStringLiteral("I didn't understand that as a command. Nothing changed.");
    if (!closest.isEmpty()) reason += QStringLiteral(" Closest command: “%1”.").arg(closest);
    return QJsonObject{{"kind", "refuse"}, {"reason", reason}, {"status_hint", "invalid"}};
}

// One request parses the same text as a program more than once (is it one command restated? is it a program?):
// ParseLocalProgram depends only on its text, so it is parsed once per request (cleared in AnswerLocalVoiceRequest).
struct ProgramParse { std::optional<LocalProgram> program; QString problem; std::optional<LocalIntent> single; };
QHash<QString, ProgramParse> &ProgramMemo() { static QHash<QString, ProgramParse> memo; return memo; }
std::optional<LocalProgram> ParseProgramOnce(const QString &text, QString &problem, std::optional<LocalIntent> *single = nullptr)
{
    auto &memo = ProgramMemo();
    auto it = memo.constFind(text);
    if (it == memo.cend()) {
        ProgramParse parsed;
        parsed.program = ParseLocalProgram(text, parsed.problem, &parsed.single);
        if (memo.size() >= 64) memo.clear();
        it = memo.insert(text, parsed);
    }
    problem = it->problem;
    if (single) *single = it->single;
    return it->program;
}

// A setup program said in words the phrase table rewrites ("put a box in front of the car", "change all input
// mutations to stop from 8 seconds"): the program of the rewritten text.
std::optional<LocalProgram> rewrittenProgram(const QString &text)
{
    const QString rewritten = language::CanonicalCommand(text);
    if (rewritten.isEmpty() || rewritten == language::NormalizeSpoken(text)) return std::nullopt;
    QString problem;
    return ParseProgramOnce(rewritten, problem);
}

// A question is not a request to change something: "is pass 3 enabled?", "can I delete pass 3?", "disable pass 3?".
// Polite requests stay requests ("could you disable pass 3?", "would it be possible to ..."). Read and view answers
// may still answer a question ("is the search running?").
// An ASR or keyboard may end a question with a punctuation cluster.
// Never let the last exclamation point undo the question marker.
bool writtenQuestion(const QString &source) {
    const auto text=source.trimmed();
    for(auto i=text.size();i>0;--i) {
        const auto c=text.at(i-1);
        if(c==u'?')return true;
        if(c!=u'.' && c!=u'!')return false;
    }
    return false;
}
bool IsQuestion(const QString &text)
{
    // After the discourse words ("chat,", "right,", "I am not sure what it is called, but"): a question starts with a
    // question word or an inverted auxiliary. "Can/could I/we/you ..." is a polite request; a final "?" alone is
    // intonation; a leading "when ..., do X" clause is a condition.
    const QString t = language::StripDiscourse(text).trimmed().toLower();
    static const QRegularExpression aux(QStringLiteral(
        R"(^\W*(?:(?:is|are|was|were|does|did|shall|should|may|might|am)\b(?!\s+(?:you\s+mind|it\s+possible)\b)|(?:do|have|has|had)\s+(?:you|i|we|they)\b(?!\s+mind\b)))"));
    // "Do a box target ...", "Have the inputs change ...": imperatives; "when ..." is a condition unless it asks.
    static const QRegularExpression wh(QStringLiteral(R"(^\W*(?:what|which|who|whom|whose|why)\b)"));
    // "where is ...", "how far ...", "when does ...": a question; "when the car is falling, ...": a condition.
    static const QRegularExpression whAsk(QStringLiteral(
        R"(^\W*(?:how|when|where)\s+(?:is|are|was|were|do|does|did|can|could|will|would|should|have|has|many|much|far|long|often|come)\b)"));
    // Suggestions are requests: "how about a box target ...?", "why don't you ...", "what about ...", "shall we ...".
    static const QRegularExpression suggest(QStringLiteral(
        R"(^\W*(?:how about|what about|why don'?t (?:you|we)|why not|shall we|should we|let'?s|maybe we could)\b)"));
    if (suggest.match(t).hasMatch()) return false;
    // "can I delete pass 3?": asking whether one may destroy something is a question, not the deletion.
    static const QRegularExpression mayI(QStringLiteral(
        R"(^\W*(?:can|could|may)\s+i\s+(?:delete|remove|reset|clear|erase|overwrite|discard|drop|disable|cancel|stop|close|undo|turn off|get rid of)\b)"));
    if (mayI.match(t).hasMatch()) return true;
    if (aux.match(t).hasMatch()) return true;
    // "if the car is airborne, what is its state?": a condition leading a question is a question.
    static const QRegularExpression conditionThen(QStringLiteral(R"(^\W*(?:if|when|whenever|while)\b[^,;]*[,;]\s*(.*)$)"));
    if (const auto m = conditionThen.match(t); m.hasMatch() && (wh.match(m.captured(1)).hasMatch() || aux.match(m.captured(1)).hasMatch()))
        return true;
    if (whAsk.match(t).hasMatch()) return true;
    return wh.match(t).hasMatch() && (writtenQuestion(t) || !t.contains(u','));
}
// A request with no verb ("the optimized cpu simulation", "our speed setup") names a thing; it may show or select it, but
// a change that needs review is not made from a name alone.
bool VerblessReviewed(const QString &text, LocalAction action)
{
    static const QRegularExpression named(QStringLiteral(R"(^\W*(?:please\s+)?(?:the|a|an|my|our|your|this|that|some)\s)"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression verb(QStringLiteral(
        R"([;:,]|\b(?:is|are|was|were|be|been|am|use|set|switch|turn|make|change|put|go|open|close|start|stop|run|save|load|)"
        R"(enable|disable|show|hide|select|choose|pick|want|need|let|give|get|take|try|apply|reset|delete|remove|add|copy|)"
        R"(export|keep|move|rename|restart|play|pause|seek|jump|rewind|step|compare|share|branch|build|draw|clear|undo|redo)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    const QString t = language::StripDiscourse(text);
    const LocalEffect e = LocalActionEffect(action);
    return named.match(t).hasMatch() && !verb.match(t).hasMatch() && e != LocalEffect::Read && e != LocalEffect::View &&
           e != LocalEffect::Undoable;
}
QJsonObject verbless()
{
    return clarify(QStringLiteral("What should I do with it? Say the whole command."));
}

bool Changes(LocalAction action)
{
    const LocalEffect e = LocalActionEffect(action);
    return e != LocalEffect::Read && e != LocalEffect::View;
}
QJsonObject asked()
{
    return QJsonObject{{"kind", "refuse"}, {"status_hint", "invalid"},
                       {"reason", QStringLiteral("That sounds like a question. To change it, say it as a request. Nothing changed.")}};
}
bool ProgramChanges(const LocalProgram &p)
{
    for (const LocalProgramStep &s : p.steps)
        if (s.kind != QLatin1String("command") || (s.command && Changes(s.command->action))) return true;
    return false;
}

// One command, also when it was restated or wrapped in statements ("previous tab, uh, go back
// one tab", "i m done here, close this tab").
// The request without who it is addressed to, the panel it names first, or the reason said after it ("Teammate, in
// Passes, list all passes for my audit" -> "list all passes"). Empty when there is nothing to take away.
QString WithoutFrame(const QString &text)
{
    static const QRegularExpression lead(QStringLiteral(
        R"(^\W*(?:(?:mate)[\s,]+)*(?:in\s+(?:the\s+)?(?:passes|search|history|inputs|tabs|setups|viewer|map|results|replay)(?:\s+(?:panel|tab|bar|list|view))?[\s,]+)?)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression purpose(QStringLiteral(
        R"([\s,;]+(?:so\s+(?:that\s+)?(?:i|we)\s+(?:can|could|may|might)\s+\w+.*|for\s+(?:my\s+|the\s+|a\s+|an\s+|our\s+|some\s+)?(?:review|reviewing|notes|debugging|planning|route planning|documentation|analysis|audit|reference|records?|later|checking|learning|understanding)\b.*|to\s+(?:study|learn|understand|plan|document)\b.*)$)"),
        QRegularExpression::CaseInsensitiveOption);
    // an aside in brackets at the end ("go faster (we've seen this straight already)"), a correction marker at the start
    // ("No, make it faster"), and "more fast" for "faster"
    static const QRegularExpression aside(QStringLiteral(R"(\s*\([^()]{1,80}\)\s*[.!?]*\s*$)"));
    static const QRegularExpression correction(QStringLiteral(R"(^\W*(?:no|nope|actually|sorry|wait|no wait|scratch that)\s*[,;:]\s*(?=\S))"),
                                               QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression moreFast(QStringLiteral(R"(\bmore\s+(fast|slow|quick)\b)"), QRegularExpression::CaseInsensitiveOption);
    QString t = text;
    t.remove(aside);
    t.remove(correction);
    t.remove(lead);
    t.remove(purpose);
    t.replace(moreFast, QStringLiteral("\\1er"));
    t = t.trimmed();
    return t == text.trimmed() ? QString() : t;
}

// A request that only asks to see one thing ("which results have been saved?", "all passes", "base score", "which TAS
// files do we have"): the read command whose object it names. Every word must be a question or showing word, a function
// word or a word of that object, and exactly one object must be named; it only ever gives a read.
QString ReadObjectCanonical(const QString &raw)
{
    QString t = language::NormalizeSpoken(raw).toLower();
    static const QRegularExpression punctuation(QStringLiteral(R"([?!.,;:]+)"));
    t.replace(punctuation, QStringLiteral(" "));
    t = t.simplified();
    if (t.isEmpty() || t.size() > 120) return {};
    static const QSet<QString> frame{
        "what", "which", "how", "many", "is", "are", "was", "were", "there", "do", "does", "did", "we", "i", "you", "have",
        "has", "got", "been", "the", "a", "an", "all", "every", "my", "our", "list", "show", "display", "see", "give", "me",
        "tell", "pull", "up", "bring", "can", "could", "would", "please", "let", "us", "check", "of", "any", "currently",
        "right", "now", "so", "far", "in", "here", "available", "existing", "listed", "me", "just", "quickly", "kindly"};
    struct Object { QRegularExpression rx; const char *canonical; };
    static const Object objects[] = {
        {QRegularExpression(QStringLiteral(R"(\b(?:all|every|each)\s+(?:the\s+|of\s+the\s+)?pass(?:es)?\b|\bpasses\s+(?:are\s+)?(?:configured\s+)?including\s+disabled(?:\s+ones)?\b)")), "list all passes"},
        {QRegularExpression(QStringLiteral(R"(\b(?:tas|tas\s+files?|tases|scripts?)\b)")), "list every tas"},
        {QRegularExpression(QStringLiteral(R"(\bsaved\s+results?\b|\bresults?\s+(?:that\s+)?(?:have\s+been\s+|has\s+been\s+|are\s+|were\s+|got\s+)?saved\b)")), "list saved results"},
        {QRegularExpression(QStringLiteral(R"(\bbase(?:'s|\s+s)?\s+score\b|\bscore\s+(?:does\s+the\s+base\s+have|of\s+the\s+base)\b)")), "show base score"},
        {QRegularExpression(QStringLiteral(R"(\bcurrent\s+best(?:\s+result)?\b|\bbest\s+result(?:\s+(?:we\s+(?:have|ve)\s+got|so\s+far))?\b)")), "show current best result"},
        {QRegularExpression(QStringLiteral(R"(\b(?:current\s+)?condition\b)")), "show the condition"},
        {QRegularExpression(QStringLiteral(R"(\bsetups\b)")), "list setups"},
        {QRegularExpression(QStringLiteral(R"(\btabs\b)")), "list tabs"},
        {QRegularExpression(QStringLiteral(R"(\bcheckpoints\b)")), "list checkpoints"}};
    static const QSet<QString> objectWords{"pass", "passes", "configured", "including", "disabled", "ones", "tas", "files",
        "file", "tases", "scripts", "script", "saved", "results", "result", "that", "base", "s", "score", "best", "current",
        "condition", "setups", "tabs", "checkpoints", "each", "ve"};
    static const QRegularExpression word(QStringLiteral(R"([a-z']+|\d+)"));
    for (auto it = word.globalMatch(t); it.hasNext();) {
        const QString w = it.next().captured(0);
        if (!frame.contains(w) && !objectWords.contains(w)) return {};
    }
    QString found;
    for (const auto &o : objects) {
        if (o.rx.match(t).hasMatch()) {
            if (!found.isEmpty()) return {};  // two things named: not one request
            found = QString::fromLatin1(o.canonical);
        }
    }
    return found;
}

std::optional<LocalIntent> ReadSearchMetric(const QString &surface) {
    // These ask for stored numeric answers, not a change of shown run
    // and not another evaluation. Match the complete question/request;
    // qualifiers such as "after rerunning" are not silently discarded.
    if (surface.contains(QLatin1String("best")) || surface.contains(QLatin1String("winner")) ||
        surface.contains(QLatin1String("winning")) || surface.contains(QLatin1String("top attempt"))) {
        static const QRegularExpression currentBest(QStringLiteral(
            R"(^(?:(?:what is|what's) (?:my|our|the) (?:current )?best(?: result| score)? (?:for this search(?: right now)?|(?:from|in) (?:this|the current) search|this search has found|so far)|(?:read back|tell me|report) (?:my|our|the) (?:current )?best(?: result| score)? (?:from|for|in) (?:this|the current) search|how good is (?:our|my|the) winner so far|which result is winning this search(?: so far)?|(?:show me what (?:the )?top attempt got|tell me what (?:the )?(?:current )?winner scored|what did (?:the )?best attempt (?:get|score))|show (?:me )?(?:the )?(?:current )?winner's score without changing the base)[?.!]*$)"));
        if (currentBest.match(surface).hasMatch()) return LocalIntent{A::CurrentBest};
    }
    if (surface.contains(QLatin1String("base")) || surface.contains(QLatin1String("unmodified"))) {
        static const QRegularExpression baseScore(QStringLiteral(
            R"(^(?:(?:what score|how(?: well)?) did (?:my |our |the )?(?:unmodified )?base(?: run)? (?:get|score)(?: last time)?|show(?: me)? the (?:last|current) score for the unmodified run|(?:can you )?read off (?:the )?(?:current )?base score|tell me (?:the |my )?base result we already have|report (?:the |my )?base score from this setup|remind me of (?:the |my )?base score without rerunning it)[?.!]*$)"));
        if (baseScore.match(surface).hasMatch()) return LocalIntent{A::BaseScore};
    }
    return {};
}

std::optional<LocalIntent> parseCommand(const QString &text, QString &problem)
{
    const auto surface = language::NormalizeSpoken(text);
    if (const auto score = ReadSearchMetric(surface)) return score;
    // A question about the live preview must use the read route, not the
    // presentation setter. Negating "on" doesn't alter which state to read.
    static const QRegularExpression previewState(QStringLiteral(
        R"(^(?:(?:is|was|are|were) (?:the |my )?(?:live )?attempt[ -]previews? (?:currently |still )?(?:switched |turned )?(?:on|off|enabled|disabled|active)(?: for (?:this|the) search| right now)?|(?:do i have|is there) (?:a |the )?(?:live )?attempt preview (?:on|off|enabled|disabled|showing)|(?:tell me whether|check if|check whether) (?:the )?attempt preview is (?:on|off|enabled|disabled)|(?:what is|what's) (?:the )?(?:current )?(?:attempt[ -]preview (?:state|status|setting)|state of (?:the )?attempt preview)|what does (?:the )?(?:current )?attempt preview show)$)"));
    if(previewState.match(surface).hasMatch())
        return LocalIntent{A::AttemptPreviewRead};
    // Asking to pick a destination opens the chooser. Asking where
    // results already are stays a read (never opens the chooser).
    static const QRegularExpression resultsDestination(QStringLiteral(
        R"(^(?:let me )?(?:pick|choose|select) where (?:my |the |our )?(?:search )?results (?:go|get saved|are saved|should go|should be saved)$)"));
    static const QRegularExpression pickDifferent(R"(^(?:can i (?:choose|pick) (?:another|a different|a new) (?:search )?results? folder|let me (?:select|choose|pick) (?:a new|a different|another) folder for (?:the |my )?(?:search )?results|(?:i want to change|change|ask me) where (?:my |the |our )?(?:next |search )?results (?:are saved|should go)|set a different folder for (?:the |my )?(?:search )?results)$)");
    if(resultsDestination.match(surface).hasMatch() || pickDifferent.match(surface).hasMatch())
        return LocalIntent{A::ResultsPicker};
    // A complete box setup isn't a single catalog action. Resolve a
    // compound with the ordinary program parser first; do not guess from
    // surface words. Only setup edits and the read-only setup summary
    // qualify. A mixed action, partial or misunderstood clause goes through
    // normal dispatch and retains its guards/refusals.
    static const QRegularExpression boxWord(QStringLiteral(R"(\b(?:box|cube|cuboid)\b)"),
                                            QRegularExpression::CaseInsensitiveOption);
    if (text.size() >= 80 &&
        (text.contains(u',') || text.contains(QLatin1String(" and "), Qt::CaseInsensitive)) &&
        boxWord.match(text).hasMatch()) {
        QString programProblem;
        if (const auto candidate = ParseProgramOnce(text, programProblem);
            candidate && candidate->steps.size() > 1) {
            bool target = false, geometry = false, setupOnly = true;
            for (const auto &step : candidate->steps) {
                if (step.kind == u"target") target = true;
                else if (step.kind == u"box_place" || step.kind == u"box_size") geometry = true;
                else if (step.kind == u"window" || step.kind == u"condition") {}
                else if (!step.command || step.command->action != A::SetupSummary) setupOnly = false;
            }
            if (target && geometry && setupOnly) return std::nullopt;
        }
    }
    auto intent = ParseLocalIntent(text, problem);
    if (!intent) {
        QString programProblem;
        std::optional<LocalIntent> single;
        if (!ParseProgramOnce(text, programProblem, &single) && single) intent = single;
    }
    // A request to read or view something, framed by who it is for, where, or why: the request alone, only when it
    // reads or shows (a change is never made from a request the module had to cut down).
    if (!intent) {
        const QString bare = WithoutFrame(text);
        if (!bare.isEmpty()) {
            QString why;
            if (auto framed = ParseLocalIntent(bare, why)) {
                const LocalEffect e = LocalActionEffect(framed->action);
                if (e == LocalEffect::Read || e == LocalEffect::View) { problem.clear(); intent = framed; }
            }
        }
        if (!intent) {
            if (const QString canonical = ReadObjectCanonical(bare.isEmpty() ? text : bare); !canonical.isEmpty()) {
                QString why;
                if (auto read = ParseLocalIntent(canonical, why); read && LocalActionEffect(read->action) == LocalEffect::Read) {
                    problem.clear();
                    intent = read;
                }
            }
        }
    }
    return intent;
}

// A report of what happened ("The history panel was closed and the layout reset.", "The setup was saved under ...") is
// not a request: a sentence whose subject comes first and whose verb is a past or perfect form, with no second clause
// and no word of wanting or asking.
bool IsNarration(const QString &text)
{
    static const QRegularExpression narration(
        QStringLiteral(R"(^\W*(?:the|my|our|this|that|it|its|we|i|they|he|she)\b[^;:,]*?\b(?:was|were|has been|have been|had been|got|just)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression asking(
        QStringLiteral(R"([;:,]|\b(?:so|then|please|want|wanna|need|let me|let's|lets|can you|could you|would you|will you|tell me|show me)\b|\?\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    const QString t = language::StripDiscourse(text);
    return narration.match(t).hasMatch() && !asking.match(t).hasMatch();
}
// Said to another person ("teammate, pause the replay", "chat, slow it down", "Alex, go to checkpoint 3"): not a
// request to the app, which asks whether it was meant. Only the app's own names ("computer", "ForeverTAS"), "hey" or no
// address at all speak to the app. (A capitalised word before a comma is usually a greeting, not a name: not used.)
// The speaker naming themself ("Coach check: ...", "As your coach, ...") is no address either.
// An audience that cannot carry out a command here ("Hey chat, ...", "Okay stream, ...", "viewers, ...", "everyone, ...")
// is a filler: the request is the app's. (A person who could do it in their own app is ToSomeoneElse below.)
QString WithoutAudience(const QString &text)
{
    static const QRegularExpression audience(QStringLiteral(
        R"(^\W*(?:(?:hey|hi|ok|okay|alright|right|so|yo|well)[\s,]+)?(?:chat|stream|the\s+stream|viewers|everyone|everybody|folks|y'all|people|you\s+all)\b\s*[,!:]?\s*(?=\S))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression self(QStringLiteral(
        R"(^\W*(?:(?:coach|teammate|operator|streamer|commentator|driver)\s+(?:check|note|notes|here|speaking|update)\s*[:,]|as\s+your\s+(?:coach|teammate|operator)\s*,)\s*(?=\S))"),
        QRegularExpression::CaseInsensitiveOption);
    QString t = text;
    if (const auto s = self.match(t); s.hasMatch()) t = t.mid(s.capturedEnd());  // the speaker naming themself
    const auto m = audience.match(t);
    return m.hasMatch() ? t.mid(m.capturedEnd()) : t;
}
bool ToSomeoneElse(const QString &text, QString *rest = nullptr)
{
    static const QRegularExpression addressed(QStringLiteral(
        R"(^\W*(?:(?:hey|hi|ok|okay|alright|right|so|yo|well|look|listen)[\s,]+)?(?:teammates?|coach|operator|guys|you guys|team|lads|boys|girls|mate|dude|bro|buddy|pal|man|fellas|gang|friends?|sir|madam|babe)\b\s*[,!:]\s*\S)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = addressed.match(text);
    if (m.hasMatch() && rest) *rest = text.mid(m.capturedEnd() - 1).trimmed();  // the request after the address
    if (m.hasMatch()) return true;
    // Spoken text often has no comma ("teammate set the playback speed to half"); the words that can only name a listener
    // count without one (not a speaker tag: "Coach says: status"). A friendly tag at the end ("..., mate", "..., cheers") is no address: it is said to whoever listens.
    static const QRegularExpression bare(QStringLiteral(
        R"(^\W*(?:(?:hey|hi|ok|okay|alright|right|so|yo|well|look|listen)[\s,]+)?(?:teammates?|coach|operator|guys|you guys|mate|dude|bro|buddy|lads)\s+(?!(?:says?|said|asks?|asked|here|speaking|wants?|thinks?)\b)(?=\S))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto b = bare.match(text); b.hasMatch()) {
        if (rest) *rest = text.mid(b.capturedEnd()).trimmed();
        return true;
    }
    return false;
}
// Reported speech: the command is someone else's ("he said to pause it", "she said: pause", "my coach wants it at half
// speed", "tell him to rewind", "I was telling Sam to pause"). A present-tense speaker tag at the very start ("Coach says:
// status", "Coach: ...") is who speaks, not a report. The rest is the reported request.
bool Reported(const QString &text, QString *rest = nullptr)
{
    static const QRegularExpression tag(QStringLiteral(R"(^(?!))"));  // "Coach says ..." is reported speech too
    static const QRegularExpression said(QStringLiteral(
        R"(\b(?:he|she|they|someone|somebody|people|everyone|my\s+\w+|the\s+(?:coach|guide|tutorial|streamer|commentator|teammate|team|driver|player|operator|forum|video|chat)|(?-i:[A-Z][a-z]+))\s+(?:(?:just|also|always|keeps?|kept)\s+)?(?:said|says|say|told|tells|asked|asks|wants|wanted|reckons|reckoned|thinks|thought|suggests|suggested|recommends|recommended|keeps\s+saying|kept\s+saying|was\s+saying|is\s+saying|was\s+telling|is\s+telling)\b(?:\s+(?:me|us|you|him|her|them))?(?:\s+(?:to|that|we\s+should|i\s+should|you\s+should))?\s*[:,]?\s*)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tell(QStringLiteral(
        R"(\b(?:tell|ask|let|get|have)\s+(?:him|her|them|my\s+\w+|the\s+\w+|(?-i:[A-Z][a-z]+))\s+(?:to|know\s+to)\s+|\b(?:i|we)\s+(?:was|were|am|are|have\s+been)\s+telling\s+\w+\s+to\s+)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto t = tag.match(text);
    const QString body = t.hasMatch() && !QRegularExpression(QStringLiteral(R"(\b(?:said|told|asked|wanted)\b)"), QRegularExpression::CaseInsensitiveOption).match(t.captured(0)).hasMatch()
                             ? text.mid(t.capturedEnd()) : text;
    for (const auto *rx : {&said, &tell})
        if (const auto m = rx->match(body); m.hasMatch()) {
            // "my teammate wants to see this result, so share the run": a reason, then the speaker's own request.
            static const QRegularExpression ownRequest(QStringLiteral(R"([,;]\s*(?:so|therefore|then|and so)\s+\w)"),
                                                       QRegularExpression::CaseInsensitiveOption);
            if (ownRequest.match(body, m.capturedEnd()).hasMatch()) continue;
            if (rest) *rest = body.mid(m.capturedEnd()).trimmed();
            return true;
        }
    return false;
}

QJsonObject decideTyped(const QString &text);
// Said to someone else: when the rest is one command, it is offered as the single option of a card ("Did you mean me?
// Go to 5 seconds"), so one yes runs it; otherwise nothing runs.
QJsonObject addressedElsewhere(const QString &rest)
{
    if (!rest.isEmpty()) {
        QString problem;
        const QJsonObject r = decideTyped(rest);
        const QJsonArray steps = r.value(QLatin1String("steps")).toArray();
        if (r.value(QLatin1String("kind")) == QLatin1String("program") && steps.size() == 1 &&
            !steps.first().toObject().value(QLatin1String("capability")).toString().startsWith(QLatin1String("setup."))) {
            if (const auto intent = parseCommand(rest, problem)) {
                QString label = rest;
                while (!label.isEmpty() && QStringLiteral(".!?,").contains(label.back())) label.chop(1);
                label = label.left(1).toUpper() + label.mid(1);
                return QJsonObject{{"kind", "clarify"},
                                   {"question", QStringLiteral("Did you mean me? %1").arg(label)},
                                   {"options", QJsonArray{QJsonObject{{"label", label}, {"steps", steps},
                                                                      {"bound", EncodeLocalIntent(*intent)},
                                                                      {"numbers", QJsonArray{}}}}},
                                   {"status_hint", "choices"},
                                   {"allow_default", true},
                                   {"unavailable", 0}};
            }
        }
    }
    return clarify(QStringLiteral("Did you mean me? Say it without the name."));
}
QJsonObject narrated()
{
    return QJsonObject{{"kind", "refuse"}, {"status_hint", "invalid"},
                       {"reason", QStringLiteral("That sounds like a report of what happened, not a request. Nothing changed.")}};
}

// Bind only complete setting/state idioms. Never strip a generic negative:
 // "don't start the search" is not "stop the search". The normal command
 // path still checks the engine confidence, question scope, and host binding.
bool FreshTabRequest(const QString &source) {
    if (source.size()>40 || !source.startsWith(QLatin1String("can i get "),Qt::CaseInsensitive)) return false;
    static const QRegularExpression freshTab(R"(^can i get (?:a|another) (?:fresh|new) tab[?!.]?$)",QRegularExpression::CaseInsensitiveOption);
    return freshTab.match(source).hasMatch();
}

// Resolve the spoken duration, not a guessed absolute timestamp. The
// native viewer uses the active replay's own playhead at dispatch.
QString RelativeReplaySurface(const QString &source,const QString &normalized) {
    if (source.size()>140 || source.contains(u'?') || source.contains(u'\n') || source.contains(u'\r') ||
        (!source.contains("earlier",Qt::CaseInsensitive) && !source.contains("later",Qt::CaseInsensitive))) return {};
    static const QRegularExpression currentAnchor(
        R"(\bthan (?:right )?now[.!]?\s*$)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression offset(
        R"(^(?:(?:put|move|take|have) (?:me|it|(?:(?:the|my|this|our) )?(?:(?:current )?replay(?: time)?|playback(?: time)?|playhead|race clock)) (?:to be )?|(?:(?:i (?:want|need) )?(?:(?:the|my|this|our) )?(?:(?:current )?replay(?: time)?|playback(?: time)?|playhead|race clock)) (?:(?:should|must) be |to be )?)((?:\d{1,4}(?:\.\d{1,4})?|\.\d{1,4}))\s*(milliseconds?|ms|seconds?|secs?|s|minutes?|mins?) (earlier|later) than(?: (?:the |its )?(?:current (?:time|playhead|replay time|playback time|position)|where (?:it is|we are)))?$)");
    const auto m=offset.match(normalized);
    if (!m.hasMatch() || (normalized.endsWith(" than") && !currentAnchor.match(source).hasMatch())) return {};
    const auto unit=m.captured(2);
    const double scale=unit=="ms" || unit.startsWith("millisecond") ? 1. : unit.startsWith("min") ? 60000. : 1000.;
    const double value=m.captured(1).toDouble()*scale;
    const auto ms=std::round(value);
    if (ms<10. || ms>600000. || std::abs(value-ms)>1e-8 || std::fmod(ms,10.)!=0) return {};
    if (m.captured(3)=="earlier")
        return QStringLiteral("rewind ")+QString::number(ms/1000.,'f',3)+" seconds";
    return QStringLiteral("go to +")+QString::number(static_cast<int>(ms))+"ms";
}

// The host's History setup route copies saved search settings into
// this tab. The selected row is pinned in the host, not named by
// this module. It never replaces the base input script.
QString SelectedHistorySetupSurface(const QString &t) {
    if (t.size()>145 || !(t.contains("selected") || t.contains("highlighted")) ||
        !(t.contains("settings") || t.contains("setup"))) return {};
    QString text=t;
    static const QRegularExpression preserveBase(
        R"((?:(?:,? (?:and|but))? (?:leave|keep) (?:the |my )?base (?:inputs|input script) (?:unchanged|as is|as they are)| without (?:changing|replacing) (?:the |my )?base (?:inputs|input script))$)");
    // Only the explicit promise already made by applyShareSettings.
    // "Keep the passes" is *not* this promise and is never stripped.
    text.remove(preserveBase);
    static const QString selection=QStringLiteral(
        R"((?:(?:the|my|this) )?(?:(?:currently )?selected|highlighted) (?:(?:saved|history|search) )?(?:result|history row|saved run|history run))");
    static const QRegularExpression match(QStringLiteral(
        R"(^(?:make (?:my|the|this) (?:search )?setup (?:match|like)|(?:match|align) (?:my|the|this) (?:search )?setup (?:to|with)) )")+selection+u'$');
    static const QRegularExpression applyPossessive(QStringLiteral(
        R"(^(?:use|restore|reuse|reapply|load) )")+selection+
        QStringLiteral(R"((?:'s)? (?:search )?(?:settings|setup)(?: again| (?:as|for) (?:my|the|this) (?:(?:current|search) )?setup)?$)"));
    static const QRegularExpression applyFrom(QStringLiteral(
        R"(^(?:restore|reapply|reuse|bring back|apply|load|use) (?:the )?(?:search )?(?:settings|setup) (?:from|of) )")+selection+u'$');
    if (match.match(text).hasMatch() || applyFrom.match(text).hasMatch() || applyPossessive.match(text).hasMatch())
        return QStringLiteral("use the setup of the selected history result");
    static const QRegularExpression asSetup(QStringLiteral(R"(^(?:set|apply) )")+selection+
        QStringLiteral(R"((?:'s)? (?:search )?settings as (?:my|the) (?:current |search )?setup$)"));
    if (asSetup.match(text).hasMatch()) return QStringLiteral("use the setup of the selected history result");
    return {};
}

// These are timing readbacks of two already-selected replay streams.
// “First” is chronological here: CP1 and ordinal-first are not synonyms.
QString HistoryPickupReadback(const QString &source) {
    if (source.size()>175 || !source.contains("history",Qt::CaseInsensitive) ||
        !source.contains("comparison car",Qt::CaseInsensitive) ||
        (!source.contains("first",Qt::CaseInsensitive) && !source.contains("1st",Qt::CaseInsensitive))) return {};
    const auto t=language::NormalizeSpoken(source);
    static const QString first=QStringLiteral(R"((?:the |their |its )?(?:first|1st) (?:checkpoint|pick ?up|split))");
    static const QString subject=QStringLiteral(
        R"((?:(?:the|my|this) )?(?:(?:selected|completed|highlighted) ){0,2}history (?:run|result|preview))");
    static const QString comparison=QStringLiteral(R"((?:(?:the|my|a) )?(?:loaded )?comparison car)");
    static const QString pair=QStringLiteral("(?:")+subject+QStringLiteral(" and ")+comparison+u'|' +
        comparison+QStringLiteral(" and ")+subject+u')';
    static const QRegularExpression atFirst(QStringLiteral("^(?:at|on) ")+first+
        QStringLiteral(R"(\s*,?\s+(?:compare|how (?:far|much) (?:ahead|behind) (?:was|is)) )")+subject+
        QStringLiteral(R"( (?:with|to|against|versus|compared (?:with|to)) )")+comparison+u'$');
    static const QRegularExpression timeGap(QStringLiteral(
        R"(^(?:what (?:was|is) the (?:time |timing )?gap between|how much time (?:was there )?between|(?:tell me|show me) the (?:time |timing )?gap between) )")+
        pair+QStringLiteral(" at ")+first+u'$');
    static const QRegularExpression whoAhead(QStringLiteral(R"(^(?:which(?: (?:one|1))? |who )(?:was|is) (?:ahead|faster) at )")+
        first+QStringLiteral(R"(\s*,?\s+(?:)")+subject+QStringLiteral(" or ")+comparison+u'|'+
        comparison+QStringLiteral(" or ")+subject+QStringLiteral(")$"));
    static const QRegularExpression secondsAhead(QStringLiteral(
        R"(^(?:how (?:many seconds|much time) (?:ahead|behind) (?:was|is)) )")+subject+
        QStringLiteral(R"( (?:with|against|versus|compared (?:with|to)) )")+comparison+
        QStringLiteral(" at ")+first+u'$');
    for (const auto *form : {&atFirst,&timeGap,&whoAhead,&secondsAhead})
        if (form->match(t).hasMatch()) return QStringLiteral(
            "compare the selected history run with the loaded comparison car at the first checkpoint");
    return {};
}

QString ExactDomainSurface(const QString &source) {
    static const QRegularExpression tabDirection(QStringLiteral(R"(^(?:go )?(?:1|one) tab to the (left|right)[.!]?$)"));
    if(const auto nav=tabDirection.match(source.trimmed().toLower());nav.hasMatch())
        return nav.captured(1)=="right"?QStringLiteral("next tab"):QStringLiteral("previous tab");

    if (FreshTabRequest(source.trimmed())) return QStringLiteral("open a new tab");
    if (const auto comparison=HistoryPickupReadback(source);!comparison.isEmpty()) return comparison;
    static const QRegularExpression currentStrategy(
        R"(^(?:how (?:is|are) (?:the |my )?current (?:search )?strategy(?: settings)? (?:set up|configured)(?: right now)?|how is (?:the |my )?(?:selected|active) (?:search )?strategy set up)(?:[?.!]|\s)*$)",
        QRegularExpression::CaseInsensitiveOption);
    if (source.size()<=100 && currentStrategy.match(source.trimmed()).hasMatch())
        return QStringLiteral("show strategy settings");
    if(source.contains(u'?') || source.size()>190) return source;
    const auto t=language::NormalizeSpoken(source);
    if (const auto relative=RelativeReplaySurface(source,t);!relative.isEmpty()) return relative;
    if (const auto history=SelectedHistorySetupSurface(t);!history.isEmpty()) return history;
    if (t==QLatin1String("use a stationary highlight instead of the moving cursor"))
        return QStringLiteral("use still highlights");
    static const QRegularExpression seeReplay(R"(^(?:let['’]s|let us) see it run[.!]?$)",QRegularExpression::CaseInsensitiveOption);
    if (seeReplay.match(source.trimmed()).hasMatch()) return QStringLiteral("play the replay");
    // Here "right now" completes the comparison and "just" qualifies
    // continuous search, not a narrated event. Preserve these complete
    // requests before the generic discourse and completeness filters.
    if (t.endsWith(QLatin1String(" than")) && t.contains(QLatin1String("tick"))) {
        static const QRegularExpression rightNow(R"(\bthan right now[.!]?\s*$)",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression comparedTicks(R"(^(?:my |the )?(?:playhead|cursor|replay time) should be ([1-9][0-9]{0,4}) (?:game )?ticks? (earlier|later) than$)");
        if (const auto m=comparedTicks.match(t);m.hasMatch() && rightNow.match(source).hasMatch())
            return QStringLiteral("step ")+(m.captured(2)==QLatin1String("earlier")?"backward ":"forward ")+m.captured(1)+" ticks";
    }
    if (t.startsWith(QLatin1String("fork "))) {
        // "Looking at" is a complete reference to the current tick here,
        // not an unfinished command ending on a preposition.
        static const QRegularExpression forkHere(R"(^fork (?:my|the|this) run from (?:the )?tick i(?:['’]m| am) looking at[.!]?$)",QRegularExpression::CaseInsensitiveOption);
        if (forkHere.match(source.simplified()).hasMatch()) return QStringLiteral("branch a new tas here");
    }
    if (t.endsWith(QLatin1String(" earlier than")) && t.contains(QLatin1String("second"))) {
        static const QRegularExpression current(R"(\bthan (?:right )?now[.!]?\s*$)",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression earlier(R"(^(?:put (?:me|the replay|the playhead)|move (?:me|the replay|the playhead)) ((?:\d{1,4}(?:\.\d{1,3})?|\.\d{1,3})) (seconds?|milliseconds?) earlier than$)");
        if (const auto m=earlier.match(t);m.hasMatch() && current.match(source).hasMatch())
            return QStringLiteral("rewind ")+m.captured(1)+u' '+m.captured(2);
    }
    static const QRegularExpression showBaseInputs(QStringLiteral(
        R"(^(?:(?:let me see|show(?: me)?|display) (?:the )?inputs (?:of|for|from) (?:this tab's |the |my )?base(?: run)?|show(?: me)? (?:this tab's |the |my )?base run inputs)$)"));
    if (showBaseInputs.match(t).hasMatch()) return QStringLiteral("show base inputs");
    static const QRegularExpression currentInputs(
        R"(^(?:let me see|show(?: me)?|display) (?:the )?inputs (?:of|for|from) (?:this|the current|my current) run$)");
    if (currentInputs.match(t).hasMatch()) return QStringLiteral("show inputs");

    if (t.contains(QLatin1String("ping"))) {
        // A named running search owns this count. ClarifyStructure normally
        // rejects an unresolved "it"; here that pronoun has one antecedent.
        static const QRegularExpression once(R"(^(?:my |the |this )?search should ping me after (?:it (?:did|has done|completes) )?([1-9][0-9]{0,8}) (?:attempts|iterations|tries)$)");
        if (const auto m=once.match(t);m.hasMatch())
            return QStringLiteral("ping me at ")+m.captured(1)+" attempts";
    }
    if (t.contains(QLatin1String("restart"))) {
        // The autorestart "timer/interval" is the periodic control. A
        // duration *without* a gain is explicitly a different control.
        static const QRegularExpression periodic(R"(^(?:make|set|change) (?:the |my )?(?:periodic )?auto ?restart (?:timer|interval)(?: to)? ([1-9][0-9]{0,3}) (seconds?|minutes?|hours?)$)");
        if (const auto m=periodic.match(t);m.hasMatch())
            return QStringLiteral("restart the search every ")+m.captured(1)+u' '+m.captured(2);
    }
    if (const auto stall=LocalSpokenStallRule(source);!stall.isEmpty()) return stall;
    if (t.contains(QLatin1String("without")) && t.contains(QLatin1String("search"))) {
        static const QRegularExpression stall(R"(^(?:give (?:the |my |this )?search|if (?:the |my |this )?search goes) ([1-9][0-9]{0,3}) (seconds?|minutes?|hours?) without (?:an improvement|a gain|a new best)\s*[,;]? (?:and )?(?:then )?(?:start over|restart|start a new search cycle)$)");
        if (const auto m=stall.match(t);m.hasMatch())
            return QStringLiteral("restart the search after ")+m.captured(1)+u' '+m.captured(2)+" without improvement";
    }
    static const QRegularExpression continuousSearch(R"(^(?:it|(?:my |the )?search) should just keep going without auto ?restarts?$)");
    if (continuousSearch.match(t).hasMatch()) return QStringLiteral("turn off automatic restarts");
    if (t.startsWith(QLatin1String("not see")) && t.contains(QLatin1String("drawings"))) {
        static const QRegularExpression hidePlaced(R"(^i want to not see (?:my |the )?drawings for now[.!]?$)",QRegularExpression::CaseInsensitiveOption);
        if (hidePlaced.match(source.simplified()).hasMatch()) return QStringLiteral("hide the drawings");
    }
    if (t.startsWith(QLatin1String("shift ")) && t.contains(QLatin1String("same "))) {
        static const QRegularExpression unchangedBox(R"(^shift (?:the |my )?box (up(?:wards?)?|down(?:wards?)?) by (\d+(?:\.\d+)?)\s*(?:m|metres?|meters?)\s*,?\s*(?:same size|same dimensions)$)");
        if (const auto m=unchangedBox.match(t);m.hasMatch())
            return QStringLiteral("move the box ")+(m.captured(1).startsWith("up")?"up ":"down ")+m.captured(2)+" m";
    }
    static const QRegularExpression noRestarts(R"(^(?:don't|do not) (?:automatically restart|restart automatically)(?: (?:anymore|from now on|again))?$)");
    static const QRegularExpression noDrawings(R"(^(?:don't|do not) (?:show|display) (?:the |my )?(?:map )?drawings(?: (?:anymore|again))?$)");
    static const QRegularExpression evaluate(R"(^(?:score|evaluate|assess) (?:my|the|our) (?:base|baseline) run(?: again)?$)");
    static const QRegularExpression noAutoRestarts(
        R"(^no (?:more )?(?:auto[ -]?restarts?|automatic restarts?)(?: (?:this time|for (?:this|the current) search))?$)");
    if(noRestarts.match(t).hasMatch() || noAutoRestarts.match(t).hasMatch())
        return QStringLiteral("turn off automatic restarts");
    if(noDrawings.match(t).hasMatch()) return "hide the drawings";
    if(evaluate.match(t).hasMatch()) return "evaluate the base";
    return source;
}
// A closed affirmative “brute force distance to the finish at TIME” is
// itself a launch verb on every host. Setup verbs and no-start suffixes
// belong to the separate, capability-gated configuration path below.
std::optional<QJsonObject> DistanceAtTime(const QString &source) {
    if(source.size()>185 || source.contains('\n') || source.contains('\r') || source.contains(QChar::Null) ||
       !source.contains(QLatin1String("finish"),Qt::CaseInsensitive))return {};
    const auto text=language::NormalizeSpoken(source);
    static const QRegularExpression bare(QStringLiteral(
        R"(^(?:please )?(?:(?:start|run|launch) )?(?:basic )?brute[- ]?force (?:the )?(?:smallest |minimum )?(?:remaining distance|distance(?: remaining| left)?) to (?:the )?finish (?:as )?(?:measured )?at ((?:\d{1,8}(?:\.\d{1,3})?|\.\d{1,3}))\s*(milliseconds?|ms|seconds?|secs?|s)?(?: please)?$)"));
    static const QString strategy=QStringLiteral(R"(basic brute[- ]?force)");
    static const QString distance=QStringLiteral(R"((?:the )?(?:(?:remaining )?distance|distance (?:remaining|left)) to (?:the )?finish)");
    static const QString clock=QStringLiteral(
        R"( (?:as )?(?:measured )?at ((?:\d{1,8}(?:\.\d{1,3})?|\.\d{1,3}))\s*(milliseconds?|ms|seconds?|secs?|s)$)");
    static const QRegularExpression launch(QStringLiteral(
        R"(^(?:start|run|launch) (?:(?:the |my )?search (?:with|using) |(?:a |the )?))")
        +strategy+QStringLiteral(R"((?: search)?(?:,? (?:to minimize|minimizing|for(?: the smallest)?))? )")
        +distance+clock);
    static const QRegularExpression closest(QStringLiteral(
        R"(^(?:start|run|launch) (?:a |the )?)")+strategy+QStringLiteral(
        R"((?: search)? to get as close to (?:the )?finish as possible)")+clock);
    static const QRegularExpression named(QStringLiteral(
        R"(^(?:start|run|launch) (?:a |the )?finish[- ]distance search (?:using|with) )")+strategy+clock);
    auto m=bare.match(text);
    if(!m.hasMatch() && text.contains(QLatin1String("basic"))) {
        m=launch.match(text);
        if(!m.hasMatch() && text.contains(QLatin1String(" as close ")))m=closest.match(text);
        if(!m.hasMatch() && text.contains(QLatin1String("distance search")))m=named.match(text);
    }
    if(!m.hasMatch())return {};
    const auto unit=m.captured(2);
    const auto scale=unit==QLatin1String("ms") || unit.startsWith(QLatin1String("millisecond"))?1.:1000.;
    const auto value=m.captured(1).toDouble()*scale;
    const auto at=std::round(value);
    if(at<10 || at>36000000 || std::abs(at-value)>1e-6 || std::fmod(at,10.)!=0)
        return refuse(QStringLiteral("Use a positive time on the race's 10 ms clock."),"invalid");
    return program(QJsonArray{
        QJsonObject{{"capability","setup.distance_to_finish_v1"},{"args",QJsonObject{{"at_ms",at}}}},
        intentStep(LocalIntent{A::Start})});
}
// A long checkpoint/search/watch utterance is an atomic plan, not a
// pile of standalone commands. Don't exhaust the ordinary program parser
// trying each possible command/partition before checking the plan grammar.
// Short marker seeks, input-window edits and replay-open sequences still
// go through their more precise standalone routing.
bool ExplicitCheckpointSearchPlan(const QString &text) {
    if (text.size()<90 || text.size()>750) return false;
    const auto has=[&text](const char *part){return text.contains(QLatin1String(part),Qt::CaseInsensitive);};
    return (has("checkpoint") || has("check point")) && (has("modify") || has("change inputs") || has("modification") ||
           has("input window") || has("mutations")) &&
           (has("speed") || has("velocity")) &&
           (has("start") || has("launch") || has("run ")) &&
           (has("ping") || has("notify") || has("alert me") || has("tell me"));
}

// The command field (LocalControl::submit, unchanged order).
QJsonObject decideTyped(const QString &said)
{
    const QString text = ExactDomainSurface(WithoutAudience(said));
    if (IsNarration(text)) return narrated();
    if (QString rest; ToSomeoneElse(text, &rest)) return addressedElsewhere(rest);
    if (QString rest; Reported(text, &rest)) return addressedElsewhere(rest);
    if(const auto exact=DistanceAtTime(text))return *exact;
    if (const auto question = language::ClarifyStructure(text); !question.isEmpty()) return clarify(question);
    const bool atomicPlan=ExplicitCheckpointSearchPlan(text);
    if (atomicPlan) {
        const auto plan=ParseLocalSearchPlan(text);
        if (plan.plan) return planAnswer(*plan.plan);
        if (plan.state!=PlanParseState::Other) return refuse(plan.problem,"blocked");
    }
    QString problem;
    const auto intent = parseCommand(text, problem);
    if (!atomicPlan && (!intent || (intent->action != A::PassWindow && !intent->openedReplaySeek))) {
        const auto plan = ParseLocalSearchPlan(text);
        if (plan.plan) return planAnswer(*plan.plan);
        if (plan.state != PlanParseState::Other) return refuse(plan.problem, "blocked");
    }
    if (!intent) {
        // A compound request: one program, applied all or nothing.
        QString programProblem;
        if (const auto p = ParseProgramOnce(text, programProblem)) return IsQuestion(text) && writtenQuestion(text) && ProgramChanges(*p) ? asked() : programAnswer(*p);
        if (programProblem.startsWith(QLatin1String("Say if this is a scoring-time rule.")) || IsLocalProgramOrderProblem(programProblem) ||
            IsLocalWindowOffsetProblem(programProblem))
            return IsQuestion(text) ? asked() : refuse(programProblem,"blocked");
        if (const auto p = rewrittenProgram(text)) return IsQuestion(text) && writtenQuestion(text) && ProgramChanges(*p) ? asked() : programAnswer(*p);
        // A viewer request in free word order ("play it back at half speed"): the command its value names.
        if (const QString viewer = LocalViewerCanonical(text); !viewer.isEmpty()) {
            QString again;
            if (const auto v = ParseLocalIntent(viewer, again)) return intentAnswer(*v);
        }
        if (const auto question = language::ClarifyCommand(text); !question.isEmpty()) return clarify(question);
        if (problem == QStringLiteral("Give each setting change separately.")) return refuse(problem, "blocked");
        // A specific reason of the command parser ("just for the current run", "every 500 attempts") beats the
        // program parser's "I did not understand".
        const bool specific = !problem.isEmpty() && !problem.startsWith(QLatin1String("No match")) &&
                              !problem.startsWith(QLatin1String("I did not understand"));
        return refuse(specific || programProblem.isEmpty() || programProblem == QStringLiteral("A single command.") ? problem
                                                                                                                 : programProblem,
                      "invalid");
    }
    if (IsQuestion(text) && Changes(intent->action)) return asked();
    if (VerblessReviewed(text, intent->action)) return verbless();
    return intentAnswer(*intent);
}

// A spoken final (LocalControl::speech, unchanged order). Whether the text is applied, offered or
// only proposed follows the engine's evidence and the action's safety class, as before.
QJsonObject decideSpeech(const LocalVoiceInput &in, const LocalSearchPlan *confirmedPlan=nullptr)
{
    const QString text = ExactDomainSurface(WithoutAudience(in.text));
    if (IsNarration(text)) return narrated();
    if (QString rest; ToSomeoneElse(text, &rest)) return addressedElsewhere(rest);
    if (QString rest; Reported(text, &rest)) return addressedElsewhere(rest);
    if (const auto question = language::ClarifyStructure(text); !question.isEmpty()) return clarify(question);
    const double confidence = in.confidence;
    const bool calibrated = std::isfinite(confidence) && confidence >= .92 && confidence <= 1.;
    if (confirmedPlan) {
        // Already parsed completely and compared against the in-margin
        // acoustic readings. Keep the final evidence gate, but don't
        // reinterpret the whole plan as a possible standalone command.
        if (calibrated || (in.nativeFinal && in.stable)) return planAnswer(*confirmedPlan);
        auto r=refuse(kNoPlan,"blocked");
        r.insert("restore_preview",true);
        return r;
    }
    const bool atomicPlan=ExplicitCheckpointSearchPlan(text);
    if (atomicPlan) {
        const auto plan=ParseLocalSearchPlan(text);
        if (in.previewStaged || plan.state!=PlanParseState::Other) {
            if (plan.plan && (calibrated || (in.nativeFinal && in.stable))) return planAnswer(*plan.plan);
            auto r=refuse(plan.problem.isEmpty()?kNoPlan:plan.problem,"blocked");
            r.insert(QStringLiteral("restore_preview"),true);
            return r;
        }
    }
    QString problem;
    const auto intent = parseCommand(text, problem);
    const bool pureView = intent && (LocalActionEffect(intent->action) == LocalEffect::Read ||
                                     LocalActionEffect(intent->action) == LocalEffect::View);
    // A native final of the engine is accepted: what it heard is checked against its own N-best readings before
    // (a disagreement never reaches this), destructive commands still ask for confirmation in the app, and requiring
    // a repeated partial left almost every spoken change as a proposal (2 of 252 real clips were "stable").
    (void)pureView;
    const bool accepted = calibrated || in.nativeFinal;
    if(const auto exact=DistanceAtTime(text)) {
        if (in.previewStaged) {
            auto r=refuse(QStringLiteral("The staged checkpoint plan changed. Nothing ran."),"blocked");
            r.insert("restore_preview",true);
            return r;
        }
        return accepted?*exact:proposal();
    }
    if (intent && IsQuestion(text) && Changes(intent->action)) return asked();
    if (intent && VerblessReviewed(text, intent->action)) return verbless();
    // Standalone windows have their own final, independently checked text route.
    if (!atomicPlan && (in.previewStaged || ((!intent || (intent->action != A::PassWindow && !intent->openedReplaySeek)) &&
        text.contains(QLatin1String("checkpoint"), Qt::CaseInsensitive) && text.size() > 45))) {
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
        if (const auto p = ParseProgramOnce(text, programProblem)) return IsQuestion(text) && writtenQuestion(text) && ProgramChanges(*p) ? asked() : programAnswer(*p);
        if (programProblem.startsWith(QLatin1String("Say if this is a scoring-time rule.")) || IsLocalProgramOrderProblem(programProblem) ||
            IsLocalWindowOffsetProblem(programProblem))
            return IsQuestion(text) ? asked() : refuse(programProblem,"blocked");
        if (const auto p = rewrittenProgram(text)) return IsQuestion(text) && writtenQuestion(text) && ProgramChanges(*p) ? asked() : programAnswer(*p);
        // A viewer request in free word order ("play it back at half speed"): the command its value names.
        if (const QString viewer = LocalViewerCanonical(text); !viewer.isEmpty()) {
            QString again;
            if (const auto v = ParseLocalIntent(viewer, again)) return intentAnswer(*v);
        }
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
    // A refusal with its own reason (negated, hypothetical, a question back, a value it cannot take) keeps it; only
    // words that are no command at all get "not understood" and the closest command.
    if (!intent && accepted && !problem.isEmpty() && !problem.startsWith(QLatin1String("No match")) &&
        !problem.startsWith(QLatin1String("I did not understand")))
        return refuse(problem, "invalid");
    if (!intent) return accepted ? notUnderstood(text) : proposal();
    if (IsQuestion(text) && Changes(intent->action)) return asked();
    if (VerblessReviewed(text, intent->action)) return verbless();
    if (!accepted) return proposal();
    return intentAnswer(*intent);
}

// Bindings the app has done for this request (request.bindings): a reading's intent bound to the
// current run (or not). The loops below ask for exactly the intents they meet; one that the request
// does not have yet counts as not binding for this run and is listed, and the answer is then a
// "bind" request for all of them (the app binds them and asks again, in the same turn).
class Binder {
public:
    explicit Binder(const QJsonArray &bindings)
    {
        for (const QJsonValue &b : bindings) {
            const QJsonObject o = b.toObject();
            known_.insert(QJsonDocument(o.value(QLatin1String("intent")).toObject()).toJson(QJsonDocument::Compact),
                          o.value(QLatin1String("bound")));
        }
    }
    std::optional<LocalIntent> operator()(const LocalIntent &intent)
    {
        const QJsonObject codec = EncodeLocalIntent(intent);
        const QByteArray key = QJsonDocument(codec).toJson(QJsonDocument::Compact);
        const auto it = known_.constFind(key);
        if (it == known_.cend()) {
            if (!asked_.contains(key)) { asked_.insert(key); missing_.append(codec); }
            return std::nullopt;
        }
        if (!it->isObject()) return std::nullopt;
        return DecodeLocalIntent(it->toObject(), nullptr);
    }
    const QJsonArray &missing() const { return missing_; }

private:
    QHash<QByteArray, QJsonValue> known_;
    QSet<QByteArray> asked_;
    QJsonArray missing_;
};

QJsonObject readingsAnswer(const char *status, const QJsonObject &fields = {})
{
    QJsonObject r = fields;
    r.insert(QStringLiteral("kind"), r.value(QLatin1String("kind")).toString(QStringLiteral("none")));
    r.insert(QStringLiteral("status_hint"), QLatin1String(status));
    return r;
}

// The engine's readings of one spoken final (offerSpeechAlternatives / resolveSpeechAlternatives,
// unchanged): agreement after binding, else a card of the readings, a seek that is the same in every
// reading, or the disagreement. "rank_only": the agreement step alone (resolveSpeechAlternatives).
QJsonObject decideReadings(const QJsonObject &request)
{
    Binder bind(request.value(QLatin1String("bindings")).toArray());
    const auto live = [&](const LocalIntent &v) { return bind(v); };
    const QString witness = request.value(QLatin1String("transcript")).toString();
    const QJsonArray rows = request.value(QLatin1String("alternatives")).toArray();
    const bool rankOnly = request.value(QLatin1String("rank_only")).toBool();
    const bool permitNavigation = request.value(QLatin1String("permit_navigation")).toBool();
    const auto answer = [&](QJsonObject r) {
        if (!bind.missing().isEmpty()) return QJsonObject{{"kind", "bind"}, {"intents", bind.missing()}};
        return r;
    };
    if (rows.isEmpty() || rows.size() > 12)
        return answer(readingsAnswer("blocked", {{"kind", "refuse"}, {"reason", QStringLiteral("No valid alternative list.")}}));
    QList<SpeechHypothesis> readings;
    for (const QJsonValue &row : rows) {
        const QJsonObject v = row.toObject();
        // A score that is a number but not finite (JSON has no infinity) is "nonfinite": the ranking
        // then refuses the list, as it did with the number itself.
        const bool nonfinite = v.value(QLatin1String("nonfinite")).toBool();
        if ((!v.value(QLatin1String("logprob")).isDouble() && !nonfinite) || !v.value(QLatin1String("text")).isString())
            return answer(readingsAnswer("blocked", {{"kind", "refuse"}, {"reason", QStringLiteral("Invalid hypothesis.")}}));
        readings.append({v.value(QLatin1String("text")).toString(),
                         nonfinite ? std::numeric_limits<double>::infinity() : v.value(QLatin1String("logprob")).toDouble()});
    }
    const NBestDecision choice = RankHypotheses(readings, live, witness);
    if (choice.status == NBestStatus::Consensus)
        return answer(readingsAnswer("agree", {{"chosen_text", choice.text},
                                               {"command", QString::fromLatin1(LocalActionId(choice.intent->action))},
                                               {"witness_agreed", choice.witnessAgreed}}));
    if (choice.status != NBestStatus::Disagreement || rankOnly)
        return answer(readingsAnswer(choice.status == NBestStatus::Disagreement ? "disagree" : "unsupported",
                                     {{"reason", choice.reason}}));
    BeamChoices choices = InspectBeamChoices(readings, live);
    if (choices.withdrawal || choices.entries.isEmpty())
        return answer(readingsAnswer("disagree", {{"reason", choice.reason}}));
    if (permitNavigation && choices.navigation) {
        // A contradictory native witness on a different action isn't a navigation-only ambiguity.
        QString why;
        const auto corroborates = ParseLocalIntent(witness, why);
        if (corroborates && corroborates->action == choices.entries.first().intent.action && live(*corroborates))
            return answer(readingsAnswer("navigate", {{"chosen_text", choices.entries.first().text}}));
    }
    // A genuinely different independent reading belongs to the card too; it has no comparable beam
    // score, so is not allowed to displace rank 1.
    if (!witness.isEmpty()) {
        QString why;
        const auto w = ParseLocalIntent(witness, why);
        const auto bound = w ? live(*w) : std::nullopt;
        if (bound && std::none_of(choices.entries.begin(), choices.entries.end(), [&](const BeamChoice &c) {
                return c.intent.action == bound->action && c.intent.integer == bound->integer &&
                       c.intent.argument == bound->argument && c.intent.optionValue == bound->optionValue;
            })) {
            const BeamChoices extra = InspectBeamChoices({{witness, 0.}}, live);
            if (!extra.entries.isEmpty() && choices.entries.size() < 12) choices.entries << extra.entries.first();
        }
    }
    QJsonArray options;
    for (const BeamChoice &c : choices.entries)
        options.append(QJsonObject{{"label", c.text},
                                   {"steps", QJsonArray{intentStep(c.parsed.value_or(c.intent))}},
                                   {"bound", EncodeLocalIntent(c.intent)},
                                   {"numbers", QJsonArray::fromStringList(c.numbers)}});
    return answer(QJsonObject{{"kind", "clarify"},
                              {"question", choices.numericOnly ? QStringLiteral("Which number?") : QStringLiteral("Which command?")},
                              {"options", options},
                              {"status_hint", "choices"},
                              {"allow_default", choices.topGrounded},
                              {"unavailable", choices.unavailable}});
}

// These intents cannot use the ordinary single-action live binder. If all
// near hypotheses are unavailable there, generic speech falls back to the
// primary text. Resolve their semantic agreement *before* that fallback.
std::optional<QJsonObject> DecideScopedSpeech(const QJsonObject &request,const LocalVoiceInput &in) {
    const auto replayCue=[](const QString &t) {
        if (t.size()>256) return false;
        static const QRegularExpression marker(R"(\b(?:checkpoint|check point|pick ?up|finish|cp[0-9]*)\b)",
                                                QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression action(R"(\b(?:play|resume|window|modification|changes|inputs?|passes|open|load)\b)",
                                                QRegularExpression::CaseInsensitiveOption);
        return marker.match(t).hasMatch() && action.match(t).hasMatch();
    };
    const auto absoluteCue=[](const QString &t) {
        // Only a named input modification interval. The search horizon,
        // playback clock and a Box creation are different effects.
        if (t.size()>180 || t.contains(QLatin1String("box"),Qt::CaseInsensitive)) return false;
        static const QRegularExpression shape(R"(\b(?:input(?:[ -](?:modification|edit))? (?:window|changes|modifications|time ?frame)|(?:pass(?: modification)?|mutation|modification) (?:window|time ?frame)|(?:change|modify|alter) (?:my |the )?inputs?)\b.*\b(?:from|between|to|through|until|till)\b)",
                                              QRegularExpression::CaseInsensitiveOption);
        return shape.match(t).hasMatch();
    };
    const auto postureCue=[](const QString &t) {
        if (t.size()>170) return false;
        static const QRegularExpression cue(
            R"(\b(?:upside down|right side up|belly up|inverted|upright|up (?:direction|vector|axis)|(?:flipped|rolled) (?:onto|on to) (?:its|the) roof|on its roof)\b)",
            QRegularExpression::CaseInsensitiveOption);
        return cue.match(t).hasMatch();
    };
    const auto restartCue=[](const QString &t) {
        if (t.size()>145) return false;
        static const QRegularExpression cue(
            R"(\b(?:auto ?restarts?|automatic restarts?|restart|start over|start a new search cycle)\b)",
            QRegularExpression::CaseInsensitiveOption);
        return cue.match(t).hasMatch();
    };
    const auto relativeCue=[](const QString &t) {
        if (t.size()>145) return false;
        static const QRegularExpression cue(
            R"(\b(?:rewind|earlier than|later than|go back|jump back)\b|\b(?:go|jump|skip|seek)(?: to)? [+-][0-9.])",QRegularExpression::CaseInsensitiveOption);
        return cue.match(t).hasMatch();
    };
    const auto historyCue=[](const QString &t) {
        if (t.size()>145 || !(t.contains("settings",Qt::CaseInsensitive) || t.contains("setup",Qt::CaseInsensitive))) return false;
        static const QRegularExpression selection(
            R"(\b(?:selected|highlighted) (?:[a-z]+ ){0,2}(?:result|row|run)\b)",QRegularExpression::CaseInsensitiveOption);
        return selection.match(t).hasMatch();
    };
    const auto pickupComparisonCue=[](const QString &t) {
        return t.size()<=175 && t.contains("history",Qt::CaseInsensitive) &&
            t.contains("comparison car",Qt::CaseInsensitive);
    };
    const auto scoringCue=[](const QString &t) {
        if (LooksLikeLocalNumericScope(t))return true;
        if(t.size()>390) return false;
        static const QRegularExpression head(R"(^(?:at scoring|at evaluation|when scoring|if |when |whenever ))",
                                              QRegularExpression::CaseInsensitiveOption);
        return (t.contains("at scoring",Qt::CaseInsensitive) || t.contains("at evaluation",Qt::CaseInsensitive) ||
                t.contains("when scoring",Qt::CaseInsensitive)) && head.match(t).hasMatch();
    };
    const auto choices=request.value("alternatives").toArray();
    const auto numberedFirst=[](const QString &t) {
        if (t.size()>170 || !t.contains(QLatin1String("pick"),Qt::CaseInsensitive) ||
            (!t.contains(QLatin1String("first"),Qt::CaseInsensitive) && !t.contains(QLatin1String("1st"),Qt::CaseInsensitive)))return false;
        static const QRegularExpression marker(R"(\b(?:checkpoint|check point|cp[0-9]*)\b)",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression first(R"(\b(?:first|1st) pick(?:[ -])?up\b)",QRegularExpression::CaseInsensitiveOption);
        return marker.match(t).hasMatch() && first.match(t).hasMatch();
    };
    bool checkNamed=numberedFirst(in.text);
    if (!checkNamed && std::any_of(choices.begin(),choices.end(),[&](const QJsonValue &row){
        return numberedFirst(row.toObject().value("text").toString());
    })) {
        double bestNamed=-std::numeric_limits<double>::infinity();
        for (const auto &row:choices) {
            const auto rank=row.toObject().value("logprob");
            if (rank.isDouble() && std::isfinite(rank.toDouble()))bestNamed=std::max(bestNamed,rank.toDouble());
        }
        checkNamed=std::any_of(choices.begin(),choices.end(),[&](const QJsonValue &row) {
            const auto o=row.toObject();const auto rank=o.value("logprob");
            return rank.isDouble() && std::isfinite(rank.toDouble()) && rank.toDouble()>=bestNamed-3. &&
                numberedFirst(o.value("text").toString());
        });
    }
    const auto namedSeekCue=[&](const QString &t) {
        if (!checkNamed || t.size()>170)return false;
        static const QRegularExpression move(R"(\b(?:seek|jump|skip|go|move|take|put|set|bring)\b)",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression marker(R"(\b(?:checkpoint|check point|cp[0-9]*|pickup|finish)\b)",QRegularExpression::CaseInsensitiveOption);
        return move.match(t).hasMatch() && marker.match(t).hasMatch();
    };
    const auto hasShape=[&](const QString &t) {
        return namedSeekCue(t)||replayCue(t)||absoluteCue(t)||postureCue(t)||restartCue(t)||relativeCue(t)||historyCue(t)||pickupComparisonCue(t)||scoringCue(t);
    };
    const bool primaryCue=hasShape(in.text);
    if (!primaryCue && (choices.size()>12 || std::none_of(choices.begin(),choices.end(),[&](const QJsonValue &v){
            return hasShape(v.toObject().value("text").toString());
        }))) return std::nullopt;

    const auto meaning=[&](const QString &text)->QString {
        QString problem;
        const auto surface=ExactDomainSurface(text);
        if (namedSeekCue(text) && !IsQuestion(surface) && !IsNarration(surface)) {
            const auto marker=parseCommand(surface,problem);
            if (marker && marker->action==A::Seek && marker->replayEvent &&
                marker->replayEvent->kind==ReplayEventKind::Number)
                return QStringLiteral("named-seek:")+QString::fromUtf8(QJsonDocument(EncodeLocalIntent(*marker)).toJson(QJsonDocument::Compact));
        }
        if (replayCue(text)) {
            const auto intent=ParseLocalIntent(surface,problem);
            if (intent && (intent->openedReplaySeek || intent->passWindow ||
                            intent->replayFollowup!=LocalReplayFollowup::None))
                return QStringLiteral("replay:")+QString::fromUtf8(QJsonDocument(EncodeLocalIntent(*intent)).toJson(QJsonDocument::Compact));
        }
        if (restartCue(text) && !IsQuestion(surface) && !IsNarration(surface)) {
            const auto intent=parseCommand(surface,problem);
            if (intent && (intent->action==A::RestartOnStall || intent->action==A::RestartEvery ||
                           intent->action==A::RestartAfterAttempts))
                return QStringLiteral("restart:")+QString::number(static_cast<int>(intent->action))+u'/' +
                       QString::number(intent->integer);
        }
        if (relativeCue(text) && !IsQuestion(surface) && !IsNarration(surface)) {
            const auto intent=parseCommand(surface,problem);
            if (intent && intent->action==A::Rewind)
                return QStringLiteral("relative-rewind:")+QString::number(intent->integer);
            if (intent && intent->action==A::Seek && !intent->replayEvent) {
                static const QRegularExpression relative(R"(^([+-])(\d{1,6}(?:\.\d{1,4})?|\.\d{1,4})\s*(ms|s)?$)");
                if (const auto m=relative.match(intent->argument);m.hasMatch()) {
                    const double v=m.captured(2).toDouble()*(m.captured(3)=="ms"?1.:1000.);
                    const double ms=std::round(v);
                    if (ms>0 && ms<=600000. && std::abs(v-ms)<1e-8 && std::fmod(ms,10.)==0)
                        return QStringLiteral("relative-seek:")+m.captured(1)+QString::number(static_cast<int>(ms));
                }
            }
        }
        if (historyCue(text) && !IsQuestion(surface) && !IsNarration(surface)) {
            const auto intent=parseCommand(surface,problem);
            if (intent && intent->action==A::UseHistorySetup) return QStringLiteral("history:use-setup");
        }
        if (pickupComparisonCue(text) && !IsNarration(surface)) {
            const auto intent=parseCommand(surface,problem);
            if (intent && intent->action==A::CompareFirstPickup &&
                intent->pickupReference==LocalPickupReference::LoadedComparisonCar)
                return QStringLiteral("comparison:first-loaded-history");
        }
        if (scoringCue(text) && !writtenQuestion(text) && !IsQuestion(surface) && !IsNarration(surface)) {
            const auto rule=ParseProgramOnce(surface,problem);
            if (rule && rule->steps.size()==1 && rule->steps.front().kind=="condition") {
                const auto expr=rule->steps.front().fields.value("expr").toString();
                if(!expr.isEmpty()) return QStringLiteral("scoring:")+expr;
            }
        }
        const bool absolute=absoluteCue(text), posture=postureCue(text);
        if (!absolute && !posture) return {};
        const auto program=ParseProgramOnce(surface,problem);
        if (!program || program->steps.empty()) return {};
        if (posture && program->steps.size()<=3 && !IsQuestion(surface) && !IsNarration(surface)) {
            QStringList conditions;
            bool vertical=false;
            for (const auto &step:program->steps) {
                if (step.kind!="condition") { conditions.clear(); break; }
                const auto expr=step.fields.value("expr").toString();
                if (expr.isEmpty()) { conditions.clear(); break; }
                vertical=vertical || (expr.contains("deg(car.roll)") && expr.contains("deg(car.pitch)"));
                conditions << expr;
            }
            // Separate native condition steps are conjoined; the order
            // of those whole clauses isn't a change in meaning.
            if (vertical && !conditions.empty()) {
                std::sort(conditions.begin(),conditions.end());
                return QStringLiteral("posture:")+conditions.join(u'\n');
            }
        }
        if (!absolute || program->steps.size()>2) return {};
        QJsonObject typed;
        for (const auto &step:program->steps) {
            if (step.kind=="window" && !typed.contains("from_ms")) {
                const auto lo=step.fields.value("from_s"), hi=step.fields.value("to_s");
                if (!lo.isDouble() || !hi.isDouble()) return {};
                // Normalize equivalent seconds/milliseconds to verified
                // native ticks, not floating-point lexical equality.
                const double a=std::round(lo.toDouble()*1000.), b=std::round(hi.toDouble()*1000.);
                if (!(a>=0. && a<b && b<=7200000.) ||
                    std::fmod(a,10.)!=0 || std::fmod(b,10.)!=0) return {};
                typed.insert("from_ms",int(a));
                typed.insert("to_ms",int(b));
            } else if (step.kind=="condition" && !typed.contains("condition")) {
                const auto condition=step.fields.value("expr").toString();
                if (condition.isEmpty()) return {};
                typed.insert("condition",condition);
            } else return {};
        }
        if (!typed.contains("from_ms")) return {};
        return QStringLiteral("window:")+QString::fromUtf8(QJsonDocument(typed).toJson(QJsonDocument::Compact));
    };
    const auto primary=primaryCue?meaning(in.text):QString{};
    const auto disagree=[&in](const QString &heard) {
        auto r=refuse(heard.startsWith("named-seek:")
            ?QStringLiteral("The readings disagree about which numbered checkpoint or offset. Nothing changed.")
            :heard.startsWith("window:")
            ?QStringLiteral("The readings disagree about the input interval or condition. Nothing changed.")
            :heard.startsWith("posture:")
                ?QStringLiteral("The readings disagree about the car's orientation or another condition. Nothing changed.")
                :heard.startsWith("restart:")
                    ?QStringLiteral("The readings disagree about when to restart. Nothing changed.")
                    :heard.startsWith("relative-")
                        ?QStringLiteral("The readings disagree about how far to move the replay. Nothing changed.")
                        :heard.startsWith("history:")
                            ?QStringLiteral("The readings disagree about what to do with the History result. Nothing changed.")
                            :heard.startsWith("comparison:")
                                ?QStringLiteral("The readings disagree about which split or runs to compare.")
                                :heard.startsWith("scoring:")
                                    ?QStringLiteral("The readings disagree about the scoring rule. Nothing changed.")
                                    :QStringLiteral("The readings disagree about the replay or its follow-up. Nothing changed."),"disagree");
        if (in.previewStaged) r.insert("restore_preview",true);
        return r;
    };
    if (choices.size()>12) return primary.isEmpty()?std::nullopt:std::make_optional(disagree(primary));
    double best=-std::numeric_limits<double>::infinity();
    for (const auto &row:choices) {
        const auto o=row.toObject();
        const auto rank=o.value("logprob");
        if (!rank.isDouble() || !std::isfinite(rank.toDouble()) || !o.value("text").isString())
            return primary.isEmpty()?std::nullopt:std::make_optional(disagree(primary));
        best=std::max(best,rank.toDouble());
    }
    QSet<QString> verified;
    int different=0;
    for (const auto &row:choices) {
        const auto o=row.toObject();
        if (o.value("logprob").toDouble()<best-3.) continue;
        const auto text=o.value("text").toString();
        if (text==in.text || verified.contains(text)) continue;
        verified.insert(text);
        if (primary.isEmpty()) {
            if (hasShape(text)) {
                if (const auto heard=meaning(text);!heard.isEmpty()) return disagree(heard);
            }
        } else if (++different>2 || !hasShape(text) || meaning(text)!=primary) {
            return disagree(primary);
        }
    }
    if (!primary.isEmpty()) return decideSpeech(in);
    return std::nullopt;
}

// An unavailable pass group still contributes acoustic evidence. The
// native binder may have no matches for steering, for example; that is
// not permission to commit the other reading's brake edits.
std::optional<QJsonObject> UnsettledPassSpeech(const QJsonObject &request,const LocalVoiceInput &in,bool redundantCard) {
    const auto cue=[](const QString &text) {
        if (text.size()>140) return false;
        static const QRegularExpression domain(
            R"(\b(?:pass(?:es)?|modifiers?|inputs?)\b)",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression channel(
            R"(\b(?:brake|steering|accelerat(?:e|ion)|gas)\b)",QRegularExpression::CaseInsensitiveOption);
        return domain.match(text).hasMatch() && channel.match(text).hasMatch();
    };
    const auto meaning=[&](const QString &text) -> QString {
        if (!cue(text) || IsQuestion(text) || IsNarration(text)) return {};
        QString problem,rest;
        if (ToSomeoneElse(text,&rest) || Reported(text,&rest)) return {};
        const auto cmd=parseCommand(ExactDomainSurface(text),problem);
        if (!cmd || (cmd->action!=A::PassEnable && cmd->action!=A::PassDisable)) return {};
        // Native mutation cares about direction, access, channel, and
        // the exclusion's ordinal domain. Argument is a display label.
        return QString::number(static_cast<int>(cmd->action))+u'/' +
               QString::number(static_cast<int>(cmd->predicate.channel))+u'/' +
               QString::number(static_cast<int>(cmd->predicate.access))+u'/' +
               QString::number(cmd->integer);
    };
    const auto choices=request.value("alternatives").toArray();
    const auto primary=meaning(in.text);
    const auto disagreement=[&] {
        auto r=refuse(QStringLiteral("The readings disagree about which passes to change. Nothing changed."),"disagree");
        if (in.previewStaged) r.insert("restore_preview",true);
        return r;
    };
    if (choices.size()>12) return primary.isEmpty()?std::nullopt:std::make_optional(disagreement());
    double best=-std::numeric_limits<double>::infinity();
    for (const auto &row:choices) {
        const auto o=row.toObject();
        const auto rank=o.value("logprob");
        if (!rank.isDouble() || !std::isfinite(rank.toDouble()) || !o.value("text").isString())
            return primary.isEmpty()?std::nullopt:std::make_optional(disagreement());
        best=std::max(best,rank.toDouble());
    }
    QSet<QString> verified;
    for (const auto &row:choices) {
        const auto o=row.toObject();
        if (o.value("logprob").toDouble()<best-3.) continue;
        const auto text=o.value("text").toString();
        if (text==in.text || verified.contains(text)) continue;
        if (verified.size()>=2) {
            if (!primary.isEmpty() || cue(text)) return disagreement();
            continue;
        }
        // Scope the extra parse to this lane; the ordinary command
        // binder remains responsible for complete unrelated readings.
        if (primary.isEmpty() && !cue(text)) continue;
        verified.insert(text);
        if (meaning(text)!=primary) return disagreement();
    }
    // The generic binder compares raw number words as well as native
    // arguments. An explicit "first matching one" and "first matching
    // pass" can consequently form a card containing only one valid
    // choice. Remove that extra step only with independent agreement.
    if (redundantCard && !primary.isEmpty() && !verified.isEmpty()) return decideSpeech(in);
    return {};
}

// A spoken final with the engine's N-best readings (interface Change 4): the whole decision is the module's.
// The readings settle the text (agreement, a card of real alternatives, a seek every reading names, or a
// disagreement); then the final is accepted when the readings agree (policy 1: a native final whose N-best
// readings within the margin are one command), else it is decided as before. Bind rounds as for "readings".
QJsonObject GuardWriteAgreement(QJsonObject answer,const QJsonObject &request,const LocalVoiceInput &in);

QJsonObject decideSpokenFinal(const QJsonObject &request, const LocalVoiceInput &in)
{
    // A long composed plan is not a single 256-character hypothesis.
    // Check plausible acoustic competitors before falling back to the
    // stable primary final. Never let a disagreeing number or device
    // sneak through that single-command fallback.
    const auto planSurface=in.text.size()>=90 &&
        (in.text.contains(QLatin1String("checkpoint"),Qt::CaseInsensitive) ||
         in.text.contains(QLatin1String("check point"),Qt::CaseInsensitive))?
        ExactDomainSurface(WithoutAudience(in.text)):QString{};
    const auto primary = planSurface.isEmpty()?std::optional<LocalSearchPlan>{}:ParseLocalSearchPlan(planSurface).plan;
    if (primary) {
        const auto hypotheses=request.value("alternatives").toArray();
        const auto conflict=[] {
            return QJsonObject{{"kind","refuse"},{"status_hint","disagree"},
                {"reason",QStringLiteral("The readings disagree about this search plan. Nothing ran.")},
                {"restore_preview",true}};
        };
        if (hypotheses.size()>12) return conflict();
        double best=-std::numeric_limits<double>::infinity();
        for (const auto &row : hypotheses) {
            const auto o=row.toObject();
            const auto score=o.value("logprob");
            if (o.value("nonfinite").toBool() || !score.isDouble() || !std::isfinite(score.toDouble()) || !o.value("text").isString()) return conflict();
            best=std::max(best,score.toDouble());
        }
        int repairedReadings=0;
        for (const auto &row : hypotheses) {
            const auto o=row.toObject();
            if (o.value("logprob").toDouble()<best-3.) continue;
            const auto witness=o.value("text").toString();
            if (witness.trimmed().isEmpty()) return conflict();
            if (witness==in.text) continue;
            // Each complete plan already named the only supported strategy
            // and execution device. Compare the typed fields directly; the
            // independent repair path is for incomplete readings only.
            if (const auto other=ParseLocalSearchPlan(witness).plan) {
                if (primary->checkpoint!=other->checkpoint ||
                    primary->modificationStartMs!=other->modificationStartMs ||
                    primary->minimumWorldY!=other->minimumWorldY ||
                    std::abs(primary->improvementKph-other->improvementKph)>1e-10 ||
                    primary->attemptsLimit!=other->attemptsLimit) return conflict();
            } else if (++repairedReadings>3 || !ConfirmLocalSearchSpeech(planSurface,witness)) return conflict();
        }
        return decideSpeech(in,&*primary);
    }
    // A finish-distance plan bypasses the catalog's single-action binder,
    // but that is not permission to launch at the primary reading's time.
    // Compare the entire transaction for each plausible acoustic reading.
    const auto distance=in.text.contains(QLatin1String("finish"),Qt::CaseInsensitive)?
        DistanceAtTime(ExactDomainSurface(WithoutAudience(in.text))):std::nullopt;
    if (distance && distance->value("kind").toString()=="program") {
        const auto conflict=[&in] {
            auto r=refuse(QStringLiteral("The readings disagree about the finish-distance search. Nothing ran."),"disagree");
            if (in.previewStaged) r.insert("restore_preview",true);
            return r;
        };
        const auto readings=request.value("alternatives").toArray();
        if (readings.size()>12) return conflict();
        double best=-std::numeric_limits<double>::infinity();
        for (const auto &row:readings) {
            const auto o=row.toObject();
            const auto score=o.value("logprob");
            if (o.value("nonfinite").toBool() || !score.isDouble() || !std::isfinite(score.toDouble()) || !o.value("text").isString()) return conflict();
            best=std::max(best,score.toDouble());
        }
        QSet<QString> verified;
        const auto expected=distance->value("steps");
        for (const auto &row:readings) {
            const auto o=row.toObject();
            if (o.value("logprob").toDouble()<best-3.) continue;
            const auto text=o.value("text").toString();
            if (text==in.text || verified.contains(text)) continue;
            // Bare and explicit launches agree only with the same bound
            // transaction, not a question, setup-only reading, or quote.
            if (writtenQuestion(text) || IsQuestion(text)) return conflict();
            const auto other=DistanceAtTime(text);
            if (!other || other->value("kind").toString()!="program" ||
                other->value("steps")!=expected) return conflict();
            verified.insert(text);
        }
        return decideSpeech(in);
    }
    if (const auto ordered=DecideScopedSpeech(request,in)) return *ordered;
    // A standalone exact angle predicate isn't an action-catalog row.
    // In-margin alternatives must preserve its typed condition before
    // accepting a final, not fall back to a possibly opposite primary.
    // Apply the same rule to complete scoped geometry, where mishearing
    // an object's reference or dimensions would change the wrong target.
    static const QRegularExpression angleWord(R"(\b(?:roll|pitch|yaw)\b)",QRegularExpression::CaseInsensitiveOption);
    const bool checkAngle=in.text.size()<=100 && angleWord.match(in.text).hasMatch();
    const auto contains=[&in](const char *phrase) {
        return in.text.contains(QLatin1String(phrase),Qt::CaseInsensitive);
    };
    const bool checkGeometry=in.text.size()<=145 &&
        ((contains("where") && (contains("box") || contains("point") || contains("target"))) ||
         (contains("box") && contains("height") &&
          (contains("same") || contains("unchanged") || contains("without changing"))));
    if (checkAngle || checkGeometry) {
        const auto scopedMeaning=[checkAngle,checkGeometry](const QString &text) {
            QString problem;
            const auto one=ParseProgramOnce(ExactDomainSurface(text),problem);
            if (!one || one->steps.size()!=1) return QString{};
            const auto &step=one->steps.front();
            if (checkAngle && step.kind=="condition") {
                const auto expr=step.fields.value("expr").toString();
                if (angleWord.match(expr).hasMatch()) return expr;
            }
            if (checkGeometry && (step.kind=="target_translate_v1" || step.kind=="target_resize_v1"))
                return step.kind+u' '+QString::fromUtf8(QJsonDocument(step.fields).toJson(QJsonDocument::Compact));
            return QString{};
        };
        if (const auto expected=scopedMeaning(in.text);!expected.isEmpty()) {
            const bool geometry=expected.startsWith(QLatin1String("target_"));
            const auto conflict=[geometry] {
                return refuse(geometry?QStringLiteral("The readings disagree about the target or its dimensions. Nothing changed.")
                                      :QStringLiteral("The readings disagree about the angle condition. Nothing changed."),"disagree");
            };
            const auto choices=request.value("alternatives").toArray();
            if (choices.size()>12) return conflict();
            double best=-std::numeric_limits<double>::infinity();
            for (const auto &row:choices) {
                const auto o=row.toObject();
                const auto score=o.value("logprob");
                if (!score.isDouble() || !std::isfinite(score.toDouble()) || !o.value("text").isString())
                    return conflict();
                best=std::max(best,score.toDouble());
            }
            int different=0;
            QSet<QString> verified;
            for (const auto &row:choices) {
                const auto o=row.toObject();
                if (o.value("logprob").toDouble()<best-3.) continue;
                const auto heard=o.value("text").toString();
                if (heard==in.text || verified.contains(heard)) continue;
                if (++different>2 || heard.size()>(geometry?145:100) || scopedMeaning(heard)!=expected) return conflict();
                verified.insert(heard);
            }
            return decideSpeech(in);
        }
    }
    QJsonObject readings{{"transcript", in.text}, {"alternatives", request.value(QLatin1String("alternatives"))},
                         {"bindings", request.value(QLatin1String("bindings"))},
                         {"permit_navigation", !request.value("grounded_checkpoint_cue").toBool()},
                         {"rank_only", false}};
    const QJsonObject r = decideReadings(readings);
    const QString kind = r.value(QLatin1String("kind")).toString();
    if (kind == QLatin1String("bind")) return r;
    const bool redundantCard=kind==QLatin1String("clarify") && r.value("status_hint").toString()=="choices" &&
        r.value("options").toArray().size()==1 && r.value("allow_default").toBool() && r.value("unavailable").toInt(-1)==0;
    if (kind == QLatin1String("clarify") && !redundantCard) return r;
    if (const auto pass=UnsettledPassSpeech(request,in,redundantCard)) return *pass;
    if (kind == QLatin1String("clarify")) return r;
    const QString status = r.value(QLatin1String("status_hint")).toString();
    if (status == QLatin1String("agree")) {
        LocalVoiceInput agreed = in;
        agreed.text = r.value(QLatin1String("chosen_text")).toString();
        agreed.stable = true;  // the readings are the evidence
        QJsonObject out = decideSpeech(agreed);
        if (agreed.text != in.text) out.insert(QStringLiteral("text"), agreed.text);
        return GuardWriteAgreement(out,request,in);
    }
    if (status == QLatin1String("navigate")) {
        QJsonObject out = decideTyped(r.value(QLatin1String("chosen_text")).toString());
        out.insert(QStringLiteral("text"), r.value(QLatin1String("chosen_text")));
        return GuardWriteAgreement(out,request,in);
    }
    if (status == QLatin1String("disagree"))
        return QJsonObject{{"kind", "refuse"}, {"status_hint", "disagree"},
                           {"reason", QStringLiteral("I heard that more than one way: %1 Nothing ran.").arg(r.value(QLatin1String("reason")).toString())}};
    // Unavailable acoustic hypotheses still constrain a write.
    return GuardWriteAgreement(decideSpeech(in),request,in);
}

// Words answering a card (choiceResponse): the option they choose, a cancel, or why not. Voice
// answers need the engine's evidence: a native final or a calibrated confidence.
QJsonObject decideChoiceAnswer(const LocalVoiceInput &in, bool explicitOptionNumber = false)
{
    const LocalVoicePending &pending = *in.pending;
    QList<BeamChoice> choices;
    for (const QJsonValue &o : pending.options) {
        BeamChoice c;
        c.text = o.toObject().value(QLatin1String("label")).toString();
        for (const QJsonValue &n : o.toObject().value(QLatin1String("numbers")).toArray()) c.numbers << n.toString();
        choices << c;
    }
    const bool real = std::isfinite(in.confidence) && in.confidence > 0. && in.confidence <= 1.;
    const bool allowSelect = in.nativeFinal || (real && in.confidence >= .92);
    const bool allowCancel = in.nativeFinal || (real && in.confidence >= .50);
    const auto unrelated = [](const QString &why) {
        return QJsonObject{{"kind", "refuse"}, {"reason", why}, {"status_hint", "unrelated"}};
    };
    const ChoiceSelection answer = ResolveChoiceAnswer(in.text, choices, explicitOptionNumber);
    if (answer.action == ChoiceAnswer::Cancel && allowCancel)
        return QJsonObject{{"kind", "refuse"}, {"reason", QStringLiteral("Nothing changed.")}, {"status_hint", "cancelled"}};
    if (!allowSelect) return unrelated(QStringLiteral("Choose an option or cancel."));
    if (!pending.allowDefault && answer.genericDefault)
        return unrelated(QStringLiteral("The first reading is unavailable. Choose a specific option."));
    if (answer.action != ChoiceAnswer::Select || answer.index < 0 || answer.index >= pending.options.size())
        return unrelated(QStringLiteral("Choose an option or cancel."));
    const QJsonObject option = pending.options[answer.index].toObject();
    return QJsonObject{{"kind", "program"}, {"steps", option.value(QLatin1String("steps"))}, {"choice", answer.index},
                       {"status_hint", "choice"}};
}

}  // namespace

QJsonObject LocalVoiceRequestFields(const LocalVoiceInput &in)
{
    QJsonObject r{{"transcript", in.text},
                       {"mode", in.speech ? "speech" : "typed"},
                       {"confidence", std::isfinite(in.confidence) ? QJsonValue(in.confidence) : QJsonValue()},
                       {"native_final", in.nativeFinal},
                       {"stable", in.stable},
                       {"preview_staged", in.previewStaged}};
    // Only present when the words answer a card: requests without one stay as before.
    if (in.pending)
        r.insert(QStringLiteral("pending"), QJsonObject{{"question_id", in.pending->questionId},
                                                        {"options", in.pending->options},
                                                        {"allow_default", in.pending->allowDefault}});
    return r;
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
    const QJsonValue pending = request.value(QLatin1String("pending"));
    if (pending.isObject()) {
        const QJsonObject p = pending.toObject();
        in.pending = LocalVoicePending{p.value(QLatin1String("question_id")).toString(), p.value(QLatin1String("options")).toArray(),
                                       p.value(QLatin1String("allow_default")).toBool()};
    }
    return in;
}

QJsonObject DecideLocalVoice(const LocalVoiceInput &input)
{
    if (input.pending) return decideChoiceAnswer(input);
    return input.speech ? decideSpeech(input) : decideTyped(input.text);
}

QJsonObject DecideLocalVoicePrefix(const QString &partial)
{
    const auto prefix = ClosedLocalSearchPrefix(partial);
    return QJsonObject{{"kind", "none"}, {"prefix", prefix ? QJsonValue(EncodeLocalSearchPrefix(*prefix)) : QJsonValue()}};
}

namespace {
enum class RequestShape { Direct, Question, Tentative };
// A referential navigation request may start with a question. Only an
// explicit imperative in the same complete utterance can bind "there".
QString GroundCheckpointCue(QString text) {
    if (text.size()>140 || !text.contains(QLatin1String("there"),Qt::CaseInsensitive)) return {};
    text=text.simplified().toLower();
    text.replace(QChar(0x2019),u'\'');
    static const QRegularExpression cue(R"(^(?:where is|where's|when is|when's) (?:the )?(next|previous|last|first|current) (?:checkpoint|check point|cp)(?: time)?(?:\s*[?.,;]\s*| )(?:and |then )?(?:put me there|take me there|go there|jump there)(?:[.;,]? (?:and )?(then) (?:play|resume(?: playback)?) from there)?[.!]?$)");
    if (const auto m=cue.match(text);m.hasMatch())
        return QStringLiteral("go to the ")+m.captured(1)+" checkpoint"+
            (m.captured(2).isEmpty()?QString():QStringLiteral(", then play from there"));
    return {};
}

RequestShape classifyQuestion(const QString &source) {
    auto t=source.toLower().simplified(); t.replace(QChar(0x2019),u'\'');
    if(t.isEmpty() || t.size()>1200) return RequestShape::Direct;
    static const QRegularExpression attention(QStringLiteral(R"(^(?:(?:chat|assistant|forevertas|computer|hey|well|right|ok|okay|um|uh)[,:! ]+)+)"));
    t.remove(attention);
    const auto bare=language::StripDiscourse(t).simplified().toLower();
    static const QRegularExpression polite(QStringLiteral(R"(^(?:(?:can|could|would|will) (?:you|we)\b|would it be possible (?:to|for you to)\b|please\b))"));
    static const QRegularExpression query(QStringLiteral(
        R"(^(?:(?:is|are|was|were|am|does|did|has|had|shall|should|may|might|what|what's|whats|which|who|whose|whom|why|where)\b|(?:can|could|would|will) (?:i|it|that|this|the|my|a)\b|(?:do|have) (?:i|you|we|they|these|those|any|all|both|my|the)\b|how (?!about\b)|when (?:is|will|can|does|do|did|was|would|should)\b))"));
    static const QRegularExpression indirect(QStringLiteral(
        R"(^(?:(?:please|kindly|just) )*(?:(?:tell|show) me|check|confirm|find out|explain) (?:if|whether|how|what|which|why|where|when (?:is|does|did|was|will))\b)"));
    static const QRegularExpression tag(QStringLiteral(
        R"((?:(?:,|;)\s*(?:right|correct|yes|no|yeah|true|isn't it|aren't they|is it|are they)\b|(?:^| )(?:(?:is|are|was|were|should|do|does|did|has|have)(?:n't| not) (?:it|they|that|this|we|i)|or not))\s*[?.!]*$)"));
    if(tag.match(t).hasMatch()) return RequestShape::Question;
    static const QRegularExpression pickFolder(R"(^can i (?:choose|pick) (?:another|a different|a new) (?:search )?results? folder[.!?]?$)");
    if (pickFolder.match(t).hasMatch() || FreshTabRequest(t) || !GroundCheckpointCue(t).isEmpty())
        return RequestShape::Direct;
    if(polite.match(t).hasMatch()) {
        // "Can you tell me whether ...?" is a query; "Can you turn ... on?"
        // is the same instruction as the unpunctuated second-person imperative.
        if(indirect.match(bare).hasMatch() || query.match(bare).hasMatch()) return RequestShape::Question;
        return RequestShape::Direct;
    }
    static const QRegularExpression causative(QStringLiteral(R"(^have (?:my|the|our) (?:input )?passes (?:go|run|work|change inputs|cover)\b)"));
    if(causative.match(t).hasMatch() && !writtenQuestion(t))return RequestShape::Direct;
    if(query.match(t).hasMatch() || query.match(bare).hasMatch() ||
       indirect.match(t).hasMatch() || IsQuestion(t)) return RequestShape::Question;
    return writtenQuestion(t)?RequestShape::Tentative:RequestShape::Direct;
}
bool readSteps(const QJsonArray &steps) {
    if(steps.isEmpty())return false;
    for(const auto &item:steps) {
        const auto cap=item.toObject().value("capability").toString();
        const auto a=VoiceCapabilityAction(cap);
        // View includes setters, seeks, panel changes and preview toggling.
        // Unknown/compound setup capabilities are not provably read-only.
        if(!a || LocalActionEffect(*a)!=LocalEffect::Read)return false;
    }
    return true;
}
QJsonObject enforceQuestion(const QJsonObject &req,QJsonObject r) {
#ifdef FV_PARSE_MEMO
    if (fvoice::OutOfWork()) return r;  // the module discards this answer
#endif
    const auto text=req.value("transcript").toString();
    auto shape=classifyQuestion(text);
    const auto kind=r.value("kind").toString();
    const auto steps=r.value("steps").toArray();
    if (shape==RequestShape::Question && kind=="program" && steps.size()==1 &&
        steps.first().toObject().value("capability").toString()=="setup.input_window" &&
        !writtenQuestion(text)) {
        // "Do the input changes only from X to Y" is an imperative, not
        // auxiliary "do". The complete typed interval must already exist;
        // a question or an extra action does not get this exception.
        static const QRegularExpression applyWindow(R"(^do (?:the |my )?input (?:changes|modifications) only (?:from|between) [0-9.].{1,100}$)");
        if (applyWindow.match(language::NormalizeSpoken(text)).hasMatch()) shape=RequestShape::Direct;
    }
    if (shape==RequestShape::Question && kind=="program" && steps.size()==1 &&
        text.trimmed().startsWith(QLatin1String("can i see "),Qt::CaseInsensitive)) {
        // This pair of fully grounded view requests asks to *show* a
        // location, not whether an action is allowed. No other question,
        // other view toggle, setter, or compound gets this exception.
        const auto cap=steps.first().toObject().value("capability").toString();
        const auto surface=language::NormalizeSpoken(text);
        static const QRegularExpression atClock(R"(^(?:can i see it at) (?:\d{1,7}(?:\.\d{1,3})?|\.\d{1,3})(?: ?(?:s|secs?|seconds?))? on (?:the )?race clock$)");
        static const QRegularExpression inputOnTimeline(R"(^can i see (?:the )?(?:very )?(?:first|1st|next|previous|last|final) input(?: event| change)? on (?:the )?timeline$)");
        if ((cap=="viewer.seek" && atClock.match(surface).hasMatch()) ||
            (cap=="viewer.input_jump" && inputOnTimeline.match(surface).hasMatch()))
            shape=RequestShape::Direct;
    }
    // If any acoustic interpretation is a genuine state question we must not
    // allow an alternative missing the initial "is" to turn a setter on.
    for(const auto &row:req.value("alternatives").toArray()) {
        const auto a=classifyQuestion(row.toObject().value("text").toString());
        if(a==RequestShape::Question || (shape==RequestShape::Direct && a==RequestShape::Tentative))shape=a;
    }
    if(shape==RequestShape::Direct)return r;
    // A streaming prefix can contain a writing plan; never stage it for questions.
    if(!req.value("final").toBool(true) && !r.value("prefix").isNull())
        return QJsonObject{{"kind","none"},{"prefix",QJsonValue()}};
    if(kind=="program" && !readSteps(steps)) {
        // The extra versioned step stages one condition for the host's
        // normal Review/Apply path; the first utterance makes no edits.
        if(shape==RequestShape::Tentative && steps.size()==1 && !r.value("uncertain").toBool()) {
            const auto one=steps.first().toObject();
            const auto expr=one.value("args").toObject().value("expr").toString();
            if(one.value("capability").toString()=="setup.condition" && !expr.isEmpty())
                return program(QJsonArray{QJsonObject{{"capability","setup.review_condition_v1"},{"args",QJsonObject{{"expr",expr}}}}});
        }

        static const QRegularExpression setter(QStringLiteral(
            R"(^(?:use|set|switch|change|turn|enable|disable|select|choose|pick|apply|resize|lower|raise|move|shrink)\b)"),
            QRegularExpression::CaseInsensitiveOption);
        if(shape==RequestShape::Tentative && steps.size()==1 && req.value("alternatives").toArray().isEmpty()
            && setter.match(text.trimmed()).hasMatch() && !r.value("uncertain").toBool()) {
            const auto one=steps.first().toObject();const auto args=one.value("args").toObject();
            // The one-option host contract binds catalog intents only.
            if(VoiceCapabilityAction(one.value("capability").toString()) && DecodeLocalIntent(args,nullptr)) {
                auto label=text.trimmed();while(!label.isEmpty()&&QStringLiteral(".!?").contains(label.back()))label.chop(1);
                label=label.left(1).toUpper()+label.mid(1);
                return QJsonObject{{"kind","clarify"},{"question",label+"? Say yes to apply."},
                    {"status_hint","choices"},{"allow_default",true},{"unavailable",0},
                    {"options",QJsonArray{QJsonObject{{"label",label},{"steps",steps},{"bound",args},{"numbers",QJsonArray{}}}}}};
            }
        }
        return asked();
    }
    for(const auto &opt:r.value("options").toArray())
        if(!readSteps(opt.toObject().value("steps").toArray()))return asked();
    // Bind/agree/navigate can re-enter host dispatch with new text; if its
    // full read program isn't known here, refuse rather than risk a write.
    if(kind=="bind" || r.contains("chosen_text"))return asked();
    return r;
}
}
namespace {
QString localGpuRequest(const QString &source) {
    if(source.size()>140 || source.contains('\n') || source.contains('\r'))return {};
    const auto text=language::NormalizeSpoken(source);
    // Ground an exact backend-only request. "GPU brute force" also
    // names a strategy: never discard that half and change the backend alone.
    static const QRegularExpression gpu(QStringLiteral(
        R"(^(?:(?:enable|turn on|use|switch to|choose|select) (?:the )?(?:gpu|graphics card|graphics processor) (?:search|searching|backend(?: for (?:this|the current) search)?|for (?:the )?search(?:es)?|to search)|search (?:on|using) (?:the )?(?:gpu|graphics card|graphics processor)|(?:put|move|switch) (?:my |the )?search (?:on|to) (?:the )?(?:gpu|graphics card|graphics processor)|(?:my |the )?search(?:es)? should run on (?:the )?(?:gpu|graphics card|graphics processor))$)"));
    return gpu.match(text).hasMatch()?text:QString{};
}
QJsonObject groundCurrentDevices(const QJsonObject &request) {
    const auto context=request.value("context").toObject();
    const auto choices=context.value("local_gpu_choices_v1").toArray();
    QStringList available;
    for(const auto &row:choices) {
        const auto id=row.toString();
        if((id=="cuda" || id=="hip") && !available.contains(id))available.append(id);
    }
    const auto selected=context.value("selected_local_gpu_v1").toString();
    const auto id=available.size()==1?available.front() : available.contains(selected)?selected:QString{};
    // With no available backend or no unique binding we cannot ground a setter.
    if(id.isEmpty())return request;
    auto r=request;
    const auto canonical=QStringLiteral("use ")+id+" search";
    const auto ground=[&](const QString &text){
        return localGpuRequest(text).isEmpty()?text:canonical+(writtenQuestion(text)?"?":"");
    };
    r.insert("transcript",ground(request.value("transcript").toString()));
    if(request.contains("alternatives")){
        QJsonArray rows;
        for(const auto &row:request.value("alternatives").toArray()){
            auto item=row.toObject();item.insert("text",ground(item.value("text").toString()));rows.append(item);
        }
        r.insert("alternatives",rows);
    }
    return r;
}
QJsonObject groundCheckpointCue(const QJsonObject &request) {
    auto r=request;
    r.remove("grounded_checkpoint_cue");
    if (!request.value("final").toBool(true) || request.value("context").toObject().value("pending_choice").toBool())
        return r;
    bool grounded=false;
    const auto primary=GroundCheckpointCue(request.value("transcript").toString());
    if (!primary.isEmpty()) { r.insert("transcript",primary); grounded=true; }
    const auto alternatives=request.value("alternatives").toArray();
    if (!alternatives.isEmpty()) {
        QJsonArray rows;
        for (const auto &row:alternatives) {
            auto item=row.toObject();
            const auto heard=GroundCheckpointCue(item.value("text").toString());
            if (!heard.isEmpty()) { item.insert("text",heard); grounded=true; }
            rows.append(item);
        }
        r.insert("alternatives",rows);
    }
    // A plausible next vs previous reading belongs on a choice card;
    // a known playhead doesn't make either ambiguous reference correct.
    if (grounded) {
        r.insert("grounded_checkpoint_cue",true);
        r.insert("permit_navigation",false);
    }
    return r;
}


// Start cannot rely on the generic binder's agreement among *only* its
// available catalog intents. An in-margin, unbound qualification is
// still evidence against a bare or differently configured launch.
bool HasSearchStart(const QJsonArray &steps) {
    return std::any_of(steps.begin(),steps.end(),[](const QJsonValue &step){
        return step.toObject().value("capability").toString()=="search.start";
    });
}
bool StartReadingsAgree(const QJsonObject &request,const QString &acceptedText,
                        const QJsonArray &expected,const LocalVoiceInput *pendingInput=nullptr,
                        int expectedChoice=-1) {
    const auto rows=request.value("alternatives").toArray();
    if (rows.isEmpty())return true; // no independent hypotheses were supplied
    if (rows.size()>12)return false;
    double best=-std::numeric_limits<double>::infinity();
    for(const auto &row:rows) {
        const auto o=row.toObject();
        const auto score=o.value("logprob");
        const auto words=o.value("text");
        if (o.value("nonfinite").toBool() || !score.isDouble() || !std::isfinite(score.toDouble()) || !words.isString()) return false;
        best=std::max(best,score.toDouble());
    }
    QSet<QString> verified;
    // Review replies and a bare Start use the cheap single-intent path.
    // Keep multi-step witness parsing bounded independently of beam size.
    const int distinctLimit=pendingInput || expected.size()==1 ? 12 : 3;
    const auto agree=[&](const QString &heard) {
        if (heard==acceptedText || verified.contains(heard))return true;
        if (verified.size()>=distinctLimit || heard.size()>256 || heard.trimmed().isEmpty() ||
            heard.contains(u'\n') || heard.contains(u'\r') || heard.contains(QChar::Null))return false;
        verified.insert(heard);
        if (pendingInput) {
            auto answer=*pendingInput;
            answer.text=heard;
            const auto v=decideChoiceAnswer(answer);
            return v.value("kind").toString()=="program" && v.value("choice").toInt(-1)==expectedChoice;
        }
        if (expected.size()==1) {
            const auto text=ExactDomainSurface(WithoutAudience(heard));
            if (IsQuestion(text) || IsNarration(text)) return false;
            if (QString rest; ToSomeoneElse(text,&rest) || Reported(text,&rest))return false;
            QString problem;
            const auto intent=parseCommand(text,problem);
            return intent && intent->action==A::Start && !VerblessReviewed(text,A::Start);
        }
        const auto answer=decideTyped(heard);
        if (answer.value("kind").toString()!="program")return false;
        // Exact types, selection and order, not same verb or same first
        // step. Parsing a bounded number of witnesses needs no host edits.
        return QJsonDocument(answer.value("steps").toArray()).toJson(QJsonDocument::Compact)==
               QJsonDocument(expected).toJson(QJsonDocument::Compact);
    };
    const auto heard=request.value("transcript").toString();
    if (!heard.isEmpty() && !agree(heard)) return false;
    for(const auto &row:rows) {
        const auto o=row.toObject();
        if (o.value("logprob").toDouble()>=best-3. && !agree(o.value("text").toString())) return false;
    }
    return true;
}
const auto kStartDisagreement=QStringLiteral("The readings disagree about starting the search. Nothing ran.");
QJsonObject StartDisagreement(bool restore) {
    auto r=refuse(kStartDisagreement,"disagree");
    if (restore)r.insert("restore_preview",true);
    return r;
}


bool IsAuditedWrite(const QString &capability) {
    // Launches have their dedicated agreement, and the condition review
    // step only stages a card. Never reinterpret a pure read as a write.
    if (capability=="search.start" || capability==kApplyPlan || capability=="setup.review_condition_v1")return false;
    if (capability.startsWith(QLatin1String("setup.")))return true;
    const auto action=VoiceCapabilityAction(capability);
    if (!action || LocalActionEffect(*action)==LocalEffect::Read)return false;
    if (LocalActionEffect(*action)!=LocalEffect::View)return true;
    // Some View actions open/replace a document/tab, change a persistent
    // preference/layout, or write a local clipboard/export selection.
    return capability.startsWith(QLatin1String("tabs.")) || capability.startsWith(QLatin1String("replay.")) ||
        capability.startsWith(QLatin1String("settings.")) || capability.startsWith(QLatin1String("history.")) ||
        capability.startsWith(QLatin1String("results.")) || capability.startsWith(QLatin1String("setups.")) ||
        capability==QLatin1String("app.show_panel") || capability==QLatin1String("app.hide_panel") ||
        capability==QLatin1String("app.hide_all_panels") || capability==QLatin1String("viewer.select_run") ||
        capability==QLatin1String("analysis.preview_attempts") || capability==QLatin1String("map.drawings_visible");
}

const auto kWriteDisagreement=QStringLiteral("The readings disagree about what to change. Nothing changed.");
QJsonObject WriteDisagreement(bool restore) {
    auto r=refuse(kWriteDisagreement,"disagree");
    if (restore)r.insert("restore_preview",true);
    return r;
}

bool WriteReadingsAgree(const QJsonObject &request,const QString &acceptedText,const QJsonArray &expected,
                        const LocalVoiceInput *pendingInput=nullptr,int expectedChoice=-1) {
    const auto rows=request.value("alternatives").toArray();
    if (rows.isEmpty())return true;
    if (rows.size()>12 || expected.isEmpty())return false;
    double best=-std::numeric_limits<double>::infinity();
    for(const auto &row:rows) {
        const auto o=row.toObject();
        const auto rank=o.value("logprob");
        if (o.value("nonfinite").toBool() || !rank.isDouble() || !std::isfinite(rank.toDouble()) ||
            !o.value("text").isString())return false;
        best=std::max(best,rank.toDouble());
    }
    const auto first=expected.first().toObject();
    const auto singleAction=expected.size()==1?VoiceCapabilityAction(first.value("capability").toString()):std::nullopt;
    const auto bindings=request.value("bindings").toArray();
    const auto boundSignature=[&bindings](const QJsonObject &step) {
        const auto args=QJsonDocument(step.value("args").toObject()).toJson(QJsonDocument::Compact);
        for (const auto &row:bindings) {
            const auto o=row.toObject();
            if (!o.value("bound").isObject() ||
                QJsonDocument(o.value("intent").toObject()).toJson(QJsonDocument::Compact)!=args) continue;
            const auto bound=DecodeLocalIntent(o.value("bound").toObject(),nullptr);
            if (bound && VoiceCapabilityName(bound->action)==step.value("capability").toString())
                return QJsonDocument(EncodeLocalIntent(*bound)).toJson(QJsonDocument::Compact);
        }
        return QByteArray{};
    };
    const auto signature=QJsonDocument(expected).toJson(QJsonDocument::Compact);
    QSet<QString> verified;
    const int distinctLimit=pendingInput || singleAction ? 12 : 3;
    const auto agree=[&](const QString &heard) {
        if (heard==acceptedText || verified.contains(heard))return true;
        if (verified.size()>=distinctLimit || heard.size()>256 || heard.trimmed().isEmpty() ||
            heard.contains(u'\n') || heard.contains(u'\r') || heard.contains(QChar::Null))return false;
        verified.insert(heard);
        if (pendingInput) {
            auto answer=*pendingInput;
            answer.text=heard;
            const auto v=decideChoiceAnswer(answer);
            return v.value("kind").toString()=="program" && v.value("choice").toInt(-1)==expectedChoice;
        }
        if (singleAction) {
            const auto text=ExactDomainSurface(WithoutAudience(heard));
            if (IsQuestion(text) || IsNarration(text))return false;
            if (QString rest; ToSomeoneElse(text,&rest) || Reported(text,&rest))return false;
            QString problem;
            const auto intent=parseCommand(text,problem);
            // The retained mic fixture heard a grammatical inflection of
            // the same Finish Time target. Approve only that whole acoustic
            // witness; don't turn an unsupported typed command into an alias.
            if (!intent && *singleAction==A::SetTarget &&
                first.value("args").toObject().value("argument").toString()=="finish time" &&
                language::NormalizeSpoken(text)==QLatin1String("change the target to finished time"))return true;
            if (!intent || intent->action!=*singleAction || VerblessReviewed(text,*singleAction))return false;
            const auto other=intentStep(*intent);
            if (QJsonDocument(other).toJson(QJsonDocument::Compact)==
                QJsonDocument(first).toJson(QJsonDocument::Compact))return true;
            const auto bound=boundSignature(first);
            return !bound.isEmpty() && boundSignature(other)==bound;
        }
        const auto answer=decideTyped(heard);
        return answer.value("kind").toString()=="program" &&
               QJsonDocument(answer.value("steps").toArray()).toJson(QJsonDocument::Compact)==signature;
    };
    const auto witness=request.value("transcript").toString();
    if (!witness.isEmpty() && !agree(witness))return false;
    for(const auto &row:rows) {
        const auto o=row.toObject();
        if (o.value("logprob").toDouble()>=best-3. && !agree(o.value("text").toString()))return false;
    }
    return true;
}

QJsonObject GuardWriteAgreement(QJsonObject answer,const QJsonObject &request,const LocalVoiceInput &in) {
    if (answer.value("kind").toString()!="program" || request.value("alternatives").toArray().isEmpty())return answer;
    const auto steps=answer.value("steps").toArray();
    if (HasSearchStart(steps) || steps.isEmpty() || steps.first().toObject().value("capability").toString()==kApplyPlan)
        return answer;
    const bool writes=std::any_of(steps.begin(),steps.end(),[](const QJsonValue &step){
        return IsAuditedWrite(step.toObject().value("capability").toString());
    });
    if (writes && !WriteReadingsAgree(request,answer.value("text").toString(in.text),steps,in.pending?&in:nullptr,
                                     answer.value("choice").toInt(-1)))
        return WriteDisagreement(in.previewStaged);
    return answer;
}

}
namespace {

bool setupQuestion(const QString &source) { return IsQuestion(source) || writtenQuestion(source); }
QString setupText(const QString &source) {
    if(source.size()>200 || source.contains(u'\n') || source.contains(u'\r') ||
       source.contains(QChar::Null) || setupQuestion(source) || IsNarration(source)) return {};
    QString other;
    if(ToSomeoneElse(source,&other) || Reported(source,&other)) return {};
    return language::NormalizeSpoken(ExactDomainSurface(WithoutAudience(source)));
}
QJsonObject setupStep(const QString &id,const QJsonObject &args={}) {
    return {{"capability",id},{"args",args}};
}
QJsonObject preserveStagedChoice(QJsonObject answer,const QJsonObject &request) {
    if(request.value("preview_staged").toBool()) {
        answer=refuse(QStringLiteral("The staged checkpoint plan changed. Nothing ran."),"blocked");
        answer.insert("restore_preview",true);
    }
    return answer;
}
std::optional<QJsonObject> post052Setup(const QString &source,const QJsonObject &context,const QJsonObject &host) {
    const auto mentions=[&](const char *term){return source.contains(QLatin1String(term),Qt::CaseInsensitive);};
    if (!mentions("gpu") && !mentions("graphics") && !mentions("cuda") && !mentions("hip") &&
        !mentions("nvidia") && !mentions("amd") && !mentions("brute") && !mentions("basic") && !mentions("finish"))
        return {};
    auto text=setupText(source);
    if(text.startsWith("please "))text=text.mid(7);
    if(text.endsWith(" please"))text.chop(7);
    if(text.isEmpty())return {};
    const auto gpuCap=QStringLiteral("setup.gpu_basic_v1");
    const auto basicCap=QStringLiteral("setup.basic_start_v1");
    const auto distanceCap=QStringLiteral("setup.distance_to_finish_configure_v1");
    static const QString device=QStringLiteral(
        R"((gpu|graphics card|graphics processor|cuda|nvidia(?: gpu| graphics card)?|hip|amd(?: gpu| graphics card)?))");
    static const QString basic=QStringLiteral(R"(basic brute[- ]?force)");
    static const QString brute=QStringLiteral(R"((?:basic )?brute[- ]?force)");
    static const QRegularExpression gpuSetter(QStringLiteral(
        R"(^(?:use|enable|choose|select|switch to|turn on) (?:the )?)")+device+QStringLiteral(
        R"((?: (?:search|searching|backend)(?: for (?:this|the current) search)?| (?:for (?:the )?search(?:es)?|to search))$)"));
    static const QRegularExpression gpuFirst(QStringLiteral(
        R"(^(?:use|enable|choose|select|switch to|turn on|set up) (?:the )?)")+device+
        QStringLiteral(R"((?: (?:for|with)(?: the)?)? )")+brute+QStringLiteral(R"((?: search(?:ing)?)?$)"));
    static const QRegularExpression strategyFirst(QStringLiteral(
        R"(^(?:use|set up|configure|select|switch to|enable) (?:the )?)")+brute+
        QStringLiteral(R"((?: search)? (?:on|using|with) (?:the )?)")+device+QStringLiteral("$"));
    static const QRegularExpression setBoth(QStringLiteral(
        R"(^(?:set|change|switch) (?:the )?(?:search )?strategy to )")+basic+
        QStringLiteral(R"((?:,? and (?:set|change|switch) (?:the )?(?:search )?backend to (?:the )?))")+device+QStringLiteral("$"));
    static const QRegularExpression useDevice(QStringLiteral(
        R"(^(?:put|move|switch) (?:my |the )?search (?:on|to) (?:the )?)")+device+QStringLiteral("$"));
    if(text.contains("gpu") || text.contains("graphics") || text.contains("cuda") ||
       text.contains("hip") || text.contains("nvidia") || text.contains("amd")) {
        const auto first=gpuFirst.match(text), second=strategyFirst.match(text), both=setBoth.match(text);
        const auto setter=gpuSetter.match(text), move=useDevice.match(text);
        const bool pair=first.hasMatch() || second.hasMatch() || both.hasMatch();
        // Older requests can carry the former flat GPU choices even when
        // evaluated by a newer host. Preserve that contract; only use the
        // versioned setter readiness when the new context is actually present.
        if(host.value("local_gpu_setter_v1").toBool() && context.value("local_gpu_setter_v1").isObject() &&
           ((pair && host.value(gpuCap).toBool()) ||
            (!pair && (setter.hasMatch() || move.hasMatch() || !localGpuRequest(text).isEmpty())))) {
            const auto gpu=context.value("local_gpu_setter_v1").toObject();
            if(!gpu.value("editable").toBool())
                return refuse(QStringLiteral("The search setup is not editable right now."),"blocked");
            QStringList available;
            for(const auto &row:gpu.value("available").toArray()) {
                const auto id=row.toString();
                if((id=="cuda" || id=="hip") && !available.contains(id))available.append(id);
            }
            const auto name=(first.hasMatch()?first:second.hasMatch()?second:both.hasMatch()?both:setter.hasMatch()?setter:move).captured(1);
            QString id;
            if(name=="cuda" || name.startsWith("nvidia")) id=QStringLiteral("cuda");
            else if(name=="hip" || name.startsWith("amd")) id=QStringLiteral("hip");
            else if(available.size()==1) id=available.front();
            else if(available.contains(gpu.value("selected").toString())) id=gpu.value("selected").toString();
            if(id.isEmpty() && available.size()>1)
                return clarify(QStringLiteral("Which graphics card, NVIDIA or AMD?"));
            if(!available.contains(id))
                return refuse(QStringLiteral("That GPU isn't available for search."),"blocked");
            if(pair) return program(QJsonArray{setupStep(gpuCap,{{"backend",id}})});
            return program(QJsonArray{intentStep(LocalIntent{A::SetBackend,id})});
        }
    }

    if(host.value(basicCap).toBool() && (text.contains("brute") || text.contains("basic"))) {
        static const QRegularExpression launch(QStringLiteral(
            R"(^(?:start|run|launch) (?:(?:the |my )?search (?:with|using) |(?:a |the )?))")+
            basic+QStringLiteral(R"((?: search)?(?: now)?$)"));
        static const QRegularExpression configureAndLaunch(QStringLiteral(
            R"(^(?:(?:set|change|switch) (?:the )?(?:search )?strategy to |(?:use|select) (?:the )?))")+
            basic+QStringLiteral(R"((?:,? (?:and|then|and then) (?:start|run|launch) (?:it|(?:the |my )?search)(?: now)?)$)"));
        static const QRegularExpression verb(QStringLiteral(
            R"(^brute[- ]?force (?:this|this run|this setup|it)(?: now)?$)"));
        static const QRegularExpression explicitlyNow(QStringLiteral(R"(\bnow\s*[.!]?\s*$)"),
                                                       QRegularExpression::CaseInsensitiveOption);
        if(launch.match(text).hasMatch() || configureAndLaunch.match(text).hasMatch() ||
           (verb.match(text).hasMatch() && explicitlyNow.match(source).hasMatch()))
            return program(QJsonArray{setupStep(basicCap),intentStep(LocalIntent{A::Start})});
    }

    const auto configureAt=[&](const QRegularExpressionMatch &match,bool basicStrategy) {
        const auto unit=match.captured(2);
        const auto raw=match.captured(1).toDouble()*(unit=="ms" || unit.startsWith("millisecond")?1.:1000.);
        const auto at=std::round(raw);
        if (at<10 || at>36000000 || std::abs(at-raw)>1e-6 || std::fmod(at,10.)!=0)
            return refuse(QStringLiteral("Use a positive time on the race's 10 ms clock."),"invalid");
        return program(QJsonArray{setupStep(distanceCap,{{"at_ms",at},{"basic",basicStrategy}})});
    };

    // Two fully specified setup clauses, not a launch and not a readback
    // of live distance. Require an initial configure verb and close both
    // clauses; do not execute either clause on a host without the atomic setter.
    static const QRegularExpression distanceSetup(
        R"(^(?:set|switch|change) (?:the |my |this )?(?:search(?: strategy)?|strategy) to (?:basic )?brute[- ]?force(?: search)?(?:[.;] |,? and )(?:evaluate|score by) how close (?:the car|it) is to (?:finishing|(?:the )?finish) at ((?:\d{1,8}(?:\.\d{1,3})?|\.\d{1,3}))\s*(milliseconds?|ms|seconds?|secs?|s)$)");
    if (text.contains("how close") && text.contains("finish")) {
        if (const auto m=distanceSetup.match(text);m.hasMatch()) {
            if (!host.value(distanceCap).toBool())
                return refuse(QStringLiteral("This ForeverTAS cannot configure that search safely yet."),"blocked");
            return configureAt(m,true);
        }
    }

    if(host.value(distanceCap).toBool() && text.contains("finish")) {
        static const QString objective=QStringLiteral(
            R"((?:the )?(?:smallest |minimum )?(?:remaining distance|distance(?: remaining| left)?) to (?:the )?finish)");
        static const QString time=QStringLiteral(
            R"( (?:as )?(?:measured )?at ((?:\d{1,8}(?:\.\d{1,3})?|\.\d{1,3}))\s*(milliseconds?|ms|seconds?|secs?|s))");
        static const QString noLaunch=QStringLiteral(
            R"(,? (?:without (?:starting|running|launching)(?: (?:it|(?:the )?search))?|(?:do not|don't) (?:start|run|launch)(?: (?:it|(?:the )?search))?(?: yet)?|(?:leave|keep) (?:the )?search stopped))");
        static const auto optionalNoLaunch=QStringLiteral("(?:")+noLaunch+QStringLiteral(")?$");
        static const QRegularExpression target(QStringLiteral(
            R"(^(?:(?:set|change|switch) (?:the |my |this )?(?:search )?(?:target|objective) to |(?:target|score by|configure|optimi[sz]e for|set up|prepare|use) ))")+
            objective+time+optionalNoLaunch);
        static const QRegularExpression strategy(QStringLiteral(
            R"(^(?:(?:configure|prepare|use|set|set up|select) (?:the )?|(?:set|change) (?:the |my )?(?:search|strategy|search strategy) to ))")+
            brute+QStringLiteral(R"((?: search)?(?:,? (?:and aim for|minimizing|to minimi[sz]e|for))? )")+
            objective+time+optionalNoLaunch);
        // The bare imperative configures only when a no-start suffix is
        // present. An older host that lacks this capability must not start.
        static const QString bareTime=QStringLiteral(
            R"( (?:as )?(?:measured )?at ((?:\d{1,8}(?:\.\d{1,3})?|\.\d{1,3}))\s*(milliseconds?|ms|seconds?|secs?|s)?)");
        static const QRegularExpression bareNoStart(QStringLiteral("^")+brute+QStringLiteral(" ")+
            objective+bareTime+noLaunch+QStringLiteral("$"));
        auto m=strategy.match(text);
        if(!m.hasMatch())m=bareNoStart.match(text);
        const bool useBasic=m.hasMatch();
        if(!useBasic)m=target.match(text);
        if(m.hasMatch())return configureAt(m,useBasic);
    }
    return {};
}

// One selected intent for the whole final. A different, malformed or
// ungrounded plausible reading must not turn a setup request into a launch,
// or an explicitly named GPU into whichever device happens to be ready.
template<typename Agrees>
bool verifiedPost052Readings(const QJsonArray &rows,Agrees agrees) {
    if(rows.size()>12)return false;
    double best=-std::numeric_limits<double>::infinity();
    for(const auto &row:rows){
        const auto o=row.toObject();
        const auto score=o.value("logprob"), words=o.value("text");
        if(o.value("nonfinite").toBool() || !score.isDouble() || !std::isfinite(score.toDouble()) ||
           !words.isString() || words.toString().trimmed().isEmpty() || words.toString().size()>256 ||
           words.toString().contains(u'\n') || words.toString().contains(u'\r') || words.toString().contains(QChar::Null))
            return false;
        best=std::max(best,score.toDouble());
    }
    QSet<QString> verified;
    for(const auto &row:rows) {
        const auto o=row.toObject();
        const auto text=o.value("text").toString();
        if(o.value("logprob").toDouble()<best-3. || verified.contains(text))continue;
        if(!agrees(text))return false;
        verified.insert(text);
    }
    return true;
}
QJsonObject post052Envelope(QJsonObject answer,const QJsonObject &request) {
    answer.insert("interface",1); answer.insert("id",request.value("id"));
    if(request.contains("context_revision"))answer.insert("context_revision",request.value("context_revision"));
    if(answer.value("kind").toString()=="clarify") {
        answer.insert("question_id",QStringLiteral("q-")+request.value("id").toString());
        if(!answer.contains("options"))answer.insert("options",QJsonArray{});
    }
    return answer;
}
// An omitted strategy is not permission to change strategies. Legacy
// hosts need a restated plan; the new capability binds and checks Basic
// in the live controller, not in an untrusted request-context flag.
std::optional<QJsonObject> checkpointKeepingBasic(const QJsonObject &request) {
    if (!request.value("final").toBool(true) || request.value("pending").isObject() ||
        request.value("mode").toString()=="readings") return {};
    const auto requestText=request.value("transcript").toString();
    if (requestText.size()<70 || requestText.size()>620 ||
        !(requestText.contains("checkpoint",Qt::CaseInsensitive) ||
          requestText.contains("check point",Qt::CaseInsensitive)) ||
        !requestText.contains("speed",Qt::CaseInsensitive) ||
        !(requestText.contains("inputs from",Qt::CaseInsensitive) ||
          requestText.contains("window from",Qt::CaseInsensitive) ||
          requestText.contains("modifications from",Qt::CaseInsensitive) ||
          requestText.contains("mutations from",Qt::CaseInsensitive) ||
          requestText.contains("inputs between",Qt::CaseInsensitive)) ||
        !(requestText.contains(" ping ",Qt::CaseInsensitive) ||
          requestText.contains(" notify ",Qt::CaseInsensitive) ||
          requestText.contains(" tell me ",Qt::CaseInsensitive) ||
          requestText.contains(" alert me ",Qt::CaseInsensitive)) ||
        requestText.contains("brute",Qt::CaseInsensitive)) return {};
    const auto parse=[](const QString &said) {
        if (said.size()>620 || said.contains(u'\n') || said.contains(u'\r') ||
            said.contains(QChar::Null) || setupQuestion(said) || IsNarration(said)) return PlanParseResult{};
        const auto text=ExactDomainSurface(WithoutAudience(said));
        QString other;
        if (ToSomeoneElse(text,&other) || Reported(text,&other)) return PlanParseResult{};
        return ParseLocalSearchPlan(text,true);
    };
    const auto parsed=parse(requestText);
    if (parsed.state==PlanParseState::Other) return {};
    const auto input=LocalVoiceInputFromRequest(request);
    if (!parsed.plan) {
        // This is a recognized compound checkpoint command. Do not retry
        // its fragments as unrelated commands (or do the expensive generic
        // repair pass) after the complete transaction failed validation.
        auto r=refuse(parsed.problem,"blocked");
        if (input.speech || input.previewStaged) r.insert("restore_preview",true);
        return post052Envelope(r,request);
    }
    if (!parsed.strategyMissing) return {};
    const auto cap=QStringLiteral("search.apply_plan_if_basic_v1");
    if (!request.value(kPost052).toObject().value(cap).toBool()) {
        const auto prompt=QStringLiteral(
            "This checkpoint plan uses Basic brute force. Use Basic, or keep your current setup? "
            "To run it, say the full plan with Basic brute force.");
        auto r=input.previewStaged ? refuse(prompt,"blocked") : clarify(prompt);
        if (input.previewStaged) r.insert("restore_preview",true);
        return post052Envelope(r,request);
    }
    const auto args=EncodeLocalSearchPlan(*parsed.plan);
    if (input.speech) {
        const bool calibrated=std::isfinite(input.confidence) && input.confidence>=.92 && input.confidence<=1.;
        if (!(calibrated || (input.nativeFinal && input.stable))) {
            if (!input.previewStaged) return post052Envelope(proposal(),request);
            auto r=refuse(kNoPlan,"blocked");
            r.insert("restore_preview",true);
            return post052Envelope(r,request);
        }
        if (!verifiedPost052Readings(request.value("alternatives").toArray(),[&](const QString &said) {
            if (said==requestText) return true;
            const auto other=parse(said);
            return other.plan && other.strategyMissing && EncodeLocalSearchPlan(*other.plan)==args;
        })) {
            auto r=refuse(QStringLiteral("The readings disagree about this search plan. Nothing ran."),"disagree");
            if (input.previewStaged) r.insert("restore_preview",true);
            return post052Envelope(r,request);
        }
    }
    return post052Envelope(program(QJsonArray{setupStep(cap,args)}),request);
}
// The native first-pickup readback requires one ordinary checkpoint
// slot, rejects multilap courses and binds both actual sampled clocks.
// Only that runtime-checked route is suitable for the CP1 shorthand.
// Keep numbered wording separate from ordinals in acoustic agreement.
bool numberedHistoryComparison(const QString &source) {
    if(source.size()>175 || !source.contains("history",Qt::CaseInsensitive) ||
       !source.contains("comparison car",Qt::CaseInsensitive) || IsNarration(source) ||
       source.contains(u'\n') || source.contains(u'\r') || source.contains(QChar::Null)) return false;
    QString other;
    if (ToSomeoneElse(source,&other) || Reported(source,&other)) return false;
    const auto text=language::NormalizeSpoken(ExactDomainSurface(WithoutAudience(source)));
    static const QString cpOne=QStringLiteral(R"((?:(?:cp|c p) ?(?:1|one)|checkpoint (?:one|1)))");
    static const QString picked=QStringLiteral(
        R"((?:(?:the )?selected |this )(?:completed )?history (?:run|result|preview))");
    static const QString against=QStringLiteral(
        R"( (?:with|against|versus) (?:the )?(?:loaded )?comparison car)");
    static const QRegularExpression leading(QStringLiteral(R"(^(?:please )?at (?:the )?)")+cpOne+
        QStringLiteral(R"(,? compare )")+picked+against+u'$');
    static const QRegularExpression trailing(QStringLiteral(R"(^(?:please )?compare )")+picked+against+
        QStringLiteral(R"( at (?:the )?)")+cpOne+u'$');
    return leading.match(text).hasMatch() || trailing.match(text).hasMatch();
}
std::optional<QJsonObject> numberedHistoryAnswer(const QJsonObject &request) {
    if (!request.value("final").toBool(true) || request.value("pending").isObject() ||
        request.value("mode").toString()=="readings" ||
        !numberedHistoryComparison(request.value("transcript").toString())) return {};
    const auto input=LocalVoiceInputFromRequest(request);
    if (input.previewStaged) return post052Envelope(preserveStagedChoice(QJsonObject{},request),request);
    if (input.speech) {
        const auto confidence=input.confidence;
        if (!input.nativeFinal && !(std::isfinite(confidence) && confidence>=.92 && confidence<=1.))
            return post052Envelope(proposal(),request);
        if (!verifiedPost052Readings(request.value("alternatives").toArray(),numberedHistoryComparison))
            return post052Envelope(refuse(QStringLiteral("The readings disagree about which split or runs to compare."),"disagree"),request);
    }
    LocalIntent intent{A::CompareFirstPickup,{}};
    intent.pickupReference=LocalPickupReference::LoadedComparisonCar;
    return post052Envelope(intentAnswer(intent),request);
}
// The observed top-1 spellings are not launch commands by themselves.
// Recover only with an independent, plausible, fully explicit reading
// for the exact same atomic Basic-and-Start operation. No synthetic
// readiness/strategy values and no partial operation on legacy hosts.
bool noisyBasicSpeech(const QString &text) {
    if (!(text.contains("bruteful",Qt::CaseInsensitive) || text.contains("brute-full",Qt::CaseInsensitive) ||
          text.contains("brute full",Qt::CaseInsensitive) || text.contains("brute fools",Qt::CaseInsensitive))) return false;
    static const QRegularExpression noisy(QStringLiteral(
        R"(^(?:please )?(?:start|run|launch) (?:the |a )?(?:bruteful|brute[- ]full|brute fools)(?: search)?(?: now)?$)"));
    return noisy.match(setupText(text)).hasMatch();
}
std::optional<QJsonObject> corroboratedBasicSpeech(const QJsonObject &request) {
    if (!request.value("final").toBool(true) || request.value("pending").isObject() ||
        request.value("mode").toString()=="readings") return {};
    const auto text=request.value("transcript").toString();
    if (!noisyBasicSpeech(text)) return {};
    const auto input=LocalVoiceInputFromRequest(request);
    if (input.previewStaged) return post052Envelope(preserveStagedChoice(QJsonObject{},request),request);
    const auto cap=QStringLiteral("setup.basic_start_v1");
    const auto host=request.value(kPost052).toObject();
    if (!host.value(cap).toBool()) {
        return post052Envelope(refuse(QStringLiteral(
            "Automatic Basic-and-Start needs a newer ForeverTAS. No search started."),"blocked"),request);
    }
    const auto question=clarify(QStringLiteral("Did you mean ‘Start Basic brute force’? Say the full command to start."));
    const bool calibrated=std::isfinite(input.confidence) && input.confidence>=.92 && input.confidence<=1.;
    if (!input.speech || !(calibrated || (input.nativeFinal && input.stable)))
        return post052Envelope(question,request);
    const auto expected=QJsonArray{setupStep(cap),intentStep(LocalIntent{A::Start})};
    bool explicitMatch=false;
    const auto context=request.value("context").toObject();
    const bool all=verifiedPost052Readings(request.value("alternatives").toArray(),[&](const QString &said) {
        if (said==text || noisyBasicSpeech(said)) return true;
        const auto candidate=post052Setup(said,context,host);
        if (!candidate || candidate->value("kind").toString()!="program" ||
            candidate->value("steps").toArray()!=expected) return false;
        explicitMatch=true;
        return true;
    });
    if (!all) return post052Envelope(refuse(QStringLiteral("The readings disagree about starting Basic. Nothing ran."),"disagree"),request);
    return post052Envelope(explicitMatch?program(expected):question,request);
}
std::optional<QJsonObject> post052Answer(const QJsonObject &request) {
    if(!request.value("final").toBool(true))return {};
    const auto surface=request.value("transcript").toString();
    if(!request.value("pending").isObject() && request.value("mode").toString()!="readings" &&
       surface.contains(QLatin1String("finish"),Qt::CaseInsensitive) &&
       surface.contains(QLatin1String("brute"),Qt::CaseInsensitive) && setupQuestion(surface)) {
        // Do not fall through to the legacy distance launch when an ASR or
        // typed question has a terminal run of punctuation such as "?!".
        const auto launch=DistanceAtTime(ExactDomainSurface(WithoutAudience(surface)));
        if(launch && launch->value("kind").toString()=="program")return post052Envelope(asked(),request);
    }
    const auto host=request.value(kPost052).toObject();
    if(host.isEmpty())return {};
    const auto context=request.value("context").toObject();
    const auto input=LocalVoiceInputFromRequest(request);
    const auto rows=request.value("alternatives").toArray();
    if(input.pending) {
        if(!input.speech || !host.value("choice_reply_readings_v1").toBool() ||
           !context.value("choice_reply_readings_v1").toBool())return {};
        const auto choice=decideChoiceAnswer(input,true);
        const auto status=choice.value("status_hint").toString();
        if(status=="choice" || status=="cancelled") {
            if(!verifiedPost052Readings(rows,[&](const QString &word){
                auto alternative=input; alternative.text=word;
                const auto pick=decideChoiceAnswer(alternative,true);
                return pick.value("status_hint")==status && pick.value("choice")==choice.value("choice");
            })) return post052Envelope(refuse(QStringLiteral("I heard more than one choice. Say its number or click it."),"unrelated"),request);
        }
        return post052Envelope(choice,request);
    }
    // Readings-only is the app's proposal path, never a new executable program.
    if(request.value("mode").toString()=="readings")return {};
    auto result=post052Setup(input.text,context,host);
    if(!result)return {};
    if(input.previewStaged)return post052Envelope(preserveStagedChoice(*result,request),request);
    if(input.speech && result->value("kind").toString()=="program") {
        const auto score=input.confidence;
        if(!input.nativeFinal && !(std::isfinite(score) && score>=.92 && score<=1.))
            return post052Envelope(proposal(),request);
        const auto expected=result->value("steps");
        if(!verifiedPost052Readings(rows,[&](const QString &word){
            if(word==input.text)return true;
            const auto other=post052Setup(word,context,host);
            // An explicit CUDA/HIP setter and its generic wording may name
            // the same bound device. Exact program, not a shared first verb.
            return other && other->value("kind").toString()=="program" && other->value("steps")==expected;
        }))return post052Envelope(refuse(QStringLiteral("The readings disagree about this search setup. Nothing ran."),"disagree"),request);
    }
    return post052Envelope(*result,request);
}
// The request-local memo is shared by the actual decision and the small
// number of single-reading semantic checks below.
QJsonObject answerLocalVoiceRequest(const QJsonObject &request)
{
    if (const auto next=checkpointKeepingBasic(request)) return *next;
    if (const auto next=numberedHistoryAnswer(request)) return *next;
    if (const auto next=corroboratedBasicSpeech(request)) return *next;
    if (const auto next=post052Answer(request)) return *next;
    const QString transcript = request.value(QLatin1String("transcript")).toString();
    const auto grounded=groundCheckpointCue(groundCurrentDevices(request));
    if (request.value(QLatin1String("mode")).toString() == QLatin1String("readings")) {
        auto r=decideReadings(grounded);
        if (r.value("status_hint").toString()=="agree" && r.value("command").toString()=="search.start" &&
            !StartReadingsAgree(grounded,r.value("chosen_text").toString(),QJsonArray{intentStep(LocalIntent{A::Start})}))
            r=StartDisagreement(false);
        if (r.value("status_hint").toString()=="agree" && IsAuditedWrite(r.value("command").toString())) {
            const auto chosen=r.value("chosen_text").toString();
            const auto expected=decideTyped(chosen).value("steps").toArray();
            if (!WriteReadingsAgree(grounded,chosen,expected))r=WriteDisagreement(false);
        }
        r=enforceQuestion(request,r);
        r.insert(QStringLiteral("interface"), 1);
        r.insert(QStringLiteral("id"), request.value(QLatin1String("id")));
        if (request.contains(QLatin1String("context_revision")))
            r.insert(QStringLiteral("context_revision"), request.value(QLatin1String("context_revision")));
        if (r.value(QLatin1String("kind")) == QLatin1String("clarify"))
            r.insert(QStringLiteral("question_id"), QStringLiteral("q-") + request.value(QLatin1String("id")).toString());
        return r;
    }
    const LocalVoiceInput input = LocalVoiceInputFromRequest(grounded);
    const bool spokenWithReadings = request.value(QLatin1String("final")).toBool(true) && input.speech && !input.pending &&
                                    !request.value(QLatin1String("alternatives")).toArray().isEmpty();
    QJsonObject r = spokenWithReadings ? decideSpokenFinal(grounded, input)
                  : request.value(QLatin1String("final")).toBool(true) ? DecideLocalVoice(input)
                                                                       : DecideLocalVoicePrefix(transcript);
    if (input.speech && request.value("final").toBool(true) && r.value("kind").toString()=="program" &&
        !request.value("alternatives").toArray().isEmpty()) {
        const auto steps=r.value("steps").toArray();
        const bool distance=!steps.isEmpty() && steps.first().toObject().value("capability").toString()=="setup.distance_to_finish_v1";
        if (!distance && HasSearchStart(steps)) {
            const auto accepted=r.value("text").toString(input.text);
            if (!StartReadingsAgree(grounded,accepted,steps,input.pending?&input:nullptr,r.value("choice").toInt(-1)))
                r=StartDisagreement(input.previewStaged);
        }
    }
    if (input.speech && input.pending && request.value("final").toBool(true))
        r=GuardWriteAgreement(r,grounded,input);
    // "the first one" answers a choice the app offered; with none pending (context.pending_choice) it answers nothing.
    if (r.value(QLatin1String("kind")) == QLatin1String("program") &&
        !request.value(QLatin1String("context")).toObject().value(QLatin1String("pending_choice")).toBool()) {
        bool answersChoice = false;
        for (const QJsonValue &step : r.value(QLatin1String("steps")).toArray()) {
            const QJsonObject a = step.toObject().value(QLatin1String("args")).toObject();
            answersChoice = answersChoice || !a.value(QLatin1String("replay_choice")).isNull() && a.contains(QLatin1String("replay_choice")) ||
                            a.value(QLatin1String("pickup_reference")).toInt() == int(LocalPickupReference::ClarificationReply);
        }
        if (answersChoice)
            r = QJsonObject{{"kind", "refuse"}, {"status_hint", "invalid"},
                            {"reason", QStringLiteral("There is no question to answer. Say the whole command.")}};
    }
    // A speed change is the replay's: not when the request names something else as fast or slow (the car, the ghost, the
    // search, the game, typing...) or a person's own speed ("I talk too fast").
    if (r.value(QLatin1String("kind")) == QLatin1String("program")) {
        static const QString things = QStringLiteral(
            "(?:car|cars|ghost|ghosts|comparison\\s+car|search|searches|attempts?|iterations?|simulation|sim|game|fans?|typing|"
            "talking|speaking|speech|voice|computer|pc|cpu|gpu|engine|mouse|music|internet|download|driver|players?)");
        static const QString speedWord = QStringLiteral("(?:faster|slower|quicker|speed\\s*up|slow\\s*down|speed)");
        // the thing next to the speed word ("make the car faster", "speed up the ghost"), or a person's own pace ("I talk too fast")
        static const QRegularExpression other(
            QStringLiteral("\\b%1\\W+(?:\\w+\\W+){0,3}?%2\\b|\\b%2\\W+(?:\\w+\\W+){0,2}?%1\\b|"
                           "\\b(?:i|we|he|she|they)\\s+(?:talk|speak|type|read|think|drive|walk)\\w*\\s+(?:\\w+\\s+)?(?:too|so|really)\\s+(?:fast|slow|quick)")
                .arg(speedWord, things),
            QRegularExpression::CaseInsensitiveOption);
        bool speed = false;
        for (const QJsonValue &step : r.value(QLatin1String("steps")).toArray()) {
            const QString c = step.toObject().value(QLatin1String("capability")).toString();
            speed = speed || c == QLatin1String("viewer.faster") || c == QLatin1String("viewer.slower") || c == QLatin1String("viewer.speed");
        }
        if (speed && other.match(transcript).hasMatch())
            r = QJsonObject{{"kind", "refuse"}, {"status_hint", "invalid"},
                            {"reason", QStringLiteral("Only the replay's playback speed can be changed. Nothing changed.")}};
    }
    // Going somewhere needs one place: a request that names its target in the plural or with all / every / each / list
    // ("show all the checkpoint markers", "list the cp times") lists, it never moves the replay.
    if (r.value(QLatin1String("kind")) == QLatin1String("program")) {
        static const QRegularExpression many(QStringLiteral(
            R"(\b(?:all|every|each)\s+(?:of\s+)?(?:the\s+|my\s+|its\s+)?(?:checkpoint|cp|marker|mark|time|position|split|spot|point)s?\b|\b(?:list|listing)\b|\b(?:checkpoints|cps|markers|marks|times|positions|splits|spots|points)\b)"),
            QRegularExpression::CaseInsensitiveOption);
        bool moves = false;
        for (const QJsonValue &step : r.value(QLatin1String("steps")).toArray())
            moves = moves || step.toObject().value(QLatin1String("capability")).toString() == QLatin1String("viewer.seek");
        if (moves && many.match(transcript).hasMatch())
            r = QJsonObject{{"kind", "refuse"}, {"status_hint", "invalid"},
                            {"reason", QStringLiteral("Which one? Say one place to go to, or \u201clist checkpoints\u201d.")}};
    }
    // A request that cannot run because a part is missing or could mean two things is answered with the question
    // ("Which one? ...", "How many ticks?", "It sounds unfinished. ..."): it asks, it does not refuse.
    if (r.value(QLatin1String("kind")) == QLatin1String("refuse") &&
        r.value(QLatin1String("status_hint")).toString() == QLatin1String("invalid")) {
        QString reason = r.value(QLatin1String("reason")).toString();
        if (reason.startsWith(QLatin1String("Give one unambiguous command")))
            reason = QStringLiteral("Which one do you mean? Say one command.");
        if (reason.contains(u'?') || reason.startsWith(QLatin1String("It sounds unfinished"))) {
            if (reason.endsWith(QLatin1String(" Nothing changed."))) reason.chop(17);
            r = clarify(reason);
        }
    }
    if(!input.pending && request.value("final").toBool(true) && localGpuRequest(transcript).size()>0 &&
       grounded.value("transcript").toString()==transcript &&
       (r.value("kind").toString()=="refuse" || r.value("kind").toString()=="none"))
        r=clarify(QStringLiteral("Choose CUDA or HIP by name, or enable a GPU in Search Devices."));
    r = enforceQuestion(request,r);
    r.insert(QStringLiteral("interface"), 1);
    r.insert(QStringLiteral("id"), request.value(QLatin1String("id")));
    if (request.contains(QLatin1String("context_revision")))
        r.insert(QStringLiteral("context_revision"), request.value(QLatin1String("context_revision")));
    if (r.value(QLatin1String("kind")) == QLatin1String("clarify"))
        r.insert(QStringLiteral("question_id"), QStringLiteral("q-") + request.value(QLatin1String("id")).toString());
    return r;
}


// Do not promote one lucky lower beam spelling into an action. This gate
// wraps the whole answer, including alternate cards, the legacy two-stage
// "readings" route, and the scoped Basic+Start recovery.
QJsonObject guardTopReading(const QJsonObject &request,QJsonObject answer)
{
    const auto mode=request.value("mode").toString();
    const auto rows=request.value("alternatives").toArray();
    const auto kind=answer.value("kind").toString();
    const auto status=answer.value("status_hint").toString();
    if ((mode!="speech" && mode!="readings") || !request.value("final").toBool(true) || rows.isEmpty() ||
        request.value("pending").isObject() || kind=="bind") return answer;
    const auto steps=answer.value("steps").toArray();
    const auto options=answer.value("options").toArray();
    const auto command=VoiceCapabilityAction(answer.value("command").toString());
    const bool choiceMayAct=std::any_of(options.begin(),options.end(),[](const QJsonValue &o) {
        return !readSteps(o.toObject().value("steps").toArray());
    });
    const bool mayAct=(kind=="program" && !readSteps(steps)) || choiceMayAct || status=="navigate" ||
        (status=="agree" && (!command || LocalActionEffect(*command)!=LocalEffect::Read));
    // A previous single-witness Start/Write guard may already have refused.
    // In that case recover only if the complete two-witness check succeeds.
    // Other refusals (for example a scoped competitor, an unsupported mode,
    // a withdrawn plan, or older-host startup) are not eligible for retry.
    const auto reason=answer.value("reason").toString();
    const bool singleWitnessGuard=status=="disagree" && (reason==kStartDisagreement || reason==kWriteDisagreement);
    if (!mayAct && !singleWitnessGuard) return answer;

    const auto repeat=[&] {
        const auto msg=QStringLiteral("I couldn't tell what you said. Say the full command again.");
        const bool staged=request.value("preview_staged").toBool();
        if (mode=="readings" || staged) {
            auto r=refuse(msg,"disagree");
            if(staged)r.insert("restore_preview",true);
            return post052Envelope(r,request);
        }
        return post052Envelope(clarify(msg),request);
    };
    const auto validText=[](const QString &text) {
        return text.size()<=1200 && !text.contains(u'\n') && !text.contains(u'\r') && !text.contains(QChar::Null);
    };
    if (rows.size()>12) return mayAct ? repeat() : answer;
    QString top;
    double best=-std::numeric_limits<double>::infinity();
    for (const auto &row:rows) {
        const auto o=row.toObject();
        const auto score=o.value("logprob");
        const auto text=o.value("text");
        if (o.value("nonfinite").toBool() || !score.isDouble() || !std::isfinite(score.toDouble()) ||
            !text.isString() || !validText(text.toString())) return mayAct ? repeat() : answer;
        if (score.toDouble()>best) { best=score.toDouble();top=text.toString(); }
    }

    const auto original=request.value("transcript").toString();
    // A complete, certain program already produced from the highest words
    // needs no recovery pass. The explicit .50 garble repair is the only
    // direct-speech branch that can emit a program from different evidence
    // without setting "text"; it still needs the check below.
    if (mode=="speech" && kind=="program" && !answer.value("uncertain").toBool() &&
        answer.value("text").toString(original)==top && !noisyBasicSpeech(original))return answer;

    // Recovery may do a full semantic pass per reading. Bound the evidence
    // separately from the input ABI (the production recognizer sends <=4).
    // If a nonstandard beam is too large to verify, ask again instead of
    // approaching the WASM watchdog and falling back to an older module.
    QSet<QString> inMargin;
    qsizetype cost=0;
    for (const auto &row:rows) {
        const auto o=row.toObject();
        const auto text=o.value("text").toString();
        if (o.value("logprob").toDouble()<best-3. || inMargin.contains(text))continue;
        inMargin.insert(text);
        cost+=text.size();
    }
    if (!inMargin.contains(original))cost+=original.size();
    if (inMargin.size()>4 || cost>512)return repeat();

    auto single=request;
    single.insert("mode","speech");
    single.insert("native_final",true);
    single.insert("stable",true);
    single.insert("preview_staged",false);
    single.remove("alternatives");
    // Pure recognition probes, never dispatched. Preserve the advertised
    // host surface, run context and codec; compare all typed steps, not just
    // the first action, recognized noun, or displayed label.
    struct Meaning { QJsonArray steps; bool unresolved=false; };
    QHash<QString,Meaning> meanings;
    const auto meaning=[&](const QString &text) {
        if(auto it=meanings.constFind(text);it!=meanings.cend())return it.value();
        Meaning parsed;
        if (!text.trimmed().isEmpty() && validText(text) && !noisyBasicSpeech(text)) {
            single.insert("transcript",text);
            const auto one=answerLocalVoiceRequest(single);
            if (one.value("kind").toString()=="program" && !one.value("uncertain").toBool()) {
                parsed.steps=one.value("steps").toArray();
            } else {
                // A partially understood instruction is not noise. E.g.
                // "start the search on GPU" cannot authorize dropping the
                // device and starting on the current backend. Keep the
                // parser's explicit refusals plus unresolved qualifiers.
                static const QRegularExpression qualifier(QStringLiteral(
                    R"(\b(?:tree|basic|brute[- ]?force|gpu|cpu|cuda|hip|checkpoint|finish|selected|comparison|before|after|then|between|except|unless|without|only)\b|(?:^|[^a-z])\d)"));
                parsed.unresolved=one.value("reason").toString()!=notUnderstood({}).value("reason").toString() ||
                    qualifier.match(language::NormalizeSpoken(text)).hasMatch();
            }
        }
        meanings.insert(text,parsed);
        return parsed;
    };
    const auto highest=meaning(top);
    if (!highest.steps.isEmpty())return answer;
    if (highest.unresolved)return mayAct ? repeat() : answer;

    const auto surface=[](const QString &text) {
        // Number normalization and discourse/punctuation cleanup prevent
        // repeated recognizer rows or formatting changes from counting twice.
        return language::NormalizeSpoken(text);
    };
    const auto unsafe=[](const QString &text) {
        return classifyQuestion(text)!=RequestShape::Direct || BeamChoiceWithdrawal(language::NormalizeSpoken(text));
    };
    if (!validText(original) || unsafe(original))return mayAct ? repeat() : answer;
    QSet<QString> beamSurfaces;
    QSet<QString> agreeing;
    QJsonArray expected,retained;
    QString chosen;
    double chosenRank=-std::numeric_limits<double>::infinity();
    bool conflict=false;
    const auto witness=[&](const QString &text) {
        if (unsafe(text)) {conflict=true;return false;}
        const auto parsed=meaning(text);
        if (parsed.unresolved) {conflict=true;return false;}
        if (parsed.steps.isEmpty())return false;
        if (expected.isEmpty())expected=parsed.steps;
        else if (parsed.steps!=expected) {conflict=true;return false;}
        agreeing.insert(surface(text));
        return true;
    };
    for (const auto &row:rows) {
        const auto o=row.toObject();
        const auto text=o.value("text").toString();
        beamSurfaces.insert(surface(text));
        const double rank=o.value("logprob").toDouble();
        if (rank<best-3.)continue;
        if (witness(text)) {
            retained.append(o);
            if (rank>chosenRank) {chosenRank=rank;chosen=text;}
        }
    }
    const auto primarySurface=surface(original);
    if (!original.trimmed().isEmpty() && !beamSurfaces.contains(primarySurface)) {
        // The native final may be a genuinely separate reading. If it is
        // already represented by any beam row, it cannot add another vote
        // (or move an out-of-margin reading back into the margin).
        witness(original);
    }
    if (conflict || agreeing.size()<2 || chosen.isEmpty())return (mayAct || !expected.isEmpty()) ? repeat() : answer;
    if (readSteps(expected))return mayAct ? repeat() : answer;
    if (kind=="program" && !answer.value("uncertain").toBool() && steps==expected) {
        if (!answer.contains("text") && chosen!=original)answer.insert("text",chosen);
        return answer;
    }

    // Run the established policy again on *only* the corroborating text.
    // Re-check the full returned program; this cannot grant a capability or
    // bypass a staged plan, explicit review, failure, or required binding.
    auto corroborated=request;
    corroborated.insert("transcript",!original.trimmed().isEmpty() && agreeing.contains(primarySurface)?original:chosen);
    corroborated.insert("alternatives",retained);
    auto safe=answerLocalVoiceRequest(corroborated);
    const auto safeStatus=safe.value("status_hint").toString();
    if (safe.value("kind").toString()=="bind")return safe;
    if (mode=="readings" && safeStatus=="agree" && meaning(safe.value("chosen_text").toString()).steps==expected)
        return safe;
    if (safe.value("kind").toString()=="program" && !safe.value("uncertain").toBool() && safe.value("steps").toArray()==expected) {
        if (!safe.contains("text") && corroborated.value("transcript").toString()!=original)
            safe.insert("text",corroborated.value("transcript"));
        return safe;
    }
    return repeat();
}
} // namespace

QJsonObject AnswerLocalVoiceRequest(const QJsonObject &request)
{
    ProgramMemo().clear();
    return guardTopReading(request,answerLocalVoiceRequest(request));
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
    if (kind == QLatin1String("program") && status == QLatin1String("choice")) {
        d.branch = LocalVoiceDecision::Branch::Choice;
        d.choice = answer.value(QLatin1String("choice")).toInt(-1);
        if (d.choice < 0) { why = QStringLiteral("a choice without its option"); return std::nullopt; }
        return d;
    }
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
        d.message = answer.value(QLatin1String("question")).toString();
        d.branch = LocalVoiceDecision::Branch::Clarify;
        return d;
    }
    if (kind == QLatin1String("refuse") && (status == QLatin1String("cancelled") || status == QLatin1String("unrelated"))) {
        d.branch = status == QLatin1String("cancelled") ? LocalVoiceDecision::Branch::Cancelled : LocalVoiceDecision::Branch::Unrelated;
        d.message = reason;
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
