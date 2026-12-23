// qtlite: the part of Qt 6 Core the voice grammar uses, with Qt's behaviour, on the
// C++ standard library and PCRE2 (16-bit, the engine QRegularExpression uses).
// Strings are UTF-16 like QString, so every index and length matches Qt.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using qint8 = int8_t;
using quint8 = uint8_t;
using qint16 = int16_t;
using quint16 = uint16_t;
using qint32 = int32_t;
using quint32 = uint32_t;
using qint64 = long long;
using quint64 = unsigned long long;
using qsizetype = std::ptrdiff_t;
using qreal = double;
using uint = unsigned int;

#define Q_UNUSED(x) (void)(x)
#define Q_UNREACHABLE() __builtin_unreachable()
#define QT_VERSION_CHECK(a, b, c) (((a) << 16) | ((b) << 8) | (c))
#define QT_VERSION QT_VERSION_CHECK(6, 9, 3)

namespace Qt {
enum SplitBehaviorFlags { KeepEmptyParts = 0, SkipEmptyParts = 1 };
using SplitBehavior = SplitBehaviorFlags;
enum CaseSensitivity { CaseInsensitive = 0, CaseSensitive = 1 };
}  // namespace Qt

template <typename A, typename B>
using QPair = std::pair<A, B>;

// ---------------------------------------------------------------------------
// QChar
class QChar {
public:
    enum SpecialCharacter : char16_t { Null = 0, Tabulation = 0x09, LineFeed = 0x0a, CarriageReturn = 0x0d, Space = 0x20, Nbsp = 0xa0,
                                       ReplacementCharacter = 0xfffd, ObjectReplacementCharacter = 0xfffc, ByteOrderMark = 0xfeff,
                                       LineSeparator = 0x2028, ParagraphSeparator = 0x2029 };
    constexpr QChar() noexcept : u(0) {}
    constexpr QChar(char16_t c) noexcept : u(c) {}
    constexpr QChar(SpecialCharacter c) noexcept : u(char16_t(c)) {}
    constexpr explicit QChar(int c) noexcept : u(char16_t(c)) {}
    constexpr explicit QChar(uint c) noexcept : u(char16_t(c)) {}
    constexpr explicit QChar(char c) noexcept : u(char16_t(uint8_t(c))) {}
    constexpr explicit QChar(char32_t c) noexcept : u(char16_t(c)) {}
    static constexpr QChar fromLatin1(char c) noexcept { return QChar(char16_t(uint8_t(c))); }
    constexpr char16_t unicode() const noexcept { return u; }
    constexpr char toLatin1() const noexcept { return u > 0xff ? '\0' : char(u); }
    bool isNull() const noexcept { return u == 0; }
    bool isSpace() const noexcept;
    bool isDigit() const noexcept;
    bool isNumber() const noexcept;
    bool isLetter() const noexcept;
    bool isLetterOrNumber() const noexcept;
    bool isPunct() const noexcept;
    bool isUpper() const noexcept;
    bool isLower() const noexcept;
    int digitValue() const noexcept;
    QChar toLower() const noexcept;
    QChar toUpper() const noexcept;
    static bool isHighSurrogate(char32_t c) noexcept { return (c & 0xfffffc00) == 0xd800; }
    static bool isLowSurrogate(char32_t c) noexcept { return (c & 0xfffffc00) == 0xdc00; }
    friend constexpr bool operator==(QChar a, QChar b) noexcept { return a.u == b.u; }
    friend constexpr bool operator!=(QChar a, QChar b) noexcept { return a.u != b.u; }
    friend constexpr bool operator<(QChar a, QChar b) noexcept { return a.u < b.u; }
    friend constexpr bool operator==(QChar a, char16_t b) noexcept { return a.u == b; }
    friend constexpr bool operator!=(QChar a, char16_t b) noexcept { return a.u != b; }
    friend constexpr bool operator==(char16_t a, QChar b) noexcept { return a == b.u; }
    friend constexpr bool operator!=(char16_t a, QChar b) noexcept { return a != b.u; }

private:
    char16_t u;
};

class QString;
class QStringView;
class QLatin1String;
class QByteArray;
class QRegularExpression;
class QRegularExpressionMatch;
class QStringList;

// ---------------------------------------------------------------------------
// QByteArray: bytes (UTF-8 here)
class QByteArray {
public:
    QByteArray() = default;
    QByteArray(const char *s) : d(s ? s : "") {}
    QByteArray(const char *s, qsizetype n) : d(s, size_t(n < 0 ? std::strlen(s) : size_t(n))) {}
    explicit QByteArray(std::string s) : d(std::move(s)) {}
    static QByteArray fromStdString(const std::string &s) { return QByteArray(s); }
    std::string toStdString() const { return d; }
    const char *constData() const { return d.c_str(); }
    const char *data() const { return d.c_str(); }
    char *data() { return d.data(); }
    qsizetype size() const { return qsizetype(d.size()); }
    bool isEmpty() const { return d.empty(); }
    QByteArray toLower() const;
    QByteArray toHex() const;
    static QByteArray number(int n) { return QByteArray(std::to_string(n)); }
    QByteArray &append(const QByteArray &o) { d += o.d; return *this; }
    QByteArray &append(char c) { d += c; return *this; }
    QByteArray &operator+=(const QByteArray &o) { d += o.d; return *this; }
    char at(qsizetype i) const { return d[size_t(i)]; }
    char operator[](qsizetype i) const { return d[size_t(i)]; }
    bool operator==(const QByteArray &o) const { return d == o.d; }
    bool operator!=(const QByteArray &o) const { return d != o.d; }
    bool operator<(const QByteArray &o) const { return d < o.d; }
    const std::string &str() const { return d; }

private:
    std::string d;
};

