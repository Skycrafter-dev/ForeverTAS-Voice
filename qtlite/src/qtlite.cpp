// qtlite implementation. Behaviour follows Qt 6.9 (checked against it by tools/compare-builds.py).
#define PCRE2_CODE_UNIT_WIDTH 16
#ifndef PCRE2_STATIC
#define PCRE2_STATIC
#endif
#include "pcre2.h"
#include "qtlite.h"
#include "qtlite_needed.h"

#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>

// ---------------------------------------------------------------------------
// QChar
namespace {
bool inRange(char16_t c, char16_t a, char16_t b) { return c >= a && c <= b; }
int decimalDigit(char16_t c) {
    static const char16_t zeros[] = {0x30, 0x660, 0x6f0, 0x7c0, 0x966, 0x9e6, 0xa66, 0xae6, 0xb66, 0xbe6, 0xc66, 0xce6,
                                     0xd66, 0xe50, 0xed0, 0xf20, 0x1040, 0x17e0, 0x1810, 0xff10};
    for (char16_t z : zeros)
        if (c >= z && c <= z + 9) return int(c - z);
    return -1;
}
bool letter(char16_t c) {
    if (c < 0x80) return (c | 0x20) >= 'a' && (c | 0x20) <= 'z';
    if (c < 0x100) return c == 0xaa || c == 0xb5 || c == 0xba || (c >= 0xc0 && c != 0xd7 && c != 0xf7);
    return inRange(c, 0x100, 0x2af) || inRange(c, 0x370, 0x373) || inRange(c, 0x376, 0x377) || inRange(c, 0x37b, 0x37d) ||
           c == 0x37f || c == 0x386 || inRange(c, 0x388, 0x3ff) || inRange(c, 0x400, 0x481) || inRange(c, 0x48a, 0x52f) ||
           inRange(c, 0x531, 0x556) || inRange(c, 0x561, 0x587) || inRange(c, 0x5d0, 0x5ea) || inRange(c, 0x620, 0x64a) ||
           inRange(c, 0x1e00, 0x1fff) || inRange(c, 0x3041, 0x3096) || inRange(c, 0x30a1, 0x30fa) ||
           inRange(c, 0x4e00, 0x9fff) || inRange(c, 0xac00, 0xd7a3) || inRange(c, 0xff21, 0xff3a) || inRange(c, 0xff41, 0xff5a);
}
bool otherNumber(char16_t c) {
    return c == 0xb2 || c == 0xb3 || c == 0xb9 || inRange(c, 0xbc, 0xbe) || inRange(c, 0x2070, 0x2079) ||
           inRange(c, 0x2080, 0x2089) || inRange(c, 0x2150, 0x2189) || inRange(c, 0x2460, 0x249b);
}
// Simple one-to-one case pairs (Latin-1, Latin Extended-A/B parts, Greek, Cyrillic, Armenian).
char16_t lowerOf(char16_t c) {
    if (c < 0x80) return (c >= 'A' && c <= 'Z') ? char16_t(c + 32) : c;
    if (c >= 0xc0 && c <= 0xde && c != 0xd7) return char16_t(c + 32);
    if (c == 0x178) return 0xff;
    if ((inRange(c, 0x100, 0x12f) || inRange(c, 0x132, 0x137) || inRange(c, 0x14a, 0x177)) && !(c & 1)) return char16_t(c + 1);
    if ((inRange(c, 0x139, 0x148) || inRange(c, 0x179, 0x17e)) && (c & 1)) return char16_t(c + 1);
    if (c == 0x1c4 || c == 0x1c7 || c == 0x1ca || c == 0x1f1) return char16_t(c + 2);
    if (c == 0x1c5 || c == 0x1c8 || c == 0x1cb || c == 0x1f2) return char16_t(c + 1);
    if (inRange(c, 0x1cd, 0x1dc) && (c & 1)) return char16_t(c + 1);
    if ((inRange(c, 0x1de, 0x1ef) || inRange(c, 0x1f8, 0x21f) || inRange(c, 0x222, 0x233)) && !(c & 1)) return char16_t(c + 1);
    if (inRange(c, 0x391, 0x3a9) && c != 0x3a2) return char16_t(c + 32);
    if (c == 0x386) return 0x3ac;
    if (inRange(c, 0x388, 0x38a)) return char16_t(c + 37);
    if (c == 0x38c) return 0x3cc;
    if (c == 0x38e || c == 0x38f) return char16_t(c + 63);
    if (inRange(c, 0x410, 0x42f)) return char16_t(c + 32);
    if (inRange(c, 0x400, 0x40f)) return char16_t(c + 80);
    if ((inRange(c, 0x460, 0x481) || inRange(c, 0x48a, 0x4bf) || inRange(c, 0x4d0, 0x52f)) && !(c & 1)) return char16_t(c + 1);
    if (inRange(c, 0x4c1, 0x4ce) && (c & 1)) return char16_t(c + 1);
    if (c == 0x4c0) return 0x4cf;
    if (inRange(c, 0x531, 0x556)) return char16_t(c + 48);
    if (inRange(c, 0x1e00, 0x1e95) && !(c & 1)) return char16_t(c + 1);
    if (inRange(c, 0x1ea0, 0x1eff) && !(c & 1)) return char16_t(c + 1);
    if (inRange(c, 0xff21, 0xff3a)) return char16_t(c + 32);
    return c;
}
char16_t upperOf(char16_t c) {
    if (c < 0x80) return (c >= 'a' && c <= 'z') ? char16_t(c - 32) : c;
    if (c >= 0xe0 && c <= 0xfe && c != 0xf7) return char16_t(c - 32);
    if (c == 0xff) return 0x178;
    if (c == 0xb5) return 0x39c;
    if ((inRange(c, 0x101, 0x12f) || inRange(c, 0x133, 0x137) || inRange(c, 0x14b, 0x177)) && (c & 1)) return char16_t(c - 1);
    if ((inRange(c, 0x13a, 0x148) || inRange(c, 0x17a, 0x17e)) && !(c & 1)) return char16_t(c - 1);
    if (c == 0x131) return 'I';
    if (c == 0x17f) return 'S';
    if (c == 0x1c6 || c == 0x1c9 || c == 0x1cc || c == 0x1f3) return char16_t(c - 2);
    if (c == 0x1c5 || c == 0x1c8 || c == 0x1cb || c == 0x1f2) return char16_t(c - 1);
    if (inRange(c, 0x1ce, 0x1dc) && !(c & 1)) return char16_t(c - 1);
    if ((inRange(c, 0x1df, 0x1ef) || inRange(c, 0x1f9, 0x21f) || inRange(c, 0x223, 0x233)) && (c & 1)) return char16_t(c - 1);
    if (inRange(c, 0x3b1, 0x3c9) && c != 0x3c2) return char16_t(c - 32);
    if (c == 0x3c2) return 0x3a3;
    if (c == 0x3ac) return 0x386;
    if (inRange(c, 0x3ad, 0x3af)) return char16_t(c - 37);
    if (c == 0x3cc) return 0x38c;
    if (c == 0x3cd || c == 0x3ce) return char16_t(c - 63);
    if (inRange(c, 0x430, 0x44f)) return char16_t(c - 32);
    if (inRange(c, 0x450, 0x45f)) return char16_t(c - 80);
    if ((inRange(c, 0x461, 0x481) || inRange(c, 0x48b, 0x4bf) || inRange(c, 0x4d1, 0x52f)) && (c & 1)) return char16_t(c - 1);
    if (inRange(c, 0x4c2, 0x4ce) && !(c & 1)) return char16_t(c - 1);
    if (c == 0x4cf) return 0x4c0;
    if (inRange(c, 0x561, 0x586)) return char16_t(c - 48);
    if (inRange(c, 0x1e01, 0x1e95) && (c & 1)) return char16_t(c - 1);
    if (inRange(c, 0x1ea1, 0x1eff) && (c & 1)) return char16_t(c - 1);
    if (inRange(c, 0xff41, 0xff5a)) return char16_t(c - 32);
    return c;
}
}  // namespace

bool QChar::isSpace() const noexcept {
    const char16_t c = u;
    return c == 0x20 || (c >= 0x09 && c <= 0x0d) ||
           (c > 127 && (c == 0x85 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 ||
                        c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000));
}
bool QChar::isDigit() const noexcept { return decimalDigit(u) >= 0; }
bool QChar::isNumber() const noexcept { return decimalDigit(u) >= 0 || otherNumber(u); }
bool QChar::isLetter() const noexcept { return letter(u); }
bool QChar::isLetterOrNumber() const noexcept { return letter(u) || isNumber(); }
bool QChar::isPunct() const noexcept {
    const char16_t c = u;
    if (c < 0x80) return std::strchr("!\"#%&'()*,-./:;?@[\\]_{}", char(c)) != nullptr && c != 0;
    return c == 0xa1 || c == 0xa7 || c == 0xab || c == 0xb6 || c == 0xb7 || c == 0xbb || c == 0xbf ||
           (c >= 0x2010 && c <= 0x2027) || (c >= 0x2030 && c <= 0x205e) || (c >= 0x3001 && c <= 0x3003);
}
bool QChar::isUpper() const noexcept { return lowerOf(u) != u; }
bool QChar::isLower() const noexcept { return upperOf(u) != u || u == 0xdf; }
int QChar::digitValue() const noexcept {
    const int d = decimalDigit(u);
    if (d >= 0) return d;
    if (u == 0xb2) return 2;
    if (u == 0xb3) return 3;
    if (u == 0xb9) return 1;
    return -1;
}
QChar QChar::toLower() const noexcept { return QChar(lowerOf(u)); }
QChar QChar::toUpper() const noexcept { return QChar(upperOf(u)); }

// ---------------------------------------------------------------------------
// QByteArray
QByteArray QByteArray::toLower() const {
    std::string s = d;
    for (auto &c : s)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return QByteArray(s);
}
QByteArray QByteArray::toHex() const {
    static const char *hex = "0123456789abcdef";
    std::string s;
    for (unsigned char c : d) { s += hex[c >> 4]; s += hex[c & 15]; }
    return QByteArray(s);
}

