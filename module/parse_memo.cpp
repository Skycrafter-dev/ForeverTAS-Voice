// One request parses the same text several times (the N-best ranking, the card's options and the
// witness each parse every reading). ParseLocalIntent depends only on its text (its only statics are
// compiled-pattern caches), so within one request each text is parsed once. The link wraps the
// symbol (-Wl,--wrap), so the app's sources stay as imported; fvoice::Understand clears the memo
// at the start of every request. The wrap reaches the other files only: the parses that
// local_intent.cpp starts itself come through ParseTextAgain. Without it, "what is this and what
// is that and ..." parses every rest again inside every rest before it (2^n for n joints).
#include "app/local_intent.h"
#include "module/work.h"

#include <QHash>
#include <QString>

#include <optional>
#include <utility>

using forevertas::app::LocalIntent;
#define FV_PARSE_SYMBOL _ZN10forevertas3app16ParseLocalIntentERK7QStringRS1_
#define FV_CAT2(a, b) a##b
#define FV_CAT(a, b) FV_CAT2(a, b)

extern "C" std::optional<LocalIntent> FV_CAT(__real_, FV_PARSE_SYMBOL)(const QString &text, QString &problem);

namespace {
QHash<QString, std::pair<std::optional<LocalIntent>, QString>> &Memo()
{
    static QHash<QString, std::pair<std::optional<LocalIntent>, QString>> memo;
    return memo;
}
}  // namespace

extern "C" std::optional<LocalIntent> FV_CAT(__wrap_, FV_PARSE_SYMBOL)(const QString &text, QString &problem)
{
    auto &memo = Memo();
    if (const auto it = memo.constFind(text); it != memo.cend()) {
        problem = it->second;
        return it->first;
    }
    // A parse may start another one inside it. The last rest of a sentence is parsed first, so they stay a few deep;
    // each level takes about 5 KiB of the 64 KiB stack, and past that there is no answer but a crash.
    static int depth = 0;
    if (depth >= 6) fvoice::StopWork();
    if (fvoice::OutOfWork()) {
        problem = QString::fromLatin1(fvoice::kTooMuchWork);
        return {};
    }
    ++depth;
    auto intent = FV_CAT(__real_, FV_PARSE_SYMBOL)(text, problem);
    --depth;
    if (memo.size() >= 512) memo.clear();
    memo.insert(text, {intent, problem});
    return intent;
}

namespace forevertas::app {
std::optional<LocalIntent> ParseTextAgain(const QString &text, QString &problem)
{
    return FV_CAT(__wrap_, FV_PARSE_SYMBOL)(text, problem);
}
}  // namespace forevertas::app

namespace fvoice {
void ClearParseMemo() { Memo().clear(); }
}  // namespace fvoice