// ---------------------------------------------------------------------------
// QList: a std::vector with Qt's names
template <typename T>
class QList : public std::vector<T> {
    using Base = std::vector<T>;

public:
    using Base::Base;
    QList() = default;
    QList(std::initializer_list<T> l) : Base(l) {}
    QList(const Base &b) : Base(b) {}
    QList(Base &&b) : Base(std::move(b)) {}
    qsizetype size() const { return qsizetype(Base::size()); }
    qsizetype count() const { return size(); }
    qsizetype length() const { return size(); }
    bool isEmpty() const { return Base::empty(); }
    const T &at(qsizetype i) const { return Base::operator[](size_t(i)); }
    T &operator[](qsizetype i) { return Base::operator[](size_t(i)); }
    const T &operator[](qsizetype i) const { return Base::operator[](size_t(i)); }
    T &first() { return Base::front(); }
    const T &first() const { return Base::front(); }
    QList first(qsizetype n) const { return QList(Base::begin(), Base::begin() + n); }
    T &last() { return Base::back(); }
    const T &last() const { return Base::back(); }
    QList last(qsizetype n) const { return QList(Base::end() - n, Base::end()); }
    T &front() { return Base::front(); }
    const T &front() const { return Base::front(); }
    const T &constFirst() const { return Base::front(); }
    const T &constLast() const { return Base::back(); }
    T value(qsizetype i) const { return i >= 0 && i < size() ? at(i) : T(); }
    T value(qsizetype i, const T &def) const { return i >= 0 && i < size() ? at(i) : def; }
    void append(const T &v) { Base::push_back(v); }
    void append(T &&v) { Base::push_back(std::move(v)); }
    void append(const QList &o) { Base::insert(Base::end(), o.begin(), o.end()); }
    void prepend(const T &v) { Base::insert(Base::begin(), v); }
    void insert(qsizetype i, const T &v) { Base::insert(Base::begin() + i, v); }
    using Base::insert;
    void removeAt(qsizetype i) { Base::erase(Base::begin() + i); }
    void removeFirst() { Base::erase(Base::begin()); }
    void removeLast() { Base::pop_back(); }
    T takeFirst() { T v = std::move(Base::front()); Base::erase(Base::begin()); return v; }
    T takeLast() { T v = std::move(Base::back()); Base::pop_back(); return v; }
    T takeAt(qsizetype i) { T v = std::move(Base::operator[](size_t(i))); Base::erase(Base::begin() + i); return v; }
    qsizetype removeAll(const T &v) {
        const auto before = size();
        Base::erase(std::remove(Base::begin(), Base::end(), v), Base::end());
        return before - size();
    }
    bool removeOne(const T &v) {
        auto it = std::find(Base::begin(), Base::end(), v);
        if (it == Base::end()) return false;
        Base::erase(it);
        return true;
    }
    template <typename U>
    bool contains(const U &v) const { return std::find(Base::begin(), Base::end(), v) != Base::end(); }
    qsizetype indexOf(const T &v, qsizetype from = 0) const {
        for (qsizetype i = std::max<qsizetype>(from, 0); i < size(); ++i)
            if (at(i) == v) return i;
        return -1;
    }
    qsizetype lastIndexOf(const T &v) const {
        for (qsizetype i = size() - 1; i >= 0; --i)
            if (at(i) == v) return i;
        return -1;
    }
    QList mid(qsizetype pos, qsizetype len = -1) const {
        if (pos < 0) { if (len >= 0) len += pos; pos = 0; }
        if (pos >= size()) return {};
        if (len < 0 || pos + len > size()) len = size() - pos;
        return QList(Base::begin() + pos, Base::begin() + pos + len);
    }
    QList sliced(qsizetype pos, qsizetype n) const { return QList(Base::begin() + pos, Base::begin() + pos + n); }
    QList sliced(qsizetype pos) const { return QList(Base::begin() + pos, Base::end()); }
    typename Base::const_iterator constBegin() const { return Base::cbegin(); }
    typename Base::const_iterator constEnd() const { return Base::cend(); }
    QList &operator<<(const T &v) { Base::push_back(v); return *this; }
    QList &operator<<(const QList &o) { append(o); return *this; }
    QList &operator+=(const T &v) { Base::push_back(v); return *this; }
    QList &operator+=(const QList &o) { append(o); return *this; }
    QList operator+(const QList &o) const { QList r = *this; r.append(o); return r; }
    bool startsWith(const T &v) const { return !isEmpty() && first() == v; }
    bool endsWith(const T &v) const { return !isEmpty() && last() == v; }
    void swapItemsAt(qsizetype i, qsizetype j) { std::swap(Base::operator[](size_t(i)), Base::operator[](size_t(j))); }
    void move(qsizetype from, qsizetype to) {
        T v = takeAt(from);
        Base::insert(Base::begin() + to, std::move(v));
    }
};
template <typename T>
using QVector = QList<T>;

// ---------------------------------------------------------------------------
// Hash support
size_t qtliteHash(const QString &s);

// Work done since the count was last set to 0, by the text and pattern calls. Their weights are fitted to the
// instructions executed over whole requests (one unit is about 100 of them), so the count follows what a request
// costs. It depends on the texts only, never on the machine: a limit on it stops at the same place everywhere.
extern std::uint64_t qtliteWork;
// Work that is done once and kept (tables) is not counted to the request that needs it first, and never stopped.
struct QtliteUncounted {
    std::uint64_t before = std::exchange(qtliteWork, 0);
    ~QtliteUncounted() { qtliteWork = before; }
};
template <typename T>
struct QtliteHasher {
    size_t operator()(const T &v) const { return std::hash<T>()(v); }
};
template <>
struct QtliteHasher<QString> {
    size_t operator()(const QString &v) const { return qtliteHash(v); }
};
template <>
struct QtliteHasher<QByteArray> {
    size_t operator()(const QByteArray &v) const { return std::hash<std::string_view>()(std::string_view(v.constData(), size_t(v.size()))); }
};
template <>
struct QtliteHasher<QChar> {
    size_t operator()(const QChar &v) const { return v.unicode(); }
};

template <typename T>
class QSet : public std::unordered_set<T, QtliteHasher<T>> {
    using Base = std::unordered_set<T, QtliteHasher<T>>;

public:
    using Base::Base;
    QSet() = default;
    QSet(std::initializer_list<T> l) : Base(l) {}
    template <typename It>
    QSet(It b, It e) : Base(b, e) {}
    bool contains(const T &v) const { return Base::find(v) != Base::end(); }
    bool contains(const QSet &o) const {
        for (const auto &v : o)
            if (!contains(v)) return false;
        return true;
    }
    qsizetype size() const { return qsizetype(Base::size()); }
    qsizetype count() const { return size(); }
    bool isEmpty() const { return Base::empty(); }
    void insert(const T &v) { Base::insert(v); }
    bool remove(const T &v) { return Base::erase(v) > 0; }
    QSet &operator<<(const T &v) { Base::insert(v); return *this; }
    QSet &unite(const QSet &o) { Base::insert(o.begin(), o.end()); return *this; }
    QSet &operator|=(const QSet &o) { return unite(o); }
    QSet &intersect(const QSet &o) {
        for (auto it = Base::begin(); it != Base::end();) it = o.contains(*it) ? std::next(it) : Base::erase(it);
        return *this;
    }
    QSet &subtract(const QSet &o) {
        for (const auto &v : o) Base::erase(v);
        return *this;
    }
    bool intersects(const QSet &o) const {
        for (const auto &v : o)
            if (contains(v)) return true;
        return false;
    }
    QSet operator-(const QSet &o) const { QSet r = *this; r.subtract(o); return r; }
    QSet operator|(const QSet &o) const { QSet r = *this; r.unite(o); return r; }
    QSet operator&(const QSet &o) const { QSet r = *this; r.intersect(o); return r; }
    QList<T> values() const { return QList<T>(Base::begin(), Base::end()); }
    typename Base::const_iterator constFind(const T &v) const { return Base::find(v); }
    typename Base::const_iterator constEnd() const { return Base::cend(); }
};