// ---------------------------------------------------------------------------
// QString: conversions
QString QString::fromUtf8(const char *s, qsizetype n) {
    QString r;
    if (!s) return r;
    const size_t len = n < 0 ? std::strlen(s) : size_t(n);
    const auto *b = reinterpret_cast<const unsigned char *>(s);
    r.d.reserve(len);
    size_t i = 0;
    while (i < len) {
        const unsigned c = b[i];
        if (c < 0x80) { r.d += char16_t(c); ++i; continue; }
        int extra = c >= 0xf0 && c <= 0xf4 ? 3 : c >= 0xe0 ? 2 : c >= 0xc2 && c < 0xe0 ? 1 : -1;
        if (c >= 0xf5) extra = -1;
        if (extra < 0 || i + size_t(extra) >= len + (extra == 0)) {
            if (extra < 0 || i + size_t(extra) > len - 1 + 1) { r.d += char16_t(0xfffd); ++i; continue; }
        }
        char32_t cp = c & (0x3f >> extra);
        bool ok = i + size_t(extra) < len + 0 || i + size_t(extra) <= len - 1;
        ok = i + size_t(extra) <= len - 1;
        for (int k = 1; ok && k <= extra; ++k) {
            const unsigned cc = b[i + size_t(k)];
            if ((cc & 0xc0) != 0x80) ok = false;
            else cp = (cp << 6) | (cc & 0x3f);
        }
        if (ok && ((extra == 2 && cp < 0x800) || (extra == 3 && (cp < 0x10000 || cp > 0x10ffff)) ||
                   (cp >= 0xd800 && cp <= 0xdfff)))
            ok = false;
        if (!ok) { r.d += char16_t(0xfffd); ++i; continue; }
        if (cp >= 0x10000) {
            cp -= 0x10000;
            r.d += char16_t(0xd800 + (cp >> 10));
            r.d += char16_t(0xdc00 + (cp & 0x3ff));
        } else {
            r.d += char16_t(cp);
        }
        i += size_t(extra) + 1;
    }
    return r;
}
QString QString::fromLatin1(const char *s, qsizetype n) {
    QString r;
    if (!s) return r;
    const size_t len = n < 0 ? std::strlen(s) : size_t(n);
    r.d.reserve(len);
    for (size_t i = 0; i < len; ++i) r.d += char16_t(uint8_t(s[i]));
    return r;
}
QByteArray QString::toUtf8() const {
    std::string s;
    s.reserve(d.size());
    for (size_t i = 0; i < d.size(); ++i) {
        char32_t c = d[i];
        if (QChar::isHighSurrogate(c) && i + 1 < d.size() && QChar::isLowSurrogate(d[i + 1])) {
            c = 0x10000 + ((c - 0xd800) << 10) + (d[i + 1] - 0xdc00);
            ++i;
        } else if (QChar::isHighSurrogate(c) || QChar::isLowSurrogate(c)) {
            c = '?';
        }
        if (c < 0x80) s += char(c);
        else if (c < 0x800) { s += char(0xc0 | (c >> 6)); s += char(0x80 | (c & 0x3f)); }
        else if (c < 0x10000) { s += char(0xe0 | (c >> 12)); s += char(0x80 | ((c >> 6) & 0x3f)); s += char(0x80 | (c & 0x3f)); }
        else { s += char(0xf0 | (c >> 18)); s += char(0x80 | ((c >> 12) & 0x3f)); s += char(0x80 | ((c >> 6) & 0x3f)); s += char(0x80 | (c & 0x3f)); }
    }
    return QByteArray(s);
}
QByteArray QString::toLatin1() const {
    std::string s;
    for (char16_t c : d) s += c < 0x100 ? char(c) : '?';
    return QByteArray(s);
}

// ---------------------------------------------------------------------------
// QString: pieces
QString QString::mid(qsizetype pos, qsizetype n) const {
    const qsizetype len = size();
    if (pos > len) return {};
    if (pos < 0) {
        if (n < 0 || n + pos >= len) return *this;
        if (n + pos <= 0) return {};
        n += pos;
        pos = 0;
    } else if (size_t(n) > size_t(len - pos)) {
        n = len - pos;
    }
    return QString(d.substr(size_t(pos), size_t(n)));
}
QString QString::left(qsizetype n) const {
    if (size_t(n) >= size_t(size())) return *this;
    return QString(d.substr(0, size_t(n)));
}
QString QString::right(qsizetype n) const {
    if (size_t(n) >= size_t(size())) return *this;
    return QString(d.substr(d.size() - size_t(n)));
}
QString QString::section(QChar sep, qsizetype start, qsizetype end) const { return section(QString(sep), start, end); }
QString QString::section(const QString &sep, qsizetype start, qsizetype end) const {
    const QStringList parts = split(sep, Qt::KeepEmptyParts);
    const qsizetype n = parts.size();
    if (start < 0) start += n;
    if (end < 0) end += n;
    if (start >= n || end < 0 || start > end) return {};
    if (start < 0) start = 0;
    QString r;
    for (qsizetype i = start; i <= end && i < n; ++i) {
        if (i > start) r += sep;
        r += parts[i];
    }
    return r;
}
QString QString::toLower() const {
    qtliteWork += d.size();
    QString r;
    r.d.reserve(d.size());
    for (char16_t c : d) {
        if (c == 0x130) { r.d += u'i'; r.d += char16_t(0x307); continue; }
        r.d += lowerOf(c);
    }
    return r;
}
QString QString::toUpper() const {
    QString r;
    r.d.reserve(d.size());
    for (char16_t c : d) {
        if (c == 0xdf) { r.d += u"SS"; continue; }
        r.d += upperOf(c);
    }
    return r;
}
QString QString::trimmed() const {
    size_t b = 0, e = d.size();
    while (b < e && QChar(d[b]).isSpace()) ++b;
    while (e > b && QChar(d[e - 1]).isSpace()) --e;
    if (b == 0 && e == d.size()) return *this;
    return QString(d.substr(b, e - b));
}
QString QString::simplified() const {
    qtliteWork += 4 * d.size();
    QString r;
    r.d.reserve(d.size());
    bool space = false;
    for (char16_t c : d) {
        if (QChar(c).isSpace()) { space = !r.d.empty(); continue; }
        if (space) r.d += u' ';
        space = false;
        r.d += c;
    }
    return r;
}
QString QString::leftJustified(qsizetype width, QChar fill, bool truncate) const {
    if (size() < width) { QString r = *this; r.d.append(size_t(width - size()), fill.unicode()); return r; }
    return truncate ? left(width) : *this;
}
QString QString::rightJustified(qsizetype width, QChar fill, bool truncate) const {
    if (size() < width) { QString r(width - size(), fill); r.d += d; return r; }
    return truncate ? left(width) : *this;
}
QString QString::repeated(qsizetype times) const {
    QString r;
    for (qsizetype i = 0; i < times; ++i) r.d += d;
    return r;
}

