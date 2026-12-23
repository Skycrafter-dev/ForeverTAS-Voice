#include "local_clarification.h"
#include "local_number_normalizer.h"
#include "app/local_intent.h"
#include <QRegularExpression>
namespace forevertas::language {
QString ClarifyCommand(const QString &raw) {
 if(raw.size()>256||raw.contains('\n')||raw.contains('\r')||raw.contains(QChar::Null))return {};
 const QString text=NormalizeSpoken(raw);
 struct Spec {const char*pattern;const char*question;};
 static const Spec spec[]{
 {R"((?:switch|go|jump|swap) to (?:the )?(?:other|different|another|next) (?:one|thing|item))","Which tab, run, or setting do you mean?"},
 {R"((?:move|shift|put) (?:that|this|the other) (?:thing|one|item)? ?(?:over there|there|over|to another (?:place|position)))","Which item should move, and to which position?"},
 {R"((?:change|set|switch|select|use|pick) (?:the |our |my )?(?:search )?target(?: to)?|change target to (?:it|that|there))","Which target should I select?"},
 {R"((?:change|set|switch|select|use|pick) (?:the |our |my )?(?:search )?(?:strategy|algorithm)(?: to)?)","Which search strategy should I select?"},
 {R"((?:go|take me|jump|skip|seek|move) (?:to |at )?(?:that time|there|a checkpoint|some checkpoint|some time))","Which checkpoint or replay time?"},
 {R"((?:delete|remove|disable|enable|inspect|reset|move) (?:the |that |this |some |a )?(?:pass|modifier)(?: to)?)","Which pass number or name?"},
 {R"((?:open|select|focus|go to) (?:the |my |another )?tab(?: number)?)","Which tab number or name?"},
 {R"((?:rename|name) (?:the |this |my |current )?(?:tab|tas)(?: to)?)","What name should I use?"},
 {R"((?:ping|notify|alert|tell) me (?:when|after|at) (?:it|that|the search)(?: happens| finishes| is done)?)","What result or attempt count should trigger the alert?"},
 {R"((?:delete|shift|change|move|remove) (?:the |my )?inputs(?: (?:from|between|after|at))?)","Which input time or range?"},
 {R"((?:apply|start|stop|undo) (?:it|the other one|something))","Which action do you mean?"},
 {R"(stop)","Pause playback, or stop the search?"}
 };
 static const auto rules=[] {
#ifdef FV_PARSE_MEMO
        const QtliteUncounted uncounted;
#endif
QList<QPair<QRegularExpression,QString>> out;for(const auto &s:spec){
    QRegularExpression rx(QRegularExpression::anchoredPattern(QString::fromLatin1(s.pattern)));rx.optimize();
    out.append({rx,QString::fromLatin1(s.question)});}return out;}();
 for(const auto &[r,question]:rules)if(r.match(text).hasMatch())return question;
 return {};
}
QString ClarifyStructure(const QString &raw) {
 if(raw.size()>256||raw.contains('\n')||raw.contains('\r')||raw.contains(QChar::Null))return {};
 const QString trimmed=raw.trimmed();
 QString text=NormalizeSpoken(raw).toLower();
 // Words people trail off with: not part of the request.
 static const QRegularExpression trailing(R"((?:[\s,.;:!-]+(?:uh+|um+|er+|hmm+|please|thanks|thank you|and thanks|and thank you|please and|for me|could you|can you|would you|will you|okay|ok|yeah|right|so|like|then))+[\s,.;:!-]*$)");
 text.remove(trailing);
 static const QRegularExpression punctuation(R"([\s,.;:!-]+$)");
 text.remove(punctuation);
 text=text.trimmed();
 // Choosing camera mode does not move a camera relative to an object.
 static const QRegularExpression cameraRelative(R"(\b(?:move|shift|nudge|place|bring|push|pull|position)\s+(?:the |my )?camera\b.*\b(?:closer|further|farther|nearer)\b)");
 if(cameraRelative.match(text).hasMatch())return QStringLiteral("Moving the camera relative to an object isn't supported. Nothing changed.");
 static const QRegularExpression repeat(R"(^(?:do|apply|repeat) (?:the |my )?last voice (?:edit|change) again$)");
 if(repeat.match(text).hasMatch())return QStringLiteral("Redo an undone edit, or repeat the previous command?");
 // Cut off where a value must follow: a preposition, a conjunction or a slot name as the last word.
 // Not: a question without its mark ("what is pass four set to"), or "compare with/to" (complete as it is).
 static const QRegularExpression asking(R"(^(?:uh+ |um+ )?(?:what|which|where|when|how|who|why)\b)");
 static const QRegularExpression dangling(R"((?:^|\s)(?:to|at|from|between|by|with|of|and|when|while|than|until|named|called|size|sized)[\s,.;:!-]*$)");
 static const QRegularExpression complete(R"(\bcompare (?:it |them |this |that )?(?:with|to)[\s,.;:!-]*$)");
 // (a question is answered, not completed)
 if(!trimmed.endsWith(u'?')&&!asking.match(text).hasMatch()&&dangling.match(text).hasMatch()&&!complete.match(text).hasMatch())
    return QStringLiteral("It sounds unfinished. Say the whole request.");
 // The object is only a pointer ("that one", "the speed one") and nothing was shown to point at.
 // A bare word that is no command alone and starts commands of more than one kind ("next", "undo"): which one.
 static const QRegularExpression leading(R"(^(?:(?:uh+|um+|er+|so|and|then|okay|ok|now)\s+)+)");
 const QString bare=QString(text).remove(leading).trimmed();
 // Except undo / redo: alone they act on the most recent voice edit (each reverses the other).
 static const QRegularExpression undoRedo(R"(^(?:undo|redo)$)",QRegularExpression::CaseInsensitiveOption);
 if(!bare.isEmpty()&&!bare.contains(u' ')&&!undoRedo.match(bare).hasMatch()&&ClarifyCommand(raw).isEmpty()){
    const QStringList starts=forevertas::app::LocalCommandsStartingWith(bare);
    if(starts.size()>1){
        QStringList shown;for(const auto&e:starts.mid(0,3))shown<<QStringLiteral("\u201c%1\u201d").arg(e);
        return QStringLiteral("Which one? For example %1.").arg(shown.join(QStringLiteral(" or ")));
    }
 }
 // The whole request is a verb and "that one" / "the <word> one" ("draw that one", "use the speed one"); "this one"
 // is the current tab or result, and "..., that one" after a request only restates it.
 static const QRegularExpression pointer(R"(^(?:[a-z]+ ){1,2}(?:that|the other|the (?!(?:first|second|third|fourth|fifth|last|next|previous|same|best|worst|current|selected|new|old|latest|top|fastest|slowest|final)\b)[a-z]+) (?:one|1)$)");
 if(pointer.match(text).hasMatch())return QStringLiteral("Which one do you mean?");
 return {};
}
}