template <typename K, typename V>
class QHash {
    using Map = std::unordered_map<K, V, QtliteHasher<K>>;

public:
    // Qt iterators: *it is the value; it.key() / it.value().
    class iterator {
    public:
        iterator() = default;
        explicit iterator(typename Map::iterator i) : i(i) {}
        V &operator*() const { return i->second; }
        V *operator->() const { return &i->second; }
        const K &key() const { return i->first; }
        V &value() const { return i->second; }
        iterator &operator++() { ++i; return *this; }
        iterator operator++(int) { iterator t = *this; ++i; return t; }
        bool operator==(const iterator &o) const { return i == o.i; }
        bool operator!=(const iterator &o) const { return i != o.i; }
        typename Map::iterator i;
    };
    class const_iterator {
    public:
        const_iterator() = default;
        explicit const_iterator(typename Map::const_iterator i) : i(i) {}
        const_iterator(const iterator &o) : i(o.i) {}
        const V &operator*() const { return i->second; }
        const V *operator->() const { return &i->second; }
        const K &key() const { return i->first; }
        const V &value() const { return i->second; }
        const_iterator &operator++() { ++i; return *this; }
        const_iterator operator++(int) { const_iterator t = *this; ++i; return t; }
        bool operator==(const const_iterator &o) const { return i == o.i; }
        bool operator!=(const const_iterator &o) const { return i != o.i; }
        typename Map::const_iterator i;
    };
    QHash() = default;
    QHash(std::initializer_list<std::pair<K, V>> l) { for (const auto &kv : l) m.insert_or_assign(kv.first, kv.second); }
    bool contains(const K &k) const { return m.find(k) != m.end(); }
    V value(const K &k) const { auto it = m.find(k); return it == m.end() ? V() : it->second; }
    V value(const K &k, const V &def) const { auto it = m.find(k); return it == m.end() ? def : it->second; }
    iterator insert(const K &k, const V &v) { return iterator(m.insert_or_assign(k, v).first); }
    bool remove(const K &k) { return m.erase(k) > 0; }
    V take(const K &k) { auto it = m.find(k); if (it == m.end()) return V(); V v = std::move(it->second); m.erase(it); return v; }
    void clear() { m.clear(); }
    V &operator[](const K &k) { return m[k]; }
    V operator[](const K &k) const { return value(k); }
    qsizetype size() const { return qsizetype(m.size()); }
    qsizetype count() const { return size(); }
    bool isEmpty() const { return m.empty(); }
    bool empty() const { return m.empty(); }
    QList<K> keys() const { QList<K> r; for (const auto &kv : m) r.append(kv.first); return r; }
    QList<V> values() const { QList<V> r; for (const auto &kv : m) r.append(kv.second); return r; }
    iterator begin() { return iterator(m.begin()); }
    iterator end() { return iterator(m.end()); }
    const_iterator begin() const { return const_iterator(m.cbegin()); }
    const_iterator end() const { return const_iterator(m.cend()); }
    const_iterator cbegin() const { return const_iterator(m.cbegin()); }
    const_iterator cend() const { return const_iterator(m.cend()); }
    const_iterator constBegin() const { return cbegin(); }
    const_iterator constEnd() const { return cend(); }
    iterator find(const K &k) { return iterator(m.find(k)); }
    const_iterator find(const K &k) const { return const_iterator(m.find(k)); }
    const_iterator constFind(const K &k) const { return const_iterator(m.find(k)); }
    const Map &asStd() const { return m; }

private:
    Map m;
};

template <typename K, typename V>
class QMap : public std::map<K, V> {
    using Base = std::map<K, V>;

public:
    using Base::Base;
    QMap() = default;
    QMap(std::initializer_list<std::pair<const K, V>> l) : Base(l) {}
    bool contains(const K &k) const { return Base::find(k) != Base::end(); }
    V value(const K &k, const V &def = V()) const { auto it = Base::find(k); return it == Base::end() ? def : it->second; }
    void insert(const K &k, const V &v) { Base::insert_or_assign(k, v); }
    qsizetype size() const { return qsizetype(Base::size()); }
    bool isEmpty() const { return Base::empty(); }
    QList<K> keys() const { QList<K> r; for (const auto &kv : *this) r.append(kv.first); return r; }
};

// ---------------------------------------------------------------------------
// QString
// Equality four units at a time: the standard library compares UTF-16 one unit at a time, and the same few texts are
// compared thousands of times per request.
inline bool QtliteSameText(const std::u16string &a, const std::u16string &b) {
    const size_t n = a.size();
    if (n != b.size()) return false;
    const char16_t *p = a.data(), *q = b.data();
    size_t i = 0;
    for (; i + 4 <= n; i += 4) {
        uint64_t x, y;
        std::memcpy(&x, p + i, sizeof x);
        std::memcpy(&y, q + i, sizeof y);
        if (x != y) return false;
    }
    for (; i < n; ++i)
        if (p[i] != q[i]) return false;
    return true;
}
class QString {
public:
    using value_type = QChar;
    QString() = default;
    QString(const char16_t *s) : d(s ? s : u"") {}
    QString(const char16_t *s, qsizetype n) : d(s, size_t(n)) {}
    QString(const QChar *s, qsizetype n) : d(reinterpret_cast<const char16_t *>(s), size_t(n)) {}
    QString(QChar c) : d(1, c.unicode()) {}
    QString(qsizetype n, QChar c) : d(size_t(n), c.unicode()) {}
    QString(const char *utf8) { *this = fromUtf8(utf8); }
    explicit QString(std::u16string s) : d(std::move(s)) {}
    QString(const QByteArray &a) { *this = fromUtf8(a.constData(), a.size()); }
    QString(QStringView v);

    static QString fromUtf8(const char *s, qsizetype n = -1);
    static QString fromUtf8(const QByteArray &a) { return fromUtf8(a.constData(), a.size()); }
    static QString fromUtf8(std::string_view s) { return fromUtf8(s.data(), qsizetype(s.size())); }
    static QString fromLatin1(const char *s, qsizetype n = -1);
    static QString fromLatin1(const QByteArray &a) { return fromLatin1(a.constData(), a.size()); }
    static QString fromStdString(const std::string &s) { return fromUtf8(s.data(), qsizetype(s.size())); }
    static QString fromUtf16(const char16_t *s, qsizetype n = -1) { return n < 0 ? QString(s) : QString(s, n); }
    QByteArray toUtf8() const;
    QByteArray toLatin1() const;
    std::string toStdString() const { return toUtf8().toStdString(); }
    std::u16string toStdU16String() const { return d; }
    const char16_t *utf16() const { return d.c_str(); }
    const QChar *constData() const { return reinterpret_cast<const QChar *>(d.data()); }
    const QChar *data() const { return reinterpret_cast<const QChar *>(d.data()); }
    const QChar *unicode() const { return data(); }

    qsizetype size() const { return qsizetype(d.size()); }
    qsizetype length() const { return size(); }
    qsizetype count() const { return size(); }
    bool isEmpty() const { return d.empty(); }
    bool isNull() const { return d.empty(); }
    void clear() { d.clear(); }
    void reserve(qsizetype n) { d.reserve(size_t(n)); }
    void resize(qsizetype n) { d.resize(size_t(n)); }
    void truncate(qsizetype n) { if (n < size()) d.resize(size_t(std::max<qsizetype>(n, 0))); }
    void chop(qsizetype n) { d.resize(size_t(std::max<qsizetype>(size() - n, 0))); }
    QString chopped(qsizetype n) const { return left(size() - n); }

    QChar at(qsizetype i) const { return QChar(d[size_t(i)]); }
    QChar operator[](qsizetype i) const { return QChar(d[size_t(i)]); }
    QChar front() const { return QChar(d.front()); }
    QChar back() const { return QChar(d.back()); }
    QChar first() const { return front(); }
    QString first(qsizetype n) const { return QString(d.substr(0, size_t(n))); }
    QString last(qsizetype n) const { return QString(d.substr(d.size() - size_t(n))); }

    QString mid(qsizetype pos, qsizetype n = -1) const;
    QString left(qsizetype n) const;
    QString right(qsizetype n) const;
    QString sliced(qsizetype pos) const { return QString(d.substr(size_t(pos))); }
    QString sliced(qsizetype pos, qsizetype n) const { return QString(d.substr(size_t(pos), size_t(n))); }
    QString section(QChar sep, qsizetype start, qsizetype end = -1) const;
    QString section(const QString &sep, qsizetype start, qsizetype end = -1) const;

    QString toLower() const;
    QString toUpper() const;
    QString trimmed() const;
    QString simplified() const;
    QString leftJustified(qsizetype width, QChar fill = QChar(u' '), bool truncate = false) const;
    QString rightJustified(qsizetype width, QChar fill = QChar(u' '), bool truncate = false) const;
    QString repeated(qsizetype times) const;