// ---------------------------------------------------------------------------
// QString: search
namespace {
bool eqChar(char16_t a, char16_t b, Qt::CaseSensitivity cs) {
    return a == b || (cs == Qt::CaseInsensitive && lowerOf(a) == lowerOf(b));
}
bool eqAt(const std::u16string &h, size_t at, const std::u16string &n, Qt::CaseSensitivity cs) {
    if (at + n.size() > h.size()) return false;
    for (size_t i = 0; i < n.size(); ++i)
        if (!eqChar(h[at + i], n[i], cs)) return false;
    return true;
}
}  // namespace
bool QString::startsWith(const QString &s, Qt::CaseSensitivity cs) const { return eqAt(d, 0, s.d, cs); }
bool QString::startsWith(QChar c, Qt::CaseSensitivity cs) const { return !d.empty() && eqChar(d.front(), c.unicode(), cs); }
bool QString::endsWith(const QString &s, Qt::CaseSensitivity cs) const {
    return s.d.size() <= d.size() && eqAt(d, d.size() - s.d.size(), s.d, cs);
}
bool QString::endsWith(QChar c, Qt::CaseSensitivity cs) const { return !d.empty() && eqChar(d.back(), c.unicode(), cs); }
namespace {
inline char16_t folded(char16_t c) {
    if (c < 0x80) return unsigned(c) - unsigned('A') < 26u ? char16_t(c + 32) : c;
    return lowerOf(c);
}
inline char16_t unit(char16_t c) { return c; }
inline char16_t unit(char c) { return char16_t(uint8_t(c)); }
// The first unit decides nearly every position, so it is tested on its own. n > 0.
template <typename N>
qsizetype findText(const std::u16string &text, const N *s, size_t n, size_t from, Qt::CaseSensitivity cs) {
    const char16_t *h = text.data();
    const size_t len = text.size();
    if (n > len || from > len - n) return -1;
    qtliteWork += 12 + (len - from) / 16;
    const size_t last = len - n;
    if (cs == Qt::CaseSensitive) {
        const char16_t first = unit(s[0]);
        // Four units at a time over the ones that cannot start the needle.
        constexpr uint64_t ones = 0x0001000100010001ull, high = 0x8000800080008000ull;
        for (size_t i = from; i <= last; ++i) {
            for (uint64_t x; i + 3 <= last; i += 4) {
                std::memcpy(&x, h + i, sizeof x);
                x ^= ones * first;
                if ((x - ones) & ~x & high) break;
            }
            if (i > last) return -1;
            if (h[i] != first) continue;
            size_t k = 1;
            while (k < n && h[i + k] == unit(s[k])) ++k;
            if (k == n) return qsizetype(i);
        }
        return -1;
    }
    const char16_t first = folded(unit(s[0]));
    for (size_t i = from; i <= last; ++i) {
        if (folded(h[i]) != first) continue;
        size_t k = 1;
        while (k < n && folded(h[i + k]) == folded(unit(s[k]))) ++k;
        if (k == n) return qsizetype(i);
    }
    return -1;
}
bool textAt(const std::u16string &text, size_t at, const char *s, size_t n, Qt::CaseSensitivity cs) {
    if (at + n > text.size()) return false;
    for (size_t i = 0; i < n; ++i)
        if (!eqChar(text[at + i], unit(s[i]), cs)) return false;
    return true;
}
// Length of plain ASCII text, or -1 (UTF-8: goes through a QString).
qsizetype asciiLength(const char *s) {
    qsizetype n = 0;
    for (; s && s[n]; ++n)
        if (uint8_t(s[n]) >= 0x80) return -1;
    return n;
}
}  // namespace
qsizetype QString::indexOf(const QString &s, qsizetype from, Qt::CaseSensitivity cs) const {
    const qsizetype len = size();
    if (from < 0) from = std::max<qsizetype>(from + len, 0);
    if (from > len) return -1;
    if (s.isEmpty()) return from;
    return findText(d, s.d.data(), s.d.size(), size_t(from), cs);
}
qsizetype QString::indexOf(QLatin1String s, qsizetype from, Qt::CaseSensitivity cs) const {
    const qsizetype len = size();
    if (from < 0) from = std::max<qsizetype>(from + len, 0);
    if (from > len) return -1;
    if (s.isEmpty()) return from;
    return findText(d, s.data(), size_t(s.size()), size_t(from), cs);
}
qsizetype QString::indexOf(const char *s, qsizetype from, Qt::CaseSensitivity cs) const {
    const qsizetype n = asciiLength(s);
    return n < 0 ? indexOf(QString(s), from, cs) : indexOf(QLatin1String(s, n), from, cs);
}
bool QString::contains(QLatin1String s, Qt::CaseSensitivity cs) const { return indexOf(s, 0, cs) >= 0; }
bool QString::startsWith(QLatin1String s, Qt::CaseSensitivity cs) const { return textAt(d, 0, s.data(), size_t(s.size()), cs); }
bool QString::startsWith(const char *s, Qt::CaseSensitivity cs) const {
    const qsizetype n = asciiLength(s);
    return n < 0 ? startsWith(QString(s), cs) : textAt(d, 0, s, size_t(n), cs);
}
bool QString::endsWith(QLatin1String s, Qt::CaseSensitivity cs) const {
    return s.size() <= size() && textAt(d, size_t(size() - s.size()), s.data(), size_t(s.size()), cs);
}
bool QString::isText(const char *utf8) const {
    const qsizetype n = asciiLength(utf8);
    return n < 0 ? *this == QString(utf8) : n == size() && textAt(d, 0, utf8, size_t(n), Qt::CaseSensitive);
}
qsizetype QString::indexOf(QChar c, qsizetype from, Qt::CaseSensitivity cs) const {
    const qsizetype len = size();
    if (from < 0) from = std::max<qsizetype>(from + len, 0);
    const char16_t u = c.unicode();
    if (from >= len) return -1;
    return findText(d, &u, 1, size_t(from), cs);
}
qsizetype QString::lastIndexOf(const QString &s, qsizetype from, Qt::CaseSensitivity cs) const {
    const qsizetype len = size(), n = s.size();
    if (from < 0) from += len;
    if (from < 0 || from > len) return -1;
    if (from > len - n) from = len - n;
    for (qsizetype i = from; i >= 0; --i)
        if (eqAt(d, size_t(i), s.d, cs)) return i;
    return -1;
}
qsizetype QString::lastIndexOf(QChar c, qsizetype from, Qt::CaseSensitivity cs) const {
    const qsizetype len = size();
    if (from < 0) from += len;
    if (from >= len) from = len - 1;
    for (qsizetype i = from; i >= 0; --i)
        if (eqChar(d[size_t(i)], c.unicode(), cs)) return i;
    return -1;
}
qsizetype QString::count(const QString &s) const {
    qsizetype n = 0, i = -1;
    while ((i = indexOf(s, i + 1)) != -1) ++n;
    return n;
}
qsizetype QString::count(QChar c) const { return qsizetype(std::count(d.begin(), d.end(), c.unicode())); }
int QString::compare(const QString &o, Qt::CaseSensitivity cs) const {
    if (cs == Qt::CaseSensitive) return d < o.d ? -1 : d > o.d ? 1 : 0;
    const size_t n = std::min(d.size(), o.d.size());
    for (size_t i = 0; i < n; ++i) {
        const char16_t a = lowerOf(d[i]), b = lowerOf(o.d[i]);
        if (a != b) return a < b ? -1 : 1;
    }
    return d.size() < o.d.size() ? -1 : d.size() > o.d.size() ? 1 : 0;
}
bool QString::isUpper() const { return *this == toUpper(); }
bool QString::isLower() const { return *this == toLower(); }

// ---------------------------------------------------------------------------
// QString: edits
QString &QString::insert(qsizetype i, const QString &s) {
    if (i < 0) i += size();
    if (i < 0) return *this;
    if (i > size()) d.resize(size_t(i), u' ');
    d.insert(size_t(i), s.d);
    return *this;
}
QString &QString::remove(qsizetype pos, qsizetype n) {
    if (pos < 0) pos += size();
    if (pos < 0 || pos >= size() || n <= 0) return *this;
    d.erase(size_t(pos), size_t(std::min(n, size() - pos)));
    return *this;
}
QString &QString::remove(const QString &s, Qt::CaseSensitivity cs) { return replace(s, QString(), cs); }
QString &QString::remove(QChar c, Qt::CaseSensitivity cs) {
    std::u16string r;
    for (char16_t x : d)
        if (!eqChar(x, c.unicode(), cs)) r += x;
    d.swap(r);
    return *this;
}
QString &QString::replace(qsizetype pos, qsizetype n, const QString &after) {
    if (pos < 0 || pos > size()) return *this;
    n = std::min(n, size() - pos);
    d.replace(size_t(pos), size_t(n), after.d);
    return *this;
}
QString &QString::replace(const QString &before, const QString &after, Qt::CaseSensitivity cs) {
    if (before.isEmpty()) {
        // Qt inserts `after` before every character and at the end.
        if (after.isEmpty()) return *this;
        std::u16string r;
        for (char16_t c : d) { r += after.d; r += c; }
        r += after.d;
        d.swap(r);
        return *this;
    }
    std::u16string r;
    size_t i = 0;
    while (i < d.size()) {
        if (eqAt(d, i, before.d, cs)) { r += after.d; i += before.d.size(); }
        else r += d[i++];
    }
    d.swap(r);
    return *this;
}
QString &QString::replace(QChar before, QChar after, Qt::CaseSensitivity cs) {
    for (auto &c : d)
        if (eqChar(c, before.unicode(), cs)) c = after.unicode();
    return *this;
}
QString &QString::replace(QChar before, const QString &after, Qt::CaseSensitivity cs) { return replace(QString(before), after, cs); }

QStringList QString::split(const QString &sep, Qt::SplitBehavior b, Qt::CaseSensitivity cs) const {
    QStringList list;
    qsizetype start = 0, end, extra = 0;
    while ((end = indexOf(sep, start + extra, cs)) != -1) {
        if (start != end || b == Qt::KeepEmptyParts) list.append(mid(start, end - start));
        start = end + sep.size();
        extra = sep.isEmpty() ? 1 : 0;
    }
    if (start != size() || b == Qt::KeepEmptyParts) list.append(mid(start));
    return list;
}
QStringList QString::split(QChar sep, Qt::SplitBehavior b, Qt::CaseSensitivity cs) const { return split(QString(sep), b, cs); }

// ---------------------------------------------------------------------------
// Numbers
namespace {
QString ascii(const std::string &s) { return QString::fromLatin1(s.data(), qsizetype(s.size())); }
std::string asciiOf(const QString &s, bool &ok) {
    std::string r;
    ok = true;
    for (char16_t c : s.u16()) {
        if (c >= 0x80) { ok = false; return {}; }
        r += char(c);
    }
    return r;
}
std::string intText(unsigned long long v, int base, bool negative) {
    static const char *digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    if (base < 2 || base > 36) base = 10;
    std::string s;
    do { s += digits[v % unsigned(base)]; v /= unsigned(base); } while (v);
    if (negative) s += '-';
    return std::string(s.rbegin(), s.rend());
}
std::string doubleText(double v, char format, int precision) {
    if (std::isnan(v)) return "nan";
    if (std::isinf(v)) return v < 0 ? "-inf" : "inf";
    if (precision < 0) precision = 6;
    if (precision > 99) precision = 99;
    char fmt[8] = {'%', '.', '*', 'g', 0};
    switch (format) {
    case 'f': case 'F': fmt[3] = 'f'; break;
    case 'e': fmt[3] = 'e'; break;
    case 'E': fmt[3] = 'E'; break;
    case 'G': fmt[3] = 'G'; break;
    default: fmt[3] = 'g'; break;
    }
    char buf[400];
    std::snprintf(buf, sizeof buf, fmt, precision, v);
    std::string s = buf;
    if (!s.empty() && s[0] == '-') {
        bool zero = true;
        for (char c : s.substr(1))
            if (c >= '1' && c <= '9') { zero = false; break; }
            else if (c == 'e' || c == 'E') break;
        if (zero) s.erase(0, 1);
    }
    return s;
}
bool parseInteger(const QString &text, int base, long long &out, bool unsignedOnly) {
    bool ok;
    std::string s = asciiOf(text.trimmed(), ok);
    if (!ok || s.empty()) return false;
    bool negative = false;
    size_t i = 0;
    if (s[0] == '+' || s[0] == '-') { negative = s[0] == '-'; i = 1; }
    if (base == 0) {
        base = 10;
        if (s.size() > i + 1 && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) { base = 16; i += 2; }
        else if (s.size() > i + 1 && s[i] == '0') { base = 8; i += 1; }
    } else if (base == 16 && s.size() > i + 1 && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        i += 2;
    }
    if (i >= s.size()) return false;
    unsigned long long v = 0;
    auto r = std::from_chars(s.data() + i, s.data() + s.size(), v, base);
    if (r.ec != std::errc() || r.ptr != s.data() + s.size()) return false;
    if (negative && unsignedOnly && v != 0) return false;
    if (negative) {
        if (v > 9223372036854775808ULL) return false;
        out = v == 9223372036854775808ULL ? std::numeric_limits<long long>::min() : -static_cast<long long>(v);
    } else {
        if (!unsignedOnly && v > 9223372036854775807ULL) return false;
        out = static_cast<long long>(v);
    }
    return true;
}
}  // namespace

