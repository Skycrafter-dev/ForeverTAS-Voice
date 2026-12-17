// One request parses the same text several times (the N-best ranking, the card's options and the
// witness each parse every reading). ParseLocalIntent depends only on its text (its only statics are
// compiled-pattern caches), so within one request each text is parsed once. The link wraps the
// symbol (-Wl,--wrap), so the app's sources stay as imported; fvoice::Understand clears the memo
// at the start of every request.
#include "app/local_intent.h"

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
    auto intent = FV_CAT(__real_, FV_PARSE_SYMBOL)(text, problem);
    if (memo.size() >= 64) memo.clear();
    memo.insert(text, {intent, problem});
    return intent;
}

namespace fvoice {
void ClearParseMemo() { Memo().clear(); }
}  // namespace fvoice