    bool startsWith(const QString &s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool startsWith(QStringView s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool startsWith(QChar c, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool startsWith(const char16_t *s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return startsWith(QString(s), cs); }
    bool startsWith(const char *s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool startsWith(QLatin1String s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool endsWith(const QString &s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool endsWith(QStringView s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool endsWith(QChar c, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool endsWith(const char16_t *s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return endsWith(QString(s), cs); }
    bool endsWith(const char *s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return endsWith(QString(s), cs); }
    bool endsWith(QLatin1String s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool contains(const QString &s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return indexOf(s, 0, cs) >= 0; }
    bool contains(QStringView s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool contains(QChar c, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return indexOf(c, 0, cs) >= 0; }
    bool contains(const char16_t *s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return contains(QString(s), cs); }
    bool contains(const char *s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return indexOf(s, 0, cs) >= 0; }
    bool contains(QLatin1String s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool contains(const QRegularExpression &re, QRegularExpressionMatch *m = nullptr) const;
    qsizetype indexOf(const QString &s, qsizetype from = 0, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    qsizetype indexOf(QChar c, qsizetype from = 0, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    qsizetype indexOf(const char16_t *s, qsizetype from = 0, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return indexOf(QString(s), from, cs); }
    qsizetype indexOf(const char *s, qsizetype from = 0, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    qsizetype indexOf(QLatin1String s, qsizetype from = 0, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    qsizetype indexOf(const QRegularExpression &re, qsizetype from = 0, QRegularExpressionMatch *m = nullptr) const;
    qsizetype lastIndexOf(const QString &s, qsizetype from = -1, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    qsizetype lastIndexOf(QChar c, qsizetype from = -1, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    qsizetype lastIndexOf(const char16_t *s, qsizetype from = -1) const { return lastIndexOf(QString(s), from); }
    qsizetype lastIndexOf(const char *s, qsizetype from = -1) const { return lastIndexOf(QString(s), from); }
    qsizetype count(const QString &s) const;
    qsizetype count(QChar c) const;
    qsizetype count(const QRegularExpression &re) const;

    QString &append(const QString &s) { d += s.d; return *this; }
    QString &append(QChar c) { d += c.unicode(); return *this; }
    QString &append(const char16_t *s) { d += s; return *this; }
    QString &append(const char *s) { return append(QString(s)); }
    QString &prepend(const QString &s) { d.insert(0, s.d); return *this; }
    QString &prepend(QChar c) { d.insert(d.begin(), c.unicode()); return *this; }
    QString &insert(qsizetype i, const QString &s);
    QString &insert(qsizetype i, QChar c) { return insert(i, QString(c)); }
    QString &remove(qsizetype pos, qsizetype n);
    QString &remove(const QString &s, Qt::CaseSensitivity cs = Qt::CaseSensitive);
    QString &remove(QChar c, Qt::CaseSensitivity cs = Qt::CaseSensitive);
    QString &remove(const char16_t *s) { return remove(QString(s)); }
    QString &remove(const char *s) { return remove(QString(s)); }
    QString &remove(const QRegularExpression &re);
    QString &replace(qsizetype pos, qsizetype n, const QString &after);
    QString &replace(const QString &before, const QString &after, Qt::CaseSensitivity cs = Qt::CaseSensitive);
    QString &replace(QChar before, QChar after, Qt::CaseSensitivity cs = Qt::CaseSensitive);
    QString &replace(QChar before, const QString &after, Qt::CaseSensitivity cs = Qt::CaseSensitive);
    QString &replace(const char16_t *before, const char16_t *after) { return replace(QString(before), QString(after)); }
    QString &replace(const char *before, const char *after) { return replace(QString(before), QString(after)); }
    QString &replace(const QRegularExpression &re, const QString &after);
    QString &fill(QChar c, qsizetype n = -1) { d.assign(size_t(n < 0 ? size() : n), c.unicode()); return *this; }

    QStringList split(const QString &sep, Qt::SplitBehavior b = Qt::KeepEmptyParts, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    QStringList split(QChar sep, Qt::SplitBehavior b = Qt::KeepEmptyParts, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    QStringList split(const QRegularExpression &re, Qt::SplitBehavior b = Qt::KeepEmptyParts) const;

    QString arg(const QString &a, int fieldWidth = 0, QChar fill = QChar(u' ')) const;
    QString arg(QStringView a, int fieldWidth = 0, QChar fill = QChar(u' ')) const;
    QString arg(const char16_t *a) const { return arg(QString(a)); }
    QString arg(const char *a) const { return arg(QString(a)); }
    QString arg(QChar a, int fieldWidth = 0, QChar fill = QChar(u' ')) const { return arg(QString(a), fieldWidth, fill); }
    QString arg(char a) const { return arg(QString(QChar::fromLatin1(a))); }
    QString arg(int a, int fieldWidth = 0, int base = 10, QChar fill = QChar(u' ')) const { return arg(qint64(a), fieldWidth, base, fill); }
    QString arg(uint a, int fieldWidth = 0, int base = 10, QChar fill = QChar(u' ')) const { return arg(quint64(a), fieldWidth, base, fill); }
    QString arg(long a, int fieldWidth = 0, int base = 10, QChar fill = QChar(u' ')) const { return arg(qint64(a), fieldWidth, base, fill); }
    QString arg(unsigned long a, int fieldWidth = 0, int base = 10, QChar fill = QChar(u' ')) const { return arg(quint64(a), fieldWidth, base, fill); }
    QString arg(long long a, int fieldWidth = 0, int base = 10, QChar fill = QChar(u' ')) const;
    QString arg(unsigned long long a, int fieldWidth = 0, int base = 10, QChar fill = QChar(u' ')) const;
    QString arg(short a, int fieldWidth = 0, int base = 10, QChar fill = QChar(u' ')) const { return arg(qint64(a), fieldWidth, base, fill); }
    QString arg(double a, int fieldWidth = 0, char format = 'g', int precision = -1, QChar fill = QChar(u' ')) const;
    QString arg(float a, int fieldWidth = 0, char format = 'g', int precision = -1, QChar fill = QChar(u' ')) const { return arg(double(a), fieldWidth, format, precision, fill); }
    template <typename A, typename B, typename... R>
    QString arg(const A &a, const B &b, const R &...r) const { return argMulti({argText(a), argText(b), argText(r)...}); }

    static QString number(int n, int base = 10) { return number(qint64(n), base); }
    static QString number(uint n, int base = 10) { return number(quint64(n), base); }
    static QString number(long n, int base = 10) { return number(qint64(n), base); }
    static QString number(unsigned long n, int base = 10) { return number(quint64(n), base); }
    static QString number(long long n, int base = 10);
    static QString number(unsigned long long n, int base = 10);
    static QString number(double n, char format = 'g', int precision = 6);
    QString &setNum(int n) { return *this = number(n); }
    QString &setNum(double n, char f = 'g', int p = 6) { return *this = number(n, f, p); }

    int toInt(bool *ok = nullptr, int base = 10) const;
    uint toUInt(bool *ok = nullptr, int base = 10) const;
    long toLong(bool *ok = nullptr, int base = 10) const { return long(toLongLong(ok, base)); }
    qint64 toLongLong(bool *ok = nullptr, int base = 10) const;
    quint64 toULongLong(bool *ok = nullptr, int base = 10) const;
    short toShort(bool *ok = nullptr, int base = 10) const;
    double toDouble(bool *ok = nullptr) const;
    float toFloat(bool *ok = nullptr) const;

    int compare(const QString &o, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    static int compare(const QString &a, const QString &b, Qt::CaseSensitivity cs = Qt::CaseSensitive) { return a.compare(b, cs); }
    int localeAwareCompare(const QString &o) const { return compare(o); }
    bool isUpper() const;
    bool isLower() const;

    QString &operator=(const char *s) { return *this = QString(s); }
    QString &operator=(QChar c) { return *this = QString(c); }
    QString &operator+=(const QString &s) { d += s.d; return *this; }
    QString &operator+=(QChar c) { d += c.unicode(); return *this; }
    QString &operator+=(char16_t c) { d += c; return *this; }
    QString &operator+=(const char16_t *s) { d += s; return *this; }
    QString &operator+=(const char *s) { return *this += QString(s); }
    QString &operator+=(QStringView v);

    friend bool operator==(const QString &a, const QString &b) { return QtliteSameText(a.d, b.d); }
    friend bool operator!=(const QString &a, const QString &b) { return !QtliteSameText(a.d, b.d); }
    friend bool operator<(const QString &a, const QString &b) { return a.d < b.d; }
    friend bool operator>(const QString &a, const QString &b) { return a.d > b.d; }
    friend bool operator<=(const QString &a, const QString &b) { return a.d <= b.d; }
    friend bool operator>=(const QString &a, const QString &b) { return a.d >= b.d; }
    friend bool operator==(const QString &a, const char16_t *b) { return a.d == b; }
    friend bool operator!=(const QString &a, const char16_t *b) { return a.d != b; }
    friend bool operator==(const char16_t *a, const QString &b) { return b.d == a; }
    friend bool operator!=(const char16_t *a, const QString &b) { return b.d != a; }
    friend bool operator==(const QString &a, const char *b) { return a.isText(b); }
    friend bool operator!=(const QString &a, const char *b) { return !a.isText(b); }
    friend bool operator==(const char *a, const QString &b) { return b.isText(a); }
    friend bool operator!=(const char *a, const QString &b) { return !b.isText(a); }
    friend bool operator==(const QString &a, QChar b) { return a.size() == 1 && a.d[0] == b.unicode(); }
    friend bool operator!=(const QString &a, QChar b) { return !(a == b); }
    friend QString operator+(const QString &a, const QString &b) { QString r = a; r.d += b.d; return r; }
    friend QString operator+(const QString &a, QChar b) { QString r = a; r.d += b.unicode(); return r; }
    friend QString operator+(QChar a, const QString &b) { QString r(a); r.d += b.d; return r; }
    friend QString operator+(const QString &a, char16_t b) { QString r = a; r.d += b; return r; }
    friend QString operator+(char16_t a, const QString &b) { QString r(QChar{a}); r.d += b.d; return r; }
    friend QString operator+(const QString &a, const char16_t *b) { QString r = a; r.d += b; return r; }
    friend QString operator+(const char16_t *a, const QString &b) { QString r(a); r.d += b.d; return r; }
    friend QString operator+(const QString &a, const char *b) { return a + QString(b); }
    friend QString operator+(const char *a, const QString &b) { return QString(a) + b; }

    using iterator = QChar *;
    using const_iterator = const QChar *;
    const QChar *begin() const { return data(); }
    const QChar *end() const { return data() + size(); }
    const QChar *cbegin() const { return begin(); }
    const QChar *cend() const { return end(); }
    const QChar *constBegin() const { return begin(); }
    const QChar *constEnd() const { return end(); }
    QChar *begin() { return reinterpret_cast<QChar *>(d.data()); }
    QChar *end() { return begin() + size(); }
    std::reverse_iterator<const QChar *> rbegin() const { return std::reverse_iterator<const QChar *>(end()); }
    std::reverse_iterator<const QChar *> rend() const { return std::reverse_iterator<const QChar *>(begin()); }
    void push_back(QChar c) { d += c.unicode(); }
    void push_back(const QString &s) { d += s.d; }
    bool empty() const { return d.empty(); }

    const std::u16string &u16() const { return d; }
    std::u16string &u16() { return d; }

private:
    bool isText(const char *utf8) const;
    static QString argText(const QString &s) { return s; }
    static QString argText(QStringView s);
    static QString argText(const char16_t *s) { return QString(s); }
    static QString argText(const char *s) { return QString(s); }
    static QString argText(QChar c) { return QString(c); }
    QString argMulti(std::initializer_list<QString> args) const;
    std::u16string d;
};

// QStringLiteral: UTF-16 literal, as Qt.
#define QStringLiteral(str) QString(u"" str)
using QLatin1Char = QChar;

// QLatin1String: a view on Latin-1 bytes.
class QLatin1String {
public:
    constexpr QLatin1String() noexcept = default;
    constexpr explicit QLatin1String(const char *s) noexcept : p(s), n(s ? qsizetype(std::char_traits<char>::length(s)) : 0) {}
    constexpr QLatin1String(const char *s, qsizetype len) noexcept : p(s), n(len) {}
    const char *data() const { return p; }
    const char *latin1() const { return p; }
    qsizetype size() const { return n; }
    bool isEmpty() const { return n == 0; }
    QChar at(qsizetype i) const { return QChar::fromLatin1(p[i]); }
    QChar operator[](qsizetype i) const { return at(i); }
    QString toString() const { return QString::fromLatin1(p, n); }
    operator QString() const { return toString(); }
    qsizetype indexOf(QChar c, qsizetype from = 0) const {
        for (qsizetype i = std::max<qsizetype>(from, 0); i < n; ++i)
            if (uint8_t(p[i]) == c.unicode()) return i;
        return -1;
    }
    QLatin1String mid(qsizetype pos, qsizetype len = -1) const {
        if (pos > n) return QLatin1String(p + n, 0);
        if (len < 0 || pos + len > n) len = n - pos;
        return QLatin1String(p + pos, len);
    }
    QLatin1String left(qsizetype len) const { return QLatin1String(p, std::clamp<qsizetype>(len < 0 ? n : len, 0, n)); }
    bool startsWith(QLatin1String o) const { return o.n <= n && std::equal(o.p, o.p + o.n, p); }
    bool contains(QChar c) const { return indexOf(c) >= 0; }
    bool contains(QLatin1String o) const { return toString().contains(o.toString()); }
    bool contains(const QString &o, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return toString().contains(o, cs); }
    bool endsWith(QLatin1String o) const { return o.n <= n && std::equal(o.p, o.p + o.n, p + n - o.n); }
    friend bool operator==(const QString &a, QLatin1String b) { return a.size() == b.n && a.startsWith(b); }
    friend bool operator==(QLatin1String a, const QString &b) { return b == a; }
    friend bool operator!=(const QString &a, QLatin1String b) { return !(a == b); }
    friend bool operator!=(QLatin1String a, const QString &b) { return !(b == a); }
    friend bool operator==(QLatin1String a, QLatin1String b) { return a.n == b.n && std::equal(a.p, a.p + a.n, b.p); }
    friend bool operator==(QStringView a, QLatin1String b);
    friend QString operator+(const QString &a, QLatin1String b) { return a + b.toString(); }
    friend QString operator+(QLatin1String a, const QString &b) { return a.toString() + b; }

private:
    const char *p = nullptr;
    qsizetype n = 0;
};
using QLatin1StringView = QLatin1String;

// ---------------------------------------------------------------------------
// QStringView: a view on UTF-16
class QStringView {
public:
    constexpr QStringView() noexcept = default;
    QStringView(const QString &s) noexcept : p(s.utf16()), n(s.size()) {}
    constexpr QStringView(const char16_t *s, qsizetype len) noexcept : p(s), n(len) {}
    QStringView(const QChar *s, qsizetype len) noexcept : p(reinterpret_cast<const char16_t *>(s)), n(len) {}
    QStringView(const char16_t *s) noexcept : p(s), n(qsizetype(std::char_traits<char16_t>::length(s))) {}
    qsizetype size() const { return n; }
    qsizetype length() const { return n; }
    bool isEmpty() const { return n == 0; }
    bool isNull() const { return p == nullptr; }
    QChar at(qsizetype i) const { return QChar(p[i]); }
    QChar operator[](qsizetype i) const { return QChar(p[i]); }
    QChar front() const { return QChar(p[0]); }
    QChar back() const { return QChar(p[n - 1]); }
    QChar first() const { return front(); }
    QChar last() const { return back(); }
    const char16_t *utf16() const { return p; }
    const QChar *data() const { return reinterpret_cast<const QChar *>(p); }
    QString toString() const { return QString(p, n); }
    QStringView mid(qsizetype pos, qsizetype len = -1) const;
    QStringView left(qsizetype len) const { return QStringView(p, std::clamp<qsizetype>(len < 0 ? n : len, 0, n)); }
    QStringView right(qsizetype len) const { len = std::clamp<qsizetype>(len < 0 ? n : len, 0, n); return QStringView(p + n - len, len); }
    QStringView sliced(qsizetype pos) const { return QStringView(p + pos, n - pos); }
    QStringView sliced(qsizetype pos, qsizetype len) const { return QStringView(p + pos, len); }
    QStringView first(qsizetype len) const { return QStringView(p, len); }
    QStringView last(qsizetype len) const { return QStringView(p + n - len, len); }
    QStringView chopped(qsizetype len) const { return QStringView(p, n - len); }
    void chop(qsizetype len) { n -= len; }
    void truncate(qsizetype len) { if (len < n) n = len; }
    QStringView trimmed() const;
    bool startsWith(QStringView s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return toString().startsWith(s.toString(), cs); }
    bool startsWith(QChar c) const { return n > 0 && p[0] == c.unicode(); }
    bool endsWith(QStringView s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return toString().endsWith(s.toString(), cs); }
    bool endsWith(QChar c) const { return n > 0 && p[n - 1] == c.unicode(); }
    bool contains(QChar c) const { return std::find(p, p + n, c.unicode()) != p + n; }
    bool contains(QStringView s) const { return toString().contains(s.toString()); }
    qsizetype indexOf(QChar c, qsizetype from = 0) const;
    qsizetype indexOf(QStringView s, qsizetype from = 0) const { return toString().indexOf(s.toString(), from); }
    int toInt(bool *ok = nullptr, int base = 10) const { return toString().toInt(ok, base); }
    qint64 toLongLong(bool *ok = nullptr, int base = 10) const { return toString().toLongLong(ok, base); }
    double toDouble(bool *ok = nullptr) const { return toString().toDouble(ok); }
    QString toLower() const { return toString().toLower(); }
    QByteArray toUtf8() const { return toString().toUtf8(); }
    const QChar *begin() const { return data(); }
    const QChar *end() const { return data() + n; }
    friend bool operator==(QStringView a, QStringView b) { return a.n == b.n && std::equal(a.p, a.p + a.n, b.p); }
    friend bool operator!=(QStringView a, QStringView b) { return !(a == b); }
    friend bool operator==(QStringView a, const QString &b) { return a == QStringView(b); }
    friend bool operator==(const QString &a, QStringView b) { return QStringView(a) == b; }
    friend bool operator!=(QStringView a, const QString &b) { return !(a == QStringView(b)); }
    friend bool operator==(QStringView a, const char16_t *b) { return a == QStringView(b); }
    friend bool operator!=(QStringView a, const char16_t *b) { return !(a == QStringView(b)); }

private:
    const char16_t *p = nullptr;
    qsizetype n = 0;
};

inline QString::QString(QStringView v) : d(v.utf16() ? std::u16string(v.utf16(), size_t(v.size())) : std::u16string()) {}
inline QString &QString::operator+=(QStringView v) { d.append(v.utf16(), size_t(v.size())); return *this; }
inline bool QString::startsWith(QStringView s, Qt::CaseSensitivity cs) const { return startsWith(s.toString(), cs); }
inline bool QString::endsWith(QStringView s, Qt::CaseSensitivity cs) const { return endsWith(s.toString(), cs); }
inline bool QString::contains(QStringView s, Qt::CaseSensitivity cs) const { return contains(s.toString(), cs); }
inline QString QString::arg(QStringView a, int fieldWidth, QChar fill) const { return arg(a.toString(), fieldWidth, fill); }
inline QString QString::argText(QStringView s) { return s.toString(); }
inline QString operator+(const QString &a, QStringView b) { return a + b.toString(); }
inline QString operator+(QStringView a, const QString &b) { return a.toString() + b; }
inline bool operator==(QStringView a, QLatin1String b) { return a.toString() == b.toString(); }

// ---------------------------------------------------------------------------
// QStringList
class QStringList : public QList<QString> {
public:
    using QList<QString>::QList;
    QStringList() = default;
    QStringList(const QString &s) { append(s); }
    QStringList(std::initializer_list<QString> l) : QList<QString>(l) {}
    QStringList(const QList<QString> &l) : QList<QString>(l) {}
    QStringList(QList<QString> &&l) : QList<QString>(std::move(l)) {}
    QString join(const QString &sep) const;
    QString join(QChar sep) const { return join(QString(sep)); }
    QString join(const char16_t *sep) const { return join(QString(sep)); }
    QString join(const char *sep) const { return join(QString(sep)); }
    bool contains(const QString &s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    bool contains(const char16_t *s) const { return contains(QString(s)); }
    bool contains(const char *s) const { return contains(QString(s)); }
    bool contains(QStringView s) const { return contains(s.toString()); }
    QStringList filter(const QString &s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const;
    QStringList filter(const QRegularExpression &re) const;
    qsizetype removeDuplicates();
    QStringList &replaceInStrings(const QString &before, const QString &after);
    QStringList &replaceInStrings(const QRegularExpression &re, const QString &after);
    qsizetype indexOf(const QString &s, qsizetype from = 0) const { return QList<QString>::indexOf(s, from); }
    qsizetype indexOf(const QRegularExpression &re, qsizetype from = 0) const;
    QStringList mid(qsizetype pos, qsizetype len = -1) const { return QStringList(QList<QString>::mid(pos, len)); }
    QStringList &operator<<(const QString &s) { append(s); return *this; }
    QStringList &operator<<(const QStringList &l) { append(l); return *this; }
    QStringList &operator+=(const QString &s) { append(s); return *this; }
    QStringList &operator+=(const QStringList &l) { append(l); return *this; }
    QStringList operator+(const QStringList &o) const { QStringList r = *this; r.append(o); return r; }
    void sort(Qt::CaseSensitivity cs = Qt::CaseSensitive);
};

// ---------------------------------------------------------------------------
// QRegularExpression (PCRE2 16-bit, Qt's options and global-match rules)
struct QtliteRegexCode;
class QRegularExpressionMatchIterator;
class QRegularExpression {
public:
    enum PatternOption : unsigned {
        NoPatternOption = 0x0,
        CaseInsensitiveOption = 0x1,
        DotMatchesEverythingOption = 0x2,
        MultilineOption = 0x4,
        ExtendedPatternSyntaxOption = 0x8,
        InvertedGreedinessOption = 0x10,
        DontCaptureOption = 0x20,
        UseUnicodePropertiesOption = 0x40,
    };
    using PatternOptions = unsigned;
    enum MatchType { NormalMatch = 0, PartialPreferCompleteMatch, PartialPreferFirstMatch, NoMatch };
    enum MatchOption : unsigned {
        NoMatchOption = 0x0,
        AnchorAtOffsetMatchOption = 0x1,
        AnchoredMatchOption = AnchorAtOffsetMatchOption,
        DontCheckSubjectStringMatchOption = 0x2,
    };
    using MatchOptions = unsigned;
    enum WildcardConversionOption { DefaultWildcardConversion = 0 };

    QRegularExpression();
    explicit QRegularExpression(const QString &pattern, PatternOptions options = NoPatternOption);
    QRegularExpression(const QRegularExpression &) = default;
    QRegularExpression &operator=(const QRegularExpression &) = default;
    ~QRegularExpression();
    QString pattern() const { return pat; }
    void setPattern(const QString &p);
    PatternOptions patternOptions() const { return opts; }
    void setPatternOptions(PatternOptions o);
    bool isValid() const;
    QString errorString() const;
    qsizetype patternErrorOffset() const;
    int captureCount() const;
    QStringList namedCaptureGroups() const;
    void optimize() const {}
    QRegularExpressionMatch match(const QString &subject, qsizetype offset = 0, MatchType type = NormalMatch,
                                  MatchOptions options = NoMatchOption) const;
    QRegularExpressionMatch match(QStringView subject, qsizetype offset = 0, MatchType type = NormalMatch,
                                  MatchOptions options = NoMatchOption) const;
    QRegularExpressionMatchIterator globalMatch(const QString &subject, qsizetype offset = 0, MatchType type = NormalMatch,
                                                MatchOptions options = NoMatchOption) const;
    static QString escape(const QString &s);
    static QString anchoredPattern(const QString &expression) { return QStringLiteral("\\A(?:") + expression + QStringLiteral(")\\z"); }
    friend bool operator==(const QRegularExpression &a, const QRegularExpression &b) { return a.pat == b.pat && a.opts == b.opts; }

private:
    friend class QRegularExpressionMatch;
    friend class QRegularExpressionMatchIterator;
    QString pat;
    PatternOptions opts = NoPatternOption;
    // Compiled on first use (as Qt), shared between equal patterns.
    const std::shared_ptr<QtliteRegexCode> &compiled() const;
    mutable std::shared_ptr<QtliteRegexCode> code;
};
using QRegularExpressionPatternOptions = QRegularExpression::PatternOptions;

class QRegularExpressionMatch {
public:
    QRegularExpressionMatch() = default;
    bool hasMatch() const { return matched; }
    bool hasPartialMatch() const { return false; }
    bool isValid() const { return valid; }
    int lastCapturedIndex() const { return last; }
    QString captured(int n = 0) const;
    QString captured(const QString &name) const;
    QString captured(QStringView name) const { return captured(name.toString()); }
    QStringView capturedView(int n = 0) const;
    QStringList capturedTexts() const;
    qsizetype capturedStart(int n = 0) const;
    qsizetype capturedEnd(int n = 0) const;
    qsizetype capturedLength(int n = 0) const;
    qsizetype capturedStart(const QString &name) const;
    qsizetype capturedEnd(const QString &name) const;
    qsizetype capturedLength(const QString &name) const;
    bool hasCaptured(int n) const { return n >= 0 && n <= last && capturedStart(n) >= 0; }
    bool hasCaptured(const QString &name) const;
    QRegularExpression regularExpression() const;

private:
    friend class QRegularExpression;
    friend class QRegularExpressionMatchIterator;
    int indexOfName(const QString &name) const;
    std::shared_ptr<QtliteRegexCode> code;  // the compiled pattern (no copy of the pattern text per match)
    std::shared_ptr<const std::u16string> subject;
    std::vector<qsizetype> offsets;  // 2 per group: start, end (-1 = not captured)
    int last = -1;
    bool matched = false;
    bool valid = false;
};

class QRegularExpressionMatchIterator {
public:
    QRegularExpressionMatchIterator() = default;
    bool isValid() const { return valid; }
    bool hasNext() const { return nextMatch.hasMatch(); }
    QRegularExpressionMatch next();
    QRegularExpressionMatch peekNext() const { return nextMatch; }
    QRegularExpression regularExpression() const { return re; }

    // Range support (for (const auto &m : re.globalMatch(s)))
    class Sentinel {};
    class iterator {
    public:
        iterator(QRegularExpressionMatchIterator *i) : it(i) { if (it && it->hasNext()) cur = it->next(); else it = nullptr; }
        const QRegularExpressionMatch &operator*() const { return cur; }
        iterator &operator++() { if (it->hasNext()) cur = it->next(); else it = nullptr; return *this; }
        bool operator!=(Sentinel) const { return it != nullptr; }
        bool operator==(Sentinel) const { return it == nullptr; }

    private:
        QRegularExpressionMatchIterator *it;
        QRegularExpressionMatch cur;
    };

private:
    friend class QRegularExpression;
    friend iterator begin(QRegularExpressionMatchIterator &i) { return iterator(&i); }
    friend Sentinel end(const QRegularExpressionMatchIterator &) { return {}; }
    QRegularExpressionMatch findNext(const QRegularExpressionMatch &after) const;
    QRegularExpression re;
    QRegularExpression::MatchOptions options = 0;
    QRegularExpressionMatch nextMatch;
    bool valid = false;
};

// ---------------------------------------------------------------------------
// JSON (QJsonDocument / QJsonObject / QJsonArray / QJsonValue)
class QJsonObject;
class QJsonArray;
class QJsonValue {
public:
    enum Type { Null = 0x0, Bool = 0x1, Double = 0x2, String = 0x3, Array = 0x4, Object = 0x5, Undefined = 0x80 };
    QJsonValue(Type t = Null) : t(t) {}
    QJsonValue(bool b) : t(Bool), b(b) {}
    QJsonValue(double v) : t(Double), num(v) {}
    QJsonValue(int v) : t(Double), num(v), isInt(true), i64(v) {}
    QJsonValue(qint64 v) : t(Double), num(double(v)), isInt(true), i64(v) {}
    QJsonValue(long v) : QJsonValue(qint64(v)) {}
    QJsonValue(const QString &s) : t(String), str(std::make_shared<QString>(s)) {}
    QJsonValue(const char16_t *s) : QJsonValue(QString(s)) {}
    QJsonValue(const char *s) : QJsonValue(QString::fromUtf8(s)) {}
    QJsonValue(QStringView s) : QJsonValue(s.toString()) {}
    QJsonValue(QLatin1String s) : QJsonValue(s.toString()) {}
    QJsonValue(const QJsonArray &a);
    QJsonValue(const QJsonObject &o);
    Type type() const { return t; }
    bool isNull() const { return t == Null; }
    bool isBool() const { return t == Bool; }
    bool isDouble() const { return t == Double; }
    bool isString() const { return t == String; }
    bool isArray() const { return t == Array; }
    bool isObject() const { return t == Object; }
    bool isUndefined() const { return t == Undefined; }
    bool toBool(bool def = false) const { return t == Bool ? b : def; }
    double toDouble(double def = 0) const { return t == Double ? num : def; }
    int toInt(int def = 0) const;
    qint64 toInteger(qint64 def = 0) const;
    QString toString() const { return t == String ? *str : QString(); }
    QString toString(const QString &def) const { return t == String ? *str : def; }
    QJsonArray toArray() const;
    QJsonObject toObject() const;
    QJsonValue operator[](const QString &key) const;
    QJsonValue operator[](qsizetype i) const;
    friend bool operator==(const QJsonValue &a, const QJsonValue &b);
    friend bool operator!=(const QJsonValue &a, const QJsonValue &b) { return !(a == b); }
    friend bool operator==(const QJsonValue &a, QLatin1String b) { return a.isString() && a.toString() == b.toString(); }
    friend bool operator!=(const QJsonValue &a, QLatin1String b) { return !(a == b); }

private:
    friend class QJsonDocument;
    friend struct QtliteJson;
    Type t = Null;
    bool b = false;
    double num = 0;
    bool isInt = false;
    qint64 i64 = 0;
    std::shared_ptr<QString> str;
    std::shared_ptr<QJsonArray> arr;
    std::shared_ptr<QJsonObject> obj;
};
using QJsonValueRef = QJsonValue &;
using QJsonValueConstRef = const QJsonValue &;

class QJsonArray {
public:
    QJsonArray() = default;
    QJsonArray(std::initializer_list<QJsonValue> l) : v(l) {}
    qsizetype size() const { return qsizetype(v.size()); }
    qsizetype count() const { return size(); }
    bool isEmpty() const { return v.empty(); }
    QJsonValue at(qsizetype i) const { return i >= 0 && i < size() ? v[size_t(i)] : QJsonValue(QJsonValue::Undefined); }
    QJsonValue operator[](qsizetype i) const { return at(i); }
    QJsonValue &operator[](qsizetype i) { return v[size_t(i)]; }
    QJsonValue first() const { return at(0); }
    QJsonValue last() const { return at(size() - 1); }
    void append(const QJsonValue &x) { v.push_back(x); }
    void prepend(const QJsonValue &x) { v.insert(v.begin(), x); }
    void push_back(const QJsonValue &x) { v.push_back(x); }
    void removeAt(qsizetype i) { v.erase(v.begin() + i); }
    void removeFirst() { v.erase(v.begin()); }
    void removeLast() { v.pop_back(); }
    QJsonArray &operator<<(const QJsonValue &x) { v.push_back(x); return *this; }
    QJsonArray &operator+=(const QJsonValue &x) { v.push_back(x); return *this; }
    bool contains(const QJsonValue &x) const { return std::find(v.begin(), v.end(), x) != v.end(); }
    std::vector<QJsonValue>::const_iterator begin() const { return v.begin(); }
    std::vector<QJsonValue>::const_iterator end() const { return v.end(); }
    std::vector<QJsonValue>::iterator begin() { return v.begin(); }
    std::vector<QJsonValue>::iterator end() { return v.end(); }
    static QJsonArray fromStringList(const QStringList &l) { QJsonArray a; for (const auto &s : l) a.append(s); return a; }
    QStringList toStringList() const;
    friend bool operator==(const QJsonArray &a, const QJsonArray &b) { return a.v == b.v; }
    friend bool operator!=(const QJsonArray &a, const QJsonArray &b) { return !(a.v == b.v); }

private:
    std::vector<QJsonValue> v;
};

class QJsonObject {
public:
    using Map = std::map<QString, QJsonValue>;  // Qt keeps keys sorted
    QJsonObject() = default;
    QJsonObject(std::initializer_list<std::pair<QString, QJsonValue>> l) { for (const auto &kv : l) m.insert_or_assign(kv.first, kv.second); }
    qsizetype size() const { return qsizetype(m.size()); }
    qsizetype count() const { return size(); }
    bool isEmpty() const { return m.empty(); }
    bool contains(const QString &k) const { return m.count(k) > 0; }
    QJsonValue value(const QString &k) const { auto it = m.find(k); return it == m.end() ? QJsonValue(QJsonValue::Undefined) : it->second; }
    QJsonValue operator[](const QString &k) const { return value(k); }
    QJsonValue &operator[](const QString &k) { return m[k]; }
    QJsonValue operator[](const char16_t *k) const { return value(QString(k)); }
    QJsonValue &operator[](const char16_t *k) { return m[QString(k)]; }
    QJsonValue operator[](const char *k) const { return value(QString::fromUtf8(k)); }
    QJsonValue &operator[](const char *k) { return m[QString::fromUtf8(k)]; }
    void insert(const QString &k, const QJsonValue &v) { m.insert_or_assign(k, v); }
    void remove(const QString &k) { m.erase(k); }
    QJsonValue take(const QString &k) { QJsonValue v = value(k); m.erase(k); return v; }
    QStringList keys() const { QStringList r; for (const auto &kv : m) r.append(kv.first); return r; }
    Map::const_iterator begin() const { return m.begin(); }
    Map::const_iterator end() const { return m.end(); }
    Map::const_iterator constBegin() const { return m.begin(); }
    Map::const_iterator constEnd() const { return m.end(); }
    Map::const_iterator find(const QString &k) const { return m.find(k); }
    Map::const_iterator constFind(const QString &k) const { return m.find(k); }
    friend bool operator==(const QJsonObject &a, const QJsonObject &b) { return a.m == b.m; }
    friend bool operator!=(const QJsonObject &a, const QJsonObject &b) { return !(a.m == b.m); }

private:
    Map m;
};

struct QJsonParseError {
    enum ParseError { NoError = 0, UnterminatedObject, MissingNameSeparator, UnterminatedArray, MissingValueSeparator,
                      IllegalValue, TerminationByNumber, IllegalNumber, IllegalEscapeSequence, IllegalUTF8String,
                      UnterminatedString, MissingObject, DeepNesting, DocumentTooLarge, GarbageAtEnd };
    int offset = 0;
    ParseError error = NoError;
    QString errorString() const { return error == NoError ? QStringLiteral("no error occurred") : QStringLiteral("parse error"); }
};

class QJsonDocument {
public:
    enum JsonFormat { Indented, Compact };
    QJsonDocument() = default;
    explicit QJsonDocument(const QJsonObject &o) : v(o) {}
    explicit QJsonDocument(const QJsonArray &a) : v(a) {}
    static QJsonDocument fromJson(const QByteArray &json, QJsonParseError *error = nullptr);
    QByteArray toJson(JsonFormat format = Indented) const;
    bool isObject() const { return v.isObject(); }
    bool isArray() const { return v.isArray(); }
    bool isNull() const { return v.isNull() || v.isUndefined(); }
    bool isEmpty() const { return isNull(); }
    QJsonObject object() const { return v.toObject(); }
    QJsonArray array() const { return v.toArray(); }
    void setObject(const QJsonObject &o) { v = QJsonValue(o); }
    void setArray(const QJsonArray &a) { v = QJsonValue(a); }

private:
    QJsonValue v;
};

// QVariant: only what the grammar's headers mention (declarations).
class QVariant {
public:
    QVariant() = default;
    QVariant(const QString &s) : s(s) {}
    QString toString() const { return s; }

private:
    QString s;
};
using QVariantList = QList<QVariant>;
using QVariantMap = QMap<QString, QVariant>;

// ---------------------------------------------------------------------------
// Small globals
template <typename T>
constexpr const T &qBound(const T &lo, const T &v, const T &hi) { return std::max(lo, std::min(hi, v)); }
template <typename T>
constexpr const T &qMax(const T &a, const T &b) { return std::max(a, b); }
template <typename T>
constexpr const T &qMin(const T &a, const T &b) { return std::min(a, b); }
template <typename T>
constexpr T qAbs(const T &v) { return v < T(0) ? -v : v; }
inline int qRound(double d) { return d >= 0.0 ? int(d + 0.5) : int(d - double(int(d - 1)) + 0.5) + int(d - 1); }
inline qint64 qRound64(double d) { return d >= 0.0 ? qint64(d + 0.5) : qint64(d - double(qint64(d - 1)) + 0.5) + qint64(d - 1); }
bool qFuzzyCompare(double a, double b);
inline bool qFuzzyIsNull(double d) { return qAbs(d) <= 0.000000000001; }
inline size_t qHash(const QString &s, size_t seed = 0) { return qtliteHash(s) ^ seed; }
QString qtliteEnv(const char *name);
#define qEnvironmentVariable(name) qtliteEnv(name)
#define Q_ASSERT(x) ((void)0)
#define Q_ASSERT_X(x, w, m) ((void)0)
#define Q_LIKELY(x) (x)
#define Q_UNLIKELY(x) (x)
#define Q_DECL_UNUSED
#define Q_DISABLE_COPY(Class) Class(const Class &) = delete; Class &operator=(const Class &) = delete;