QString QString::number(long long n, int base) { return ascii(intText(n < 0 ? 0ULL - static_cast<unsigned long long>(n) : static_cast<unsigned long long>(n), base, n < 0)); }
QString QString::number(unsigned long long n, int base) { return ascii(intText(n, base, false)); }
QString QString::number(double n, char format, int precision) { return ascii(doubleText(n, format, precision)); }

int QString::toInt(bool *ok, int base) const {
    long long v = 0;
    const bool good = parseInteger(*this, base, v, false) && v >= std::numeric_limits<int>::min() && v <= std::numeric_limits<int>::max();
    if (ok) *ok = good;
    return good ? int(v) : 0;
}
short QString::toShort(bool *ok, int base) const {
    long long v = 0;
    const bool good = parseInteger(*this, base, v, false) && v >= -32768 && v <= 32767;
    if (ok) *ok = good;
    return good ? short(v) : 0;
}
uint QString::toUInt(bool *ok, int base) const {
    long long v = 0;
    const bool good = parseInteger(*this, base, v, true) && v >= 0 && static_cast<unsigned long long>(v) <= 0xffffffffULL;
    if (ok) *ok = good;
    return good ? uint(v) : 0;
}
qint64 QString::toLongLong(bool *ok, int base) const {
    long long v = 0;
    const bool good = parseInteger(*this, base, v, false);
    if (ok) *ok = good;
    return good ? v : 0;
}
quint64 QString::toULongLong(bool *ok, int base) const {
    long long v = 0;
    const bool good = parseInteger(*this, base, v, true);
    if (ok) *ok = good;
    return good ? static_cast<quint64>(v) : 0;
}
double QString::toDouble(bool *ok) const {
    bool ascii;
    std::string s = asciiOf(trimmed(), ascii);
    if (!ascii || s.empty()) { if (ok) *ok = false; return 0; }
    size_t i = 0;
    bool negative = false;
    if (s[0] == '+' || s[0] == '-') { negative = s[0] == '-'; i = 1; }
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) { if (ok) *ok = false; return 0; }
    // No hexadecimal (from_chars general format does not take it either).
    double v = 0;
    auto r = std::from_chars(s.data() + i, s.data() + s.size(), v, std::chars_format::general);
    if (r.ec != std::errc() || r.ptr != s.data() + s.size()) {
        if (r.ec == std::errc::result_out_of_range && r.ptr == s.data() + s.size()) {
            if (ok) *ok = false;
            return 0;
        }
        if (ok) *ok = false;
        return 0;
    }
    if (ok) *ok = true;
    return negative ? -v : v;
}
float QString::toFloat(bool *ok) const { return float(toDouble(ok)); }

// ---------------------------------------------------------------------------
// arg()
namespace {
struct ArgEscape { size_t at; size_t len; int number; };
std::vector<ArgEscape> findEscapes(const std::u16string &d) {
    std::vector<ArgEscape> out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (d[i] != u'%') continue;
        size_t j = i + 1;
        if (j < d.size() && d[j] == u'L') ++j;
        if (j >= d.size() || d[j] < u'0' || d[j] > u'9') continue;
        int n = d[j] - u'0';
        size_t k = j + 1;
        if (k < d.size() && d[k] >= u'0' && d[k] <= u'9') { n = n * 10 + (d[k] - u'0'); ++k; }
        if (n == 0) continue;
        out.push_back({i, k - i, n});
    }
    return out;
}
std::u16string pad(const std::u16string &s, int fieldWidth, char16_t fill) {
    const size_t w = size_t(std::abs(fieldWidth));
    if (s.size() >= w) return s;
    std::u16string p(w - s.size(), fill);
    return fieldWidth > 0 ? p + s : s + p;
}
}  // namespace

QString QString::arg(const QString &a, int fieldWidth, QChar fill) const {
    const auto escapes = findEscapes(d);
    if (escapes.empty()) return *this;
    int lowest = 100;
    for (const auto &e : escapes) lowest = std::min(lowest, e.number);
    const std::u16string value = pad(a.d, fieldWidth, fill.unicode());
    std::u16string r;
    size_t pos = 0;
    for (const auto &e : escapes) {
        if (e.number != lowest) continue;
        r.append(d, pos, e.at - pos);
        r += value;
        pos = e.at + e.len;
    }
    r.append(d, pos, std::u16string::npos);
    return QString(r);
}
QString QString::arg(long long a, int fieldWidth, int base, QChar fill) const { return arg(number(a, base), fieldWidth, fill); }
QString QString::arg(unsigned long long a, int fieldWidth, int base, QChar fill) const { return arg(number(a, base), fieldWidth, fill); }
QString QString::arg(double a, int fieldWidth, char format, int precision, QChar fill) const {
    return arg(number(a, format, precision), fieldWidth, fill);
}
QString QString::argMulti(std::initializer_list<QString> args) const {
    const auto escapes = findEscapes(d);
    std::vector<int> numbers;
    for (const auto &e : escapes) numbers.push_back(e.number);
    std::sort(numbers.begin(), numbers.end());
    numbers.erase(std::unique(numbers.begin(), numbers.end()), numbers.end());
    const std::vector<QString> values(args);
    std::u16string r;
    size_t pos = 0;
    for (const auto &e : escapes) {
        const auto idx = size_t(std::lower_bound(numbers.begin(), numbers.end(), e.number) - numbers.begin());
        if (idx >= values.size()) continue;
        r.append(d, pos, e.at - pos);
        r += values[idx].d;
        pos = e.at + e.len;
    }
    r.append(d, pos, std::u16string::npos);
    return QString(r);
}

// ---------------------------------------------------------------------------
// QStringView
QStringView QStringView::mid(qsizetype pos, qsizetype len) const {
    QString tmp = toString().mid(pos, len);
    if (pos > n) return QStringView(p + n, 0);
    if (pos < 0) { if (len < 0 || len + pos >= n) return *this; if (len + pos <= 0) return QStringView(p, 0); return QStringView(p, len + pos); }
    if (size_t(len) > size_t(n - pos)) len = n - pos;
    (void)tmp;
    return QStringView(p + pos, len);
}
QStringView QStringView::trimmed() const {
    qsizetype b = 0, e = n;
    while (b < e && QChar(p[b]).isSpace()) ++b;
    while (e > b && QChar(p[e - 1]).isSpace()) --e;
    return QStringView(p + b, e - b);
}
qsizetype QStringView::indexOf(QChar c, qsizetype from) const {
    for (qsizetype i = std::max<qsizetype>(from, 0); i < n; ++i)
        if (p[i] == c.unicode()) return i;
    return -1;
}

// ---------------------------------------------------------------------------
// QStringList
QString QStringList::join(const QString &sep) const {
    QString r;
    for (qsizetype i = 0; i < size(); ++i) {
        if (i) r += sep;
        r += at(i);
    }
    return r;
}
bool QStringList::contains(const QString &s, Qt::CaseSensitivity cs) const {
    for (const auto &x : *this)
        if (cs == Qt::CaseSensitive ? x == s : x.compare(s, Qt::CaseInsensitive) == 0) return true;
    return false;
}
QStringList QStringList::filter(const QString &s, Qt::CaseSensitivity cs) const {
    QStringList r;
    for (const auto &x : *this)
        if (x.contains(s, cs)) r.append(x);
    return r;
}
QStringList QStringList::filter(const QRegularExpression &re) const {
    QStringList r;
    for (const auto &x : *this)
        if (x.contains(re)) r.append(x);
    return r;
}
qsizetype QStringList::removeDuplicates() {
    QSet<QString> seen;
    QStringList r;
    for (const auto &x : *this)
        if (!seen.contains(x)) { seen.insert(x); r.append(x); }
    const qsizetype removed = size() - r.size();
    *this = r;
    return removed;
}
QStringList &QStringList::replaceInStrings(const QString &before, const QString &after) {
    for (auto &x : *this) x.replace(before, after);
    return *this;
}
QStringList &QStringList::replaceInStrings(const QRegularExpression &re, const QString &after) {
    for (auto &x : *this) x.replace(re, after);
    return *this;
}
qsizetype QStringList::indexOf(const QRegularExpression &re, qsizetype from) const {
    for (qsizetype i = std::max<qsizetype>(from, 0); i < size(); ++i)
        if (re.match(at(i)).hasMatch()) return i;
    return -1;
}
void QStringList::sort(Qt::CaseSensitivity cs) {
    std::sort(begin(), end(), [cs](const QString &a, const QString &b) { return a.compare(b, cs) < 0; });
}

std::uint64_t qtliteWork = 0;
size_t qtliteHash(const QString &s) {
    qtliteWork += 3 + s.u16().size() / 5;
    std::uint64_t h = 1469598103934665603ULL;
    for (char16_t c : s.u16()) { h ^= c; h *= 1099511628211ULL; }
    return size_t(h ^ (h >> 32));
}
bool qFuzzyCompare(double a, double b) { return std::fabs(a - b) * 1000000000000. <= std::min(std::fabs(a), std::fabs(b)); }
QString qtliteEnv(const char *) { return {}; }

