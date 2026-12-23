#pragma once
// The literal text a match of a pattern must contain, to refuse most texts without running PCRE2 over them.
//
// NeededText reads a pattern into sets: every match contains at least one literal of each set. It only claims what it
// is sure of: syntax it does not know gives no sets, and so no refusals. PairsOf(text) marks the letters and pairs of
// letters of a text. A literal with a mark missing is not in the text; one with all of them may still not be there, so
// this answers "no match" or "ask PCRE2", never "match".
#include <algorithm>
#include <bitset>
#include <cstdint>
#include <string>
#include <vector>

namespace qtlite {

// Case is folded for every pattern (also the two letters outside ASCII that PCRE2 folds to k and s).
inline char16_t NeededFold(char16_t c) {
    return c >= u'A' && c <= u'Z' ? char16_t(c + 32) : c == 0x212a ? u'k' : c == 0x17f ? u's' : c;
}
using Pairs = std::bitset<2048>;
inline std::uint16_t PairMark(char16_t a, char16_t b) { return std::uint16_t((a * 37u + b * 1031u) & 2047u); }
inline std::uint16_t LetterMark(char16_t a) { return std::uint16_t((a * 53u + 977u) & 2047u); }
inline Pairs PairsOf(const std::u16string &text) {
    Pairs marks;
    char16_t before = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char16_t c = NeededFold(text[i]);
        marks[LetterMark(c)] = true;
        if (i) marks[PairMark(before, c)] = true;
        before = c;
    }
    return marks;
}

class NeededText {
public:
    using Set = std::vector<std::u16string>;  // one of these
    // The marks of the strongest sets: per set the number of literals, per literal the number of marks and the marks.
    static std::vector<std::uint16_t> Of(const std::u16string &pattern) {
        NeededText reader(pattern);
        auto sets = reader.Alternatives();
        if (reader.unknown_ || reader.at_ != pattern.size()) return {};
        std::stable_sort(sets.begin(), sets.end(), Stronger);
        if (sets.size() > 4) sets.resize(4);
        std::vector<std::uint16_t> marks;
        for (const auto &set : sets) {
            marks.push_back(std::uint16_t(set.size()));
            for (const auto &literal : set) {
                const size_t n = std::min<size_t>(literal.size(), 12);
                marks.push_back(std::uint16_t(n == 1 ? 1 : n - 1));
                if (n == 1) marks.push_back(LetterMark(literal[0]));
                for (size_t i = 1; i < n; ++i) marks.push_back(PairMark(literal[i - 1], literal[i]));
            }
        }
        return marks;
    }
    static bool MayMatch(const std::vector<std::uint16_t> &needed, const Pairs &text) {
        for (size_t i = 0; i < needed.size();) {
            bool any = false;
            for (int literals = needed[i++]; literals > 0; --literals) {
                const size_t end = i + 1 + needed[i];
                if (!any) {
                    any = true;
                    for (size_t k = i + 1; k < end && any; ++k) any = text[needed[k]];
                }
                i = end;
            }
            if (!any) return false;
        }
        return true;
    }

private:
    explicit NeededText(const std::u16string &p) : p_(p) {}
    static size_t Shortest(const Set &s) {
        size_t n = ~size_t(0);
        for (const auto &l : s) n = std::min(n, l.size());
        return n;
    }
    static bool Stronger(const Set &a, const Set &b) {
        const auto x = std::min<size_t>(Shortest(a), 4), y = std::min<size_t>(Shortest(b), 4);
        return x != y ? x > y : a.size() < b.size();
    }
    bool More() const { return !unknown_ && at_ < p_.size(); }
    char16_t Peek(size_t ahead = 0) const { return at_ + ahead < p_.size() ? p_[at_ + ahead] : u'\0'; }

    // a|b|c up to ")" or the end.
    std::vector<Set> Alternatives() {
        std::vector<Set> all = Sequence();
        bool several = false, none = all.empty();
        Set any;
        auto take = [&](const std::vector<Set> &branch) {
            if (branch.empty()) { none = true; return; }
            const auto &best = *std::min_element(branch.begin(), branch.end(), Stronger);
            any.insert(any.end(), best.begin(), best.end());
        };
        while (More() && Peek() == u'|') {
            if (!several) take(all);
            several = true;
            ++at_;
            take(Sequence());
        }
        if (!several) return all;
        if (none || any.size() > 64) return {};
        return {any};
    }