// ---------------------------------------------------------------------------
// QRegularExpression on PCRE2-16
struct QtliteRegexCode {
    pcre2_code_16 *code = nullptr;
    QString pattern;
    unsigned options = 0;
    // What a match must start with (PCRE2's own start data), to refuse anchored attempts cheaply.
    bool hasBitmap = false;
    uint8_t bitmap[32] = {};
    uint32_t firstType = 0, firstUnit = 0, minLength = 0;
    bool firstCaseless = false;
    bool selfAnchored = false;
    // "(?<![\w#])(?:lit|lit|...)(?![\w])" with plain ASCII literals (the grammar's word lists): matched
    // without PCRE2, alternative by alternative in pattern order, exactly as PCRE2 would; any case that
    // depends on Unicode classes is left to PCRE2.
    bool literalWords = false;
    std::vector<std::u16string> literals;
    std::vector<std::vector<uint32_t>> byFirst;  // 128 lists of literal indexes, pattern order
    std::vector<uint16_t> needed;  // the text every match contains (qtlite_needed.h)
    int errorCode = 0;
    PCRE2_SIZE errorOffset = 0;
    int captures = 0;
    std::vector<std::pair<QString, int>> names;
    ~QtliteRegexCode() {
        if (code) pcre2_code_free_16(code);
    }
};

#ifdef QTLITE_STATS
struct QtliteStats { long long compiles = 0, matches = 0, anchored = 0, rejectable = 0; std::unordered_map<std::u16string, long long> distinct, calls[2], nanos; ~QtliteStats() {
    { std::vector<std::pair<long long, std::u16string>> t; long long sum = 0; for (auto &[k, v] : nanos) { t.push_back({v, k}); sum += v; }
      std::sort(t.rbegin(), t.rend()); std::fprintf(stderr, "pcre2 time total %.1f ms\n", sum / 1e6);
      for (size_t i = 0; i < t.size() && i < 25; ++i) std::fprintf(stderr, "  %6.1f ms %6lld calls  %s\n", t[i].first / 1e6, calls[0][t[i].second] + calls[1][t[i].second], QString(t[i].second).left(120).toStdString().c_str()); }
    for (int a = 0; a < 2; ++a) { std::vector<std::pair<long long, std::u16string>> t; long long sum = 0; for (auto &[k, v] : calls[a]) { t.push_back({v, k}); sum += v; }
      std::sort(t.rbegin(), t.rend()); std::fprintf(stderr, "pcre2 calls %s: %lld over %zu patterns\n", a ? "anchored" : "unanchored", sum, t.size());
      for (size_t i = 0; i < t.size() && i < 12; ++i) std::fprintf(stderr, "  %lld x %s\n", t[i].first, QString(t[i].second).left(100).toStdString().c_str()); }
    std::fprintf(stderr, "qtlite: compiles %lld (distinct %zu) matches %lld anchored %lld rejectable-by-first-char %lld\n", compiles, distinct.size(), matches, anchored, rejectable);
    std::vector<std::pair<long long, std::u16string>> top; for (auto &[k, v] : distinct) top.push_back({v, k});
    std::sort(top.rbegin(), top.rend());
    for (size_t i = 0; i < top.size() && i < 8; ++i) std::fprintf(stderr, "  %lld x %s\n", top[i].first, QString(top[i].second).left(110).toStdString().c_str()); } };
static QtliteStats gStats;
#endif
namespace {
std::shared_ptr<QtliteRegexCode> compile(const QString &pattern, unsigned opts) {
#ifdef QTLITE_STATS
    ++gStats.compiles; ++gStats.distinct[pattern.u16()];
#endif
    auto c = std::make_shared<QtliteRegexCode>();
    c->pattern = pattern;
    c->options = opts;
    uint32_t o = PCRE2_UTF;
    if (opts & QRegularExpression::CaseInsensitiveOption) o |= PCRE2_CASELESS;
    if (opts & QRegularExpression::DotMatchesEverythingOption) o |= PCRE2_DOTALL;
    if (opts & QRegularExpression::MultilineOption) o |= PCRE2_MULTILINE;
    if (opts & QRegularExpression::ExtendedPatternSyntaxOption) o |= PCRE2_EXTENDED;
    if (opts & QRegularExpression::InvertedGreedinessOption) o |= PCRE2_UNGREEDY;
    if (opts & QRegularExpression::DontCaptureOption) o |= PCRE2_NO_AUTO_CAPTURE;
    if (opts & QRegularExpression::UseUnicodePropertiesOption) o |= PCRE2_UCP;
    c->code = pcre2_compile_16(reinterpret_cast<PCRE2_SPTR16>(pattern.utf16()), PCRE2_SIZE(pattern.size()), o,
                               &c->errorCode, &c->errorOffset, nullptr);
    if (!c->code) return c;
    const uint8_t *bits = nullptr;
    pcre2_pattern_info_16(c->code, PCRE2_INFO_FIRSTBITMAP, &bits);
    if (bits) { c->hasBitmap = true; std::memcpy(c->bitmap, bits, 32); }
    pcre2_pattern_info_16(c->code, PCRE2_INFO_FIRSTCODETYPE, &c->firstType);
    pcre2_pattern_info_16(c->code, PCRE2_INFO_FIRSTCODEUNIT, &c->firstUnit);
    pcre2_pattern_info_16(c->code, PCRE2_INFO_MINLENGTH, &c->minLength);
    uint32_t flags = 0;
    pcre2_pattern_info_16(c->code, PCRE2_INFO_ALLOPTIONS, &flags);
    c->firstCaseless = (flags & PCRE2_CASELESS) != 0;
    c->selfAnchored = (flags & PCRE2_ANCHORED) != 0;  // "^..." (not multiline): can only match at the offset
    {
        const std::u16string &pt = pattern.u16();
        const std::u16string head = u"(?<![\\w#])(?:", tail = u")(?![\\w])";
        const unsigned allowedOptions = QRegularExpression::UseUnicodePropertiesOption | QRegularExpression::DontCaptureOption;
        if ((opts & ~allowedOptions) == 0 && pt.size() > head.size() + tail.size() && pt.compare(0, head.size(), head) == 0 &&
            pt.compare(pt.size() - tail.size(), tail.size(), tail) == 0) {
            const std::u16string body = pt.substr(head.size(), pt.size() - head.size() - tail.size());
            bool ok = true;
            std::u16string cur;
            std::vector<std::u16string> lits;
            for (char16_t ch : body) {
                if (ch == u'|') { if (cur.empty()) ok = false; lits.push_back(cur); cur.clear(); continue; }
                const bool plain = (ch >= u'a' && ch <= u'z') || (ch >= u'0' && ch <= u'9') || ch == u' ' || ch == u'\'';
                if (!plain) { ok = false; break; }
                cur += ch;
            }
            if (cur.empty()) ok = false;
            lits.push_back(cur);
            if (ok) {
                c->literalWords = true;
                c->literals = std::move(lits);
                c->byFirst.assign(128, {});
                for (uint32_t i = 0; i < c->literals.size(); ++i) c->byFirst[c->literals[i][0]].push_back(i);
            }
        }
    }
    if (!c->literalWords && !(opts & QRegularExpression::ExtendedPatternSyntaxOption)) c->needed = qtlite::NeededText::Of(pattern.u16());
    uint32_t n = 0;
    pcre2_pattern_info_16(c->code, PCRE2_INFO_CAPTURECOUNT, &n);
    c->captures = int(n);
    uint32_t count = 0, entry = 0;
    PCRE2_SPTR16 table = nullptr;
    pcre2_pattern_info_16(c->code, PCRE2_INFO_NAMECOUNT, &count);
    pcre2_pattern_info_16(c->code, PCRE2_INFO_NAMEENTRYSIZE, &entry);
    pcre2_pattern_info_16(c->code, PCRE2_INFO_NAMETABLE, &table);
    for (uint32_t i = 0; i < count; ++i) {
        const PCRE2_SPTR16 e = table + i * entry;
        const int number = int(e[0]);
        const char16_t *name = reinterpret_cast<const char16_t *>(e + 1);
        c->names.emplace_back(QString(name), number);
    }
    return c;
}

struct RegexCacheEntry {
    std::shared_ptr<QtliteRegexCode> value;
    std::list<std::u16string>::iterator age;
    std::size_t footprint;
};

// Account for compiled code and separately allocated strings/tables, as well
// as both key copies. The count bound also limits container overhead. QtLite
// objects hold their own references, so eviction never invalidates a match or
// a static grammar pattern that is still in use.
std::size_t RegexFootprint(const QtliteRegexCode &value, const std::u16string &key) {
    PCRE2_SIZE compiledBytes = 0;
    if (value.code) pcre2_pattern_info_16(value.code, PCRE2_INFO_SIZE, &compiledBytes);
    std::size_t n = compiledBytes + sizeof(value) + sizeof(RegexCacheEntry) + sizeof(std::u16string)*2 +
                    128 + (value.pattern.u16().capacity() + key.capacity()*2)*sizeof(char16_t);
    n += value.names.capacity()*sizeof(decltype(value.names)::value_type);
    for (const auto &name : value.names) n += name.first.u16().capacity()*sizeof(char16_t);
    n += value.literals.capacity()*sizeof(decltype(value.literals)::value_type);
    for (const auto &literal : value.literals) n += literal.capacity()*sizeof(char16_t);
    n += value.needed.capacity()*sizeof(uint16_t);
    n += value.byFirst.capacity()*sizeof(decltype(value.byFirst)::value_type);
    for (const auto &indexes : value.byFirst) n += indexes.capacity()*sizeof(uint32_t);
    return n;
}

struct RegexCache {
    static constexpr std::size_t kMaxEntries = 768;
    static constexpr std::size_t kMaxBytes = 4*1024*1024;
    std::list<std::u16string> newest;
    std::unordered_map<std::u16string, RegexCacheEntry> compiled;
    std::size_t bytes = 0;

    std::shared_ptr<QtliteRegexCode> get(const QString &pattern, unsigned options) {
        auto key = pattern.u16();
        key += char16_t(0xffff);
        key += char16_t(options);
        if (const auto hit = compiled.find(key); hit != compiled.end()) {
            newest.splice(newest.begin(), newest, hit->second.age);
            return hit->second.value;
        }
        auto value = compile(pattern, options);
        const auto size = RegexFootprint(*value, key);
        if (size > kMaxBytes) return value;
        while (compiled.size() >= kMaxEntries || bytes > kMaxBytes - size) {
            const auto prior = compiled.find(newest.back());
            bytes -= prior->second.footprint;
            compiled.erase(prior);
            newest.pop_back();
        }
        newest.push_front(key);
        compiled.emplace(std::move(key), RegexCacheEntry{value, newest.begin(), size});
        bytes += size;
        return value;
    }
};

// PCRE2 preserves its backtracking heap inside match-data. Retaining one
// match-data per regex retained a large heap even for patterns not used again.
// Match calls here are synchronous and copy their offsets before returning.
// Share a single workspace and release an unusually large high-water buffer.
struct RegexScratch {
    pcre2_match_data_16 *data = nullptr;
    uint32_t capacity = 0;
    ~RegexScratch() { reset(); }
    void reset() {
        if (data) pcre2_match_data_free_16(data);
        data = nullptr;
        capacity = 0;
    }
    pcre2_match_data_16 *get(uint32_t needed) {
        if (capacity >= needed && data) return data;
        reset();
        const auto k = std::max<uint32_t>(needed, 32);
        data = pcre2_match_data_create_16(k, nullptr);
        if (data) capacity = k;
        return data;
    }
    void trim() {
        if (data && pcre2_get_match_data_heapframes_size_16(data) > 512*1024) reset();
    }
};
}  // namespace

QRegularExpression::QRegularExpression() = default;
QRegularExpression::QRegularExpression(const QString &pattern, PatternOptions options) : pat(pattern), opts(options) {}
const std::shared_ptr<QtliteRegexCode> &QRegularExpression::compiled() const {
    if (code) return code;
    static RegexCache cache;
    return code = cache.get(pat, opts);
}
QRegularExpression::~QRegularExpression() = default;
void QRegularExpression::setPattern(const QString &p) { pat = p; code.reset(); }
void QRegularExpression::setPatternOptions(PatternOptions o) { opts = o; code.reset(); }
bool QRegularExpression::isValid() const { return compiled() && compiled()->code; }
QString QRegularExpression::errorString() const {
    if (isValid()) return QStringLiteral("no error");
    PCRE2_UCHAR16 buf[256];
    pcre2_get_error_message_16(compiled()->errorCode, buf, 256);
    return QString(reinterpret_cast<const char16_t *>(buf));
}
qsizetype QRegularExpression::patternErrorOffset() const { return isValid() ? -1 : qsizetype(compiled()->errorOffset); }
int QRegularExpression::captureCount() const { return isValid() ? compiled()->captures : -1; }
QStringList QRegularExpression::namedCaptureGroups() const {
    QStringList r;
    if (!isValid()) return r;
    for (int i = 0; i <= compiled()->captures; ++i) r.append(QString());
    for (const auto &[name, n] : compiled()->names) r[n] = name;
    return r;
}
QString QRegularExpression::escape(const QString &s) {
    QString r;
    for (char16_t c : s.u16()) {
        if (c == 0) { r += QStringLiteral("\\0"); continue; }
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c >= 0x80;
        if (!plain) r += QChar(u'\\');
        r += QChar(c);
    }
    return r;
}

namespace {
// An anchored match must start at `offset`: PCRE2's start data says when the first character cannot start it.
bool CannotStart(const QtliteRegexCode &code, const std::u16string &subject, qsizetype offset) {
    const size_t at = size_t(offset);
    if (code.minLength > 0 && subject.size() - at < code.minLength) return true;
    if (at < subject.size()) {
        const char16_t c = subject[at];
        if (code.firstType == 1 && !code.firstCaseless && c != code.firstUnit) return true;
        if (code.hasBitmap && c < 255 && !(code.bitmap[c / 8] & (1u << (c % 8)))) return true;
    }
    return false;
}
bool AsciiWord(char16_t c) { return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || (c >= u'0' && c <= u'9') || c == u'_'; }
// Literal word list at exactly `at`: 1 = match (end in *end), 0 = no match, -1 = undecided (Unicode neighbour).
int LiteralAt(const QtliteRegexCode &code, const std::u16string &s, size_t at, size_t *end) {
    if (at > 0) {
        const char16_t prev = s[at - 1];
        if (prev >= 0x80) return -1;
        if (AsciiWord(prev) || prev == u'#') return 0;
    }
    if (at >= s.size() || s[at] >= 128) return 0;
    for (uint32_t i : code.byFirst[s[at]]) {
        const std::u16string &lit = code.literals[i];
        if (s.compare(at, lit.size(), lit) != 0) continue;
        const size_t next = at + lit.size();
        if (next < s.size()) {
            const char16_t c = s[next];
            if (c >= 0x80) return -1;
            if (AsciiWord(c)) continue;
        }
        *end = next;
        return 1;
    }
    return 0;
}
// Literal word list from `offset` on: 1 = match, 0 = no match, -1 = undecided.
int LiteralMatch(const QtliteRegexCode &code, const std::u16string &s, qsizetype offset, bool anchored,
                 std::vector<qsizetype> &offsets, int &last) {
    for (size_t at = size_t(offset); at <= s.size(); ++at) {
        size_t end = 0;
        const int r = LiteralAt(code, s, at, &end);
        if (r < 0) return -1;
        if (r == 1) {
            offsets.assign(size_t(code.captures + 1) * 2, -1);
            offsets[0] = qsizetype(at);
            offsets[1] = qsizetype(end);
            last = 0;
            return 1;
        }
        if (anchored) break;
    }
    return 0;
}
// One match attempt; fills m (subject shared).
void doMatch(const QRegularExpression &re, const std::shared_ptr<QtliteRegexCode> &code,
             const std::shared_ptr<const std::u16string> &subject, qsizetype offset, uint32_t pcreOptions,
             QRegularExpressionMatch &m, std::vector<qsizetype> &offsets, int &last, bool &matched) {
    matched = false;
    last = -1;
    offsets.clear();
    if (!code || !code->code || offset < 0 || offset > qsizetype(subject->size())) return;
#ifdef QTLITE_STATS
    ++gStats.matches;
    if (pcreOptions & PCRE2_ANCHORED) {
        ++gStats.anchored;
        uint8_t *bits = nullptr; uint32_t first = 0, firstType = 0;
        pcre2_pattern_info_16(code->code, PCRE2_INFO_FIRSTBITMAP, &bits);
        pcre2_pattern_info_16(code->code, PCRE2_INFO_FIRSTCODETYPE, &firstType);
        pcre2_pattern_info_16(code->code, PCRE2_INFO_FIRSTCODEUNIT, &first);
        if (size_t(offset) < subject->size()) {
            const char16_t c = (*subject)[size_t(offset)];
            if ((firstType == 1 && c != first) || (bits && c < 255 && !(bits[c / 8] & (1u << (c % 8))))) ++gStats.rejectable;
        }
    }
#endif
    if (((pcreOptions & PCRE2_ANCHORED) || code->selfAnchored) && CannotStart(*code, *subject, offset)) return;
    if (code->literalWords && (pcreOptions & ~uint32_t(PCRE2_ANCHORED | PCRE2_NO_UTF_CHECK)) == 0) {
        const int r = LiteralMatch(*code, *subject, offset, (pcreOptions & PCRE2_ANCHORED) != 0, offsets, last);
        matched = r == 1;
        if (r >= 0) return;
    }
    if (!code->needed.empty()) {
        static std::shared_ptr<const std::u16string> marked;
        static qtlite::Pairs marks;
        if (marked != subject) {
            qtliteWork += 1 + subject->size() / 8;
            marked = subject;
            marks = qtlite::PairsOf(*subject);
        }
        qtliteWork += 1;
        if (!qtlite::NeededText::MayMatch(code->needed, marks)) {
#ifdef QTLITE_CHECK_NEEDED
            pcre2_match_data_16 *all = pcre2_match_data_create_from_pattern_16(code->code, nullptr);
            if (pcre2_match_16(code->code, reinterpret_cast<PCRE2_SPTR16>(subject->data()), subject->size(), PCRE2_SIZE(offset),
                               pcreOptions, all, nullptr) >= 0) {
                std::fprintf(stderr, "NEEDED TEXT WRONG: %s\n", code->pattern.toStdString().c_str());
                std::abort();
            }
            pcre2_match_data_free_16(all);
#endif
            return;
        }
    }
#ifdef QTLITE_STATS
    ++gStats.calls[(pcreOptions & PCRE2_ANCHORED) ? 1 : 0][code->pattern.u16()];
#endif
    qtliteWork += 2 + (subject->size() - size_t(offset)) / 8;
    static RegexScratch scratch;
    pcre2_match_data_16 *md = scratch.get(static_cast<uint32_t>(code->captures) + 1);
    if (!md) return;
#ifdef QTLITE_STATS
    const auto t0 = std::chrono::steady_clock::now();
#endif
    const int rc = pcre2_match_16(code->code, reinterpret_cast<PCRE2_SPTR16>(subject->data()), subject->size(),
                                  PCRE2_SIZE(offset), pcreOptions, md, nullptr);
#ifdef QTLITE_STATS
    gStats.nanos[code->pattern.u16()] += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
#endif
    if (rc >= 0) {
        matched = true;
        const PCRE2_SIZE *ov = pcre2_get_ovector_pointer_16(md);
        const int pairs = code->captures + 1;
        offsets.assign(size_t(pairs) * 2, -1);
        const int set = rc == 0 ? pairs : rc;
        for (int i = 0; i < set && i < pairs; ++i) {
            if (ov[2 * i] == PCRE2_UNSET) continue;
            offsets[size_t(2 * i)] = qsizetype(ov[2 * i]);
            offsets[size_t(2 * i + 1)] = qsizetype(ov[2 * i + 1]);
        }
        last = set - 1;
        while (last > 0 && offsets[size_t(2 * last)] < 0) --last;
    }
    scratch.trim();
    (void)re;
    (void)m;
}
}  // namespace