    enum class Times { Once, Repeated, Maybe };
    Times Quantifier() {
        Times t = Times::Once;
        const char16_t c = Peek();
        if (c == u'*' || c == u'?') { t = Times::Maybe; ++at_; }
        else if (c == u'+') { t = Times::Repeated; ++at_; }
        else if (c == u'{') {
            if (Peek(1) < u'0' || Peek(1) > u'9') { unknown_ = true; return t; }
            const size_t close = p_.find(u'}', at_);
            if (close == std::u16string::npos) { unknown_ = true; return t; }
            size_t i = at_ + 1;
            bool some = false;
            for (; i < close && p_[i] >= u'0' && p_[i] <= u'9'; ++i) some = some || p_[i] != u'0';
            for (; i < close; ++i)
                if (p_[i] != u',' && (p_[i] < u'0' || p_[i] > u'9')) { unknown_ = true; return t; }
            t = some ? Times::Repeated : Times::Maybe;
            at_ = close + 1;
        } else return t;
        if (Peek() == u'?' || Peek() == u'+') ++at_;  // lazy, possessive
        return t;
    }

    std::vector<Set> Sequence() {
        std::vector<Set> sets;
        std::u16string run;
        const auto flush = [&] { if (!run.empty()) sets.push_back({run}); run.clear(); };
        while (More() && Peek() != u'|' && Peek() != u')') {
            const char16_t c = p_[at_++];
            char16_t literal = 0;
            if (c == u'(') {
                flush();
                bool counts = true;
                if (Peek() == u'*') { unknown_ = true; break; }
                if (Peek() == u'?') {
                    ++at_;
                    const char16_t k = p_.size() > at_ ? p_[at_++] : u'\0';
                    if (k == u':' || k == u'=' || k == u'>') {}
                    else if (k == u'!') counts = false;
                    else if (k == u'<' && (Peek() == u'=' || Peek() == u'!')) counts = p_[at_++] == u'=';
                    else if (k == u'<') {
                        at_ = p_.find(u'>', at_);
                        if (at_ == std::u16string::npos) { unknown_ = true; break; }
                        ++at_;
                    } else { unknown_ = true; break; }
                }
                auto inner = Alternatives();
                if (unknown_ || Peek() != u')') { unknown_ = true; break; }
                ++at_;
                if (Quantifier() != Times::Maybe && counts) sets.insert(sets.end(), inner.begin(), inner.end());
                continue;
            }
            if (c == u'[') { flush(); Class(); Quantifier(); continue; }
            if (c == u'.' || c == u'^' || c == u'$') { flush(); Quantifier(); continue; }
            if (c == u'\\') {
                const char16_t e = Peek();
                ++at_;
                const bool word = (e >= u'a' && e <= u'z') || (e >= u'A' && e <= u'Z') || (e >= u'0' && e <= u'9') || e > 127 || !e;
                if (!word) literal = e;
                else {
                    flush();
                    if (e == u'x' || e == u'p' || e == u'P') {
                        if (Peek() != u'{') { unknown_ = true; break; }
                        at_ = p_.find(u'}', at_);
                        if (at_ == std::u16string::npos) { unknown_ = true; break; }
                        ++at_;
                    } else if (e >= u'1' && e <= u'9') {
                        while (Peek() >= u'0' && Peek() <= u'9') ++at_;
                    } else if (std::u16string(u"bBdDsSwWAzZGnrtRhHvV").find(e) == std::u16string::npos) { unknown_ = true; break; }
                    Quantifier();
                    continue;
                }
            } else if (c == u'*' || c == u'+' || c == u'?' || c == u'{') { unknown_ = true; break; }
            else literal = c;
            literal = NeededFold(literal);
            const auto times = Quantifier();
            if (literal > 127) { flush(); continue; }
            if (times == Times::Maybe) { flush(); continue; }
            run += literal;
            if (times == Times::Repeated) { flush(); run = literal; }  // its last one is next to what follows
        }
        flush();
        return sets;
    }

    void Class() {
        if (Peek() == u'^') ++at_;
        if (Peek() == u']') ++at_;
        while (at_ < p_.size() && p_[at_] != u']') {
            if (p_[at_] == u'[' && (Peek(1) == u':' || Peek(1) == u'.' || Peek(1) == u'=')) { unknown_ = true; return; }
            at_ += p_[at_] == u'\\' ? 2 : 1;
        }
        if (at_ >= p_.size()) { unknown_ = true; return; }
        ++at_;
    }

    const std::u16string &p_;
    size_t at_ = 0;
    bool unknown_ = false;
};

}  // namespace qtlite