namespace {
bool ValidUtf16(const std::u16string &s) {
    size_t ascii = 0;  // four units at a time while the text is ASCII
    for (uint64_t x; ascii + 4 <= s.size(); ascii += 4) {
        std::memcpy(&x, s.data() + ascii, sizeof x);
        if (x & 0xff80ff80ff80ff80ull) break;
    }
    for (size_t i = ascii; i < s.size(); ++i) {
        if (QChar::isHighSurrogate(s[i])) {
            if (i + 1 >= s.size() || !QChar::isLowSurrogate(s[i + 1])) return false;
            ++i;
        } else if (QChar::isLowSurrogate(s[i])) {
            return false;
        }
    }
    return true;
}
// The same text is matched thousands of times per request: share one copy, checked once for valid UTF-16
// (then PCRE2 need not check it again on every call; invalid text keeps PCRE2's own check and error).
std::shared_ptr<const std::u16string> SharedSubject(const QString &subject, bool *valid) {
    static std::shared_ptr<const std::u16string> last;
    static bool lastValid = true;
    if (!last || !QtliteSameText(*last, subject.u16())) {
        qtliteWork += subject.size();
        last = std::make_shared<const std::u16string>(subject.u16());
        lastValid = ValidUtf16(*last);
    }
    *valid = lastValid;
    return last;
}
}  // namespace

QRegularExpressionMatch QRegularExpression::match(const QString &subject, qsizetype offset, MatchType type, MatchOptions options) const {
    QRegularExpressionMatch m;
    const auto &c = compiled();
    m.code = c;
    m.valid = c && c->code;
    if (type == NoMatch || !m.valid) return m;
    qtliteWork += 6;
    uint32_t o = 0;
    if (options & AnchorAtOffsetMatchOption) o |= PCRE2_ANCHORED;
    if (options & DontCheckSubjectStringMatchOption) o |= PCRE2_NO_UTF_CHECK;
    if (((o & PCRE2_ANCHORED) || c->selfAnchored) && offset >= 0 && offset <= subject.size() && CannotStart(*c, subject.u16(), offset)) return m;
    bool validText = false;
    if (c->literalWords && !(o & ~uint32_t(PCRE2_ANCHORED | PCRE2_NO_UTF_CHECK)) && offset >= 0 && offset <= subject.size()) {
        // The word lists are tried at every word of the text: sharing (and comparing) the text waits for a match.
        const int r = LiteralMatch(*c, subject.u16(), offset, (o & PCRE2_ANCHORED) != 0, m.offsets, m.last);
        if (r >= 0) {
            m.matched = r == 1;
            if (m.matched) m.subject = SharedSubject(subject, &validText);
            return m;
        }
    }
    m.subject = SharedSubject(subject, &validText);
    if (validText) o |= PCRE2_NO_UTF_CHECK;
    doMatch(*this, compiled(), m.subject, offset, o, m, m.offsets, m.last, m.matched);
    return m;
}
QRegularExpressionMatch QRegularExpression::match(QStringView subject, qsizetype offset, MatchType type, MatchOptions options) const {
    return match(subject.toString(), offset, type, options);
}

QRegularExpressionMatchIterator QRegularExpression::globalMatch(const QString &subject, qsizetype offset, MatchType type, MatchOptions options) const {
    QRegularExpressionMatchIterator it;
    it.re = *this;
    it.options = options;
    it.valid = isValid();
    it.nextMatch = match(subject, offset, type, options);
    return it;
}

QRegularExpressionMatch QRegularExpressionMatchIterator::findNext(const QRegularExpressionMatch &after) const {
    QRegularExpressionMatch m;
    m.code = re.compiled();
    m.subject = after.subject;
    m.valid = after.valid;
    if (!after.matched) return m;
    const qsizetype end = after.offsets[1];
    const qsizetype len = qsizetype(after.subject->size());
    uint32_t base = PCRE2_NO_UTF_CHECK;  // a previous match succeeded, so the text is valid UTF-16
    if (options & QRegularExpression::DontCheckSubjectStringMatchOption) base |= PCRE2_NO_UTF_CHECK;
    if (after.offsets[0] == end) {
        // After an empty match: try a non-empty match at the same place, else move one character on.
        if (end >= len) return m;
        doMatch(re, re.compiled(), m.subject, end, base | PCRE2_NOTEMPTY_ATSTART | PCRE2_ANCHORED, m, m.offsets, m.last, m.matched);
        if (m.matched) return m;
        qsizetype next = end + 1;
        if (next < len && QChar::isHighSurrogate((*m.subject)[size_t(end)]) && QChar::isLowSurrogate((*m.subject)[size_t(next)])) ++next;
        doMatch(re, re.compiled(), m.subject, next, base, m, m.offsets, m.last, m.matched);
        return m;
    }
    doMatch(re, re.compiled(), m.subject, end, base, m, m.offsets, m.last, m.matched);
    return m;
}
QRegularExpressionMatch QRegularExpressionMatchIterator::next() {
    QRegularExpressionMatch current = nextMatch;
    nextMatch = findNext(current);
    return current;
}

int QRegularExpressionMatch::indexOfName(const QString &name) const {
    if (!code) return -1;
    for (const auto &[n, i] : code->names)
        if (n == name) return i;
    return -1;
}
QRegularExpression QRegularExpressionMatch::regularExpression() const {
    return code ? QRegularExpression(code->pattern, code->options) : QRegularExpression();
}
QString QRegularExpressionMatch::captured(int n) const {
    const qsizetype s = capturedStart(n);
    if (s < 0) return {};
    return QString(subject->substr(size_t(s), size_t(capturedEnd(n) - s)));
}
QString QRegularExpressionMatch::captured(const QString &name) const { return captured(indexOfName(name)); }
QStringView QRegularExpressionMatch::capturedView(int n) const {
    const qsizetype s = capturedStart(n);
    if (s < 0) return {};
    return QStringView(subject->data() + s, capturedEnd(n) - s);
}
QStringList QRegularExpressionMatch::capturedTexts() const {
    QStringList r;
    for (int i = 0; i <= last; ++i) r.append(captured(i));
    return r;
}
qsizetype QRegularExpressionMatch::capturedStart(int n) const {
    if (!matched || n < 0 || n > last || size_t(2 * n + 1) >= offsets.size()) return -1;
    return offsets[size_t(2 * n)];
}
qsizetype QRegularExpressionMatch::capturedEnd(int n) const {
    if (!matched || n < 0 || n > last || size_t(2 * n + 1) >= offsets.size()) return -1;
    return offsets[size_t(2 * n + 1)];
}
qsizetype QRegularExpressionMatch::capturedLength(int n) const {
    const qsizetype s = capturedStart(n);
    return s < 0 ? 0 : capturedEnd(n) - s;
}
qsizetype QRegularExpressionMatch::capturedStart(const QString &name) const { return capturedStart(indexOfName(name)); }
qsizetype QRegularExpressionMatch::capturedEnd(const QString &name) const { return capturedEnd(indexOfName(name)); }
qsizetype QRegularExpressionMatch::capturedLength(const QString &name) const { return capturedLength(indexOfName(name)); }
bool QRegularExpressionMatch::hasCaptured(const QString &name) const { return hasCaptured(indexOfName(name)); }

// QString regex members
bool QString::contains(const QRegularExpression &re, QRegularExpressionMatch *m) const {
    const auto r = re.match(*this);
    if (m && r.hasMatch()) *m = r;
    return r.hasMatch();
}
qsizetype QString::indexOf(const QRegularExpression &re, qsizetype from, QRegularExpressionMatch *m) const {
    if (from < 0) from = std::max<qsizetype>(from + size(), 0);
    const auto r = re.match(*this, from);
    if (r.hasMatch()) {
        if (m) *m = r;
        return r.capturedStart();
    }
    return -1;
}
qsizetype QString::count(const QRegularExpression &re) const {
    qsizetype n = 0, index = -1;
    const qsizetype len = size();
    while (index <= len - 1) {
        const auto m = re.match(*this, index + 1);
        if (!m.hasMatch()) break;
        index = m.capturedStart();
        ++n;
    }
    return n;
}
QString &QString::replace(const QRegularExpression &re, const QString &after) {
    if (!re.isValid()) return *this;
    const int captures = re.captureCount();
    // Back-references \1..\99 in `after` (only numbers of groups that exist).
    struct Ref { size_t at; size_t len; int n; };
    std::vector<Ref> refs;
    const auto &a = after.d;
    for (size_t i = 0; i + 1 < a.size(); ++i) {
        if (a[i] != u'\\') continue;
        const char16_t c = a[i + 1];
        if (c == u'\\') { ++i; continue; }
        if (c < u'0' || c > u'9') continue;
        int n = c - u'0';
        size_t len = 2;
        if (i + 2 < a.size() && a[i + 2] >= u'0' && a[i + 2] <= u'9') {
            const int two = n * 10 + (a[i + 2] - u'0');
            if (two <= captures) { n = two; len = 3; }
        }
        if (n >= 1 && n <= captures) { refs.push_back({i, len, n}); i += len - 1; }
    }
    std::u16string out;
    qsizetype last = 0;
    bool any = false;
    for (auto it = re.globalMatch(*this); it.hasNext();) {
        const auto m = it.next();
        any = true;
        out.append(d, size_t(last), size_t(m.capturedStart() - last));
        size_t pos = 0;
        for (const auto &r : refs) {
            out.append(a, pos, r.at - pos);
            out += m.captured(r.n).d;
            pos = r.at + r.len;
        }
        out.append(a, pos, std::u16string::npos);
        last = m.capturedEnd();
    }
    if (!any) return *this;
    out.append(d, size_t(last), std::u16string::npos);
    d.swap(out);
    return *this;
}
QString &QString::remove(const QRegularExpression &re) { return replace(re, QString()); }
QStringList QString::split(const QRegularExpression &re, Qt::SplitBehavior b) const {
    QStringList list;
    if (!re.isValid()) return list;
    qsizetype start = 0;
    for (auto it = re.globalMatch(*this); it.hasNext();) {
        const auto m = it.next();
        const qsizetype end = m.capturedStart();
        if (start != end || b == Qt::KeepEmptyParts) list.append(mid(start, end - start));
        start = m.capturedEnd();
    }
    if (start != size() || b == Qt::KeepEmptyParts) list.append(mid(start));
    return list;
}

// ---------------------------------------------------------------------------
// JSON
QJsonValue::QJsonValue(const QJsonArray &a) : t(Array), arr(std::make_shared<QJsonArray>(a)) {}
QJsonValue::QJsonValue(const QJsonObject &o) : t(Object), obj(std::make_shared<QJsonObject>(o)) {}
int QJsonValue::toInt(int def) const {
    if (t != Double) return def;
    if (isInt) return i64 >= std::numeric_limits<int>::min() && i64 <= std::numeric_limits<int>::max() ? int(i64) : def;
    const double v = num;
    if (std::isfinite(v) && v == std::floor(v) && v >= std::numeric_limits<int>::min() && v <= std::numeric_limits<int>::max()) return int(v);
    return def;
}
qint64 QJsonValue::toInteger(qint64 def) const {
    if (t != Double) return def;
    if (isInt) return i64;
    const double v = num;
    if (std::isfinite(v) && v == std::floor(v) && std::fabs(v) < 9.2e18) return qint64(v);
    return def;
}
QJsonArray QJsonValue::toArray() const { return t == Array ? *arr : QJsonArray(); }
QJsonObject QJsonValue::toObject() const { return t == Object ? *obj : QJsonObject(); }
QJsonValue QJsonValue::operator[](const QString &key) const { return toObject().value(key); }
QJsonValue QJsonValue::operator[](qsizetype i) const { return toArray().at(i); }
bool operator==(const QJsonValue &a, const QJsonValue &b) {
    if (a.t != b.t) return false;
    switch (a.t) {
    case QJsonValue::Bool: return a.b == b.b;
    case QJsonValue::Double:
        if (a.isInt && b.isInt) return a.i64 == b.i64;
        return (a.isInt ? double(a.i64) : a.num) == (b.isInt ? double(b.i64) : b.num);
    case QJsonValue::String: return *a.str == *b.str;
    case QJsonValue::Array: return *a.arr == *b.arr;
    case QJsonValue::Object: return *a.obj == *b.obj;
    default: return true;
    }
}
QStringList QJsonArray::toStringList() const {
    QStringList r;
    for (const auto &v : *this) r.append(v.toString());
    return r;
}

struct QtliteJson {
    static void number(std::string &out, const QJsonValue &v) {
        if (v.isInt) { out += std::to_string(v.i64); return; }
        const double d = v.num;
        if (!std::isfinite(d)) { out += "null"; return; }
        if (d == std::floor(d) && std::fabs(d) < 9007199254740992.0) {
            out += std::to_string(static_cast<long long>(d));
            return;
        }
        char buf[64];
        auto r = std::to_chars(buf, buf + sizeof buf, d);
        out.append(buf, r.ptr);
    }
    static void string(std::string &out, const QString &s) {
        out += '"';
        const std::string u = s.toUtf8().toStdString();
        for (unsigned char c : u) {
            switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += char(c);
                }
            }
        }
        out += '"';
    }
    static void value(std::string &out, const QJsonValue &v, bool indented, int depth) {
        switch (v.t) {
        case QJsonValue::Null: case QJsonValue::Undefined: out += "null"; break;
        case QJsonValue::Bool: out += v.b ? "true" : "false"; break;
        case QJsonValue::Double: number(out, v); break;
        case QJsonValue::String: string(out, *v.str); break;
        case QJsonValue::Array: array(out, *v.arr, indented, depth); break;
        case QJsonValue::Object: object(out, *v.obj, indented, depth); break;
        }
    }
    static void array(std::string &out, const QJsonArray &a, bool indented, int depth) {
        if (a.isEmpty()) { out += "[]"; return; }
        out += '[';
        if (indented) out += '\n';
        bool first = true;
        for (const auto &v : a) {
            if (!first) { out += ','; if (indented) out += '\n'; }
            first = false;
            if (indented) out.append(size_t(4 * (depth + 1)), ' ');
            value(out, v, indented, depth + 1);
        }
        if (indented) { out += '\n'; out.append(size_t(4 * depth), ' '); }
        out += ']';
    }
    static void object(std::string &out, const QJsonObject &o, bool indented, int depth) {
        if (o.isEmpty()) { out += "{}"; return; }
        out += '{';
        if (indented) out += '\n';
        bool first = true;
        for (const auto &[k, v] : o) {
            if (v.t == QJsonValue::Undefined) continue;
            if (!first) { out += ','; if (indented) out += '\n'; }
            first = false;
            if (indented) out.append(size_t(4 * (depth + 1)), ' ');
            string(out, k);
            out += indented ? ": " : ":";
            value(out, v, indented, depth + 1);
        }
        if (indented) { out += '\n'; out.append(size_t(4 * depth), ' '); }
        out += '}';
    }

    // Parser (RFC 8259)
    const std::string &s;
    size_t i = 0;
    bool ok = true;
    explicit QtliteJson(const std::string &text) : s(text) {}
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i; }
    bool lit(const char *w) {
        const size_t n = std::strlen(w);
        if (s.compare(i, n, w) != 0) return false;
        i += n;
        return true;
    }
    QJsonValue parseValue(int depth) {
        if (depth > 1024) { ok = false; return {}; }
        ws();
        if (i >= s.size()) { ok = false; return {}; }
        const char c = s[i];
        if (c == '{') return QJsonValue(parseObject(depth));
        if (c == '[') return QJsonValue(parseArray(depth));
        if (c == '"') return QJsonValue(parseString());
        if (lit("true")) return QJsonValue(true);
        if (lit("false")) return QJsonValue(false);
        if (lit("null")) return QJsonValue();
        if (c == '-' || (c >= '0' && c <= '9')) {
            const size_t start = i;
            if (s[i] == '-') ++i;
            while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) ++i;
            double v = 0;
            auto r = std::from_chars(s.data() + start + (s[start] == '-' ? 1 : 0), s.data() + i, v);
            if (r.ec != std::errc() || r.ptr != s.data() + i) { ok = false; return {}; }
            return QJsonValue(s[start] == '-' ? -v : v);
        }
        ok = false;
        return {};
    }
    QString parseString() {
        ++i;  // "
        std::string bytes;
        std::u16string extra;
        QString out;
        auto flush = [&] { out += QString::fromUtf8(bytes.data(), qsizetype(bytes.size())); bytes.clear(); };
        while (i < s.size() && s[i] != '"') {
            if (s[i] == '\\') {
                ++i;
                if (i >= s.size()) { ok = false; return out; }
                const char e = s[i++];
                switch (e) {
                case '"': bytes += '"'; break;
                case '\\': bytes += '\\'; break;
                case '/': bytes += '/'; break;
                case 'b': bytes += '\b'; break;
                case 'f': bytes += '\f'; break;
                case 'n': bytes += '\n'; break;
                case 'r': bytes += '\r'; break;
                case 't': bytes += '\t'; break;
                case 'u': {
                    if (i + 4 > s.size()) { ok = false; return out; }
                    unsigned v = 0;
                    auto r = std::from_chars(s.data() + i, s.data() + i + 4, v, 16);
                    if (r.ptr != s.data() + i + 4) { ok = false; return out; }
                    i += 4;
                    flush();
                    out += QChar(char16_t(v));
                    break;
                }
                default: ok = false; return out;
                }
            } else {
                bytes += s[i++];
            }
        }
        if (i >= s.size()) { ok = false; return out; }
        ++i;  // "
        flush();
        return out;
    }
    QJsonArray parseArray(int depth) {
        QJsonArray a;
        ++i;
        ws();
        if (i < s.size() && s[i] == ']') { ++i; return a; }
        while (ok) {
            a.append(parseValue(depth + 1));
            ws();
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            if (i < s.size() && s[i] == ']') { ++i; break; }
            ok = false;
        }
        return a;
    }
    QJsonObject parseObject(int depth) {
        QJsonObject o;
        ++i;
        ws();
        if (i < s.size() && s[i] == '}') { ++i; return o; }
        while (ok) {
            ws();
            if (i >= s.size() || s[i] != '"') { ok = false; break; }
            const QString key = parseString();
            ws();
            if (i >= s.size() || s[i] != ':') { ok = false; break; }
            ++i;
            o.insert(key, parseValue(depth + 1));
            ws();
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            if (i < s.size() && s[i] == '}') { ++i; break; }
            ok = false;
        }
        return o;
    }
};

QJsonDocument QJsonDocument::fromJson(const QByteArray &json, QJsonParseError *error) {
    QtliteJson p(json.str());
    p.ws();
    QJsonDocument doc;
    if (p.i < p.s.size() && (p.s[p.i] == '{' || p.s[p.i] == '[')) {
        QJsonValue v = p.parseValue(0);
        p.ws();
        if (p.ok && p.i == p.s.size()) doc.v = v;
        else p.ok = false;
    } else {
        p.ok = false;
    }
    if (error) {
        error->error = p.ok ? QJsonParseError::NoError : QJsonParseError::IllegalValue;
        error->offset = int(p.i);
    }
    return doc;
}
QByteArray QJsonDocument::toJson(JsonFormat format) const {
    std::string out;
    if (v.isObject()) QtliteJson::object(out, *v.obj, format == Indented, 0);
    else if (v.isArray()) QtliteJson::array(out, *v.arr, format == Indented, 0);
    if (format == Indented && !out.empty()) out += '\n';
    return QByteArray(out);
}
