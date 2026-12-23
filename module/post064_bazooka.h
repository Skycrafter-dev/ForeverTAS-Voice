#ifndef FV_VOICE_POST064_BAZOOKA_H
#define FV_VOICE_POST064_BAZOOKA_H

// The Bazooka target (setup.bazooka_target_v1). The host writes the script and keeps whatever is left out; it is one
// setup step and never starts a search. "Minimum height 2 metres" means the bazooka's only while the context says that
// it is the target.

namespace fvoice::post052 {

inline constexpr char kBazooka64[] = "setup.bazooka_target_v1";
inline constexpr char kBazookaName64[] = "The Bazooka target";
inline constexpr char kBazookaContext64[] = "bazooka_target_v1";

// Whether this request's host offers the target and has it selected. Set by Answer before anything is parsed.
struct BazookaState64 { bool offered = false, selected = false; };
inline BazookaState64 &Bazooka64() { static BazookaState64 state; return state; }

inline void BindBazooka64(const QJsonObject &context,const QJsonObject &descriptors,const QSet<QString> &fields) {
    const auto key=QString::fromLatin1(kBazookaContext64);
    auto &state=Bazooka64();
    state.offered=descriptors.contains(QLatin1String(kBazooka64));
    state.selected=state.offered && fields.contains(key) && context.value(key).toObject().value("selected").toBool();
}

inline bool IsBazooka64(const Command &c) { return c.capability==QLatin1String(kBazooka64); }

inline bool Potential64(const QString &t) {
    if (t.contains("bazook") || t.contains("bazuka") || t.contains("bazouka")) return true;
    if (!Bazooka64().selected) return false;
    // Its settings said alone. Plans say speed, least and forwards too: only the settings' own words are worth parsing for.
    if (!t.contains("height") && !t.contains("speed") && !t.contains("ward") && !t.contains("running")) return false;
    static const QRegularExpression setting(QStringLiteral(
        R"(\b(?:minimum|minimal|min|least|lowest) (?:launch |take-?off )?(?:height|speed)\b|\b(?:it|this|kind)\b[^,;]{0,10}\b(?:forward|backward|running))"));
    return setting.match(t).hasMatch();
}

inline Command Invalid64(const char *why) {
    return Invalid(QString::fromLatin1(kBazookaName64),QString::fromLatin1(kBazooka64),QString::fromLatin1(why));
}

// The least height or speed: "2 metres" and "250 metres per second" as metres and km/h, for the setting the words name
// (empty: the unit says which). Returns what is wrong with it.
inline const char *Least64(QJsonObject &args,QString setting,const QString &number,const QString &unit) {
    const bool perSecond=unit==u"m/s" || unit.endsWith(QLatin1String("second"));
    const bool fast=perSecond || unit.startsWith(u'k');
    if (setting.isEmpty()) setting=fast ? QStringLiteral("speed") : QStringLiteral("height");
    const bool speed=setting==u"speed";
    if (!unit.isEmpty() && fast!=speed)
        return speed ? "Give the bazooka's speed in km/h or metres per second." : "Give the bazooka's height in metres.";
    bool ok=false;
    double value=number.toDouble(&ok);
    if (perSecond) value*=3.6;
    if (unit==u"cm" || unit.startsWith(QLatin1String("centi"))) value/=100.;
    value=std::round(value*1e6)/1e6;
    // At 0 km/h a launch forwards or backwards can never count as complete.
    if (speed && !(ok && value>0. && value<=1000.)) return "Use a bazooka speed above 0, up to 1000 km/h.";
    if (!speed && !(ok && value>=0. && value<=1000.)) return "Use a bazooka height from 0 to 1000 metres.";
    const auto key=speed ? QStringLiteral("least_speed_kmh") : QStringLiteral("least_height_m");
    if (args.contains(key)) return speed ? "Give one minimum speed." : "Give one minimum height.";
    args.insert(key,value);
    return nullptr;
}

// The kind and the limits said after the bazooka, or alone while it is the target. All of `t` has to be read.
inline Command Details64(QString t,QJsonObject args) {
    static const QString number=QStringLiteral(R"((-?[0-9]+(?:[.][0-9]+)?))");
    static const QString unit=QStringLiteral(
        R"( ?(km/h|kmh|kph|k/h|kilomet(?:er|re)s? (?:per|an|a|/) ?hour|m/s|(?:met(?:er|re)s?|m) (?:per|a|/) ?second|met(?:er|re)s?|m|centimet(?:er|re)s?|cm)\b(?!/| (?:per|a) ))");
    static const QString least=QStringLiteral(
        R"((?:at least|no less than|no lower than|no slower than|more than|greater than|higher than|faster than|above|over|>=|>))");
    static const QString smallest=QStringLiteral(R"((?:minimum|min|least|lowest|minimal))");
    static const QString setting=QStringLiteral(R"((?:launch |take-?off )?(height|speed)(?: gained| gain)?)");
    static const QString filler=QStringLiteral(
        R"(^(?:,|with\b|and\b|at\b|that(?: is|'s| goes| gets)\b|which (?:is|goes|gets)\b|going\b|flying\b|a\b|an\b|the\b|its\b) *)");
    static const QRegularExpression skip(filler);
    static const QRegularExpression kind(QStringLiteral(R"(^(forward|backward|running)s?\b *)"));
    static const QRegularExpression named(QStringLiteral("^")+smallest+u' '+setting+QStringLiteral("(?: (?:of|to|at|is|=))? ?(?:")+
                                          least+QStringLiteral(" )?")+number+QStringLiteral("(?:")+unit+QStringLiteral(")?(?![0-9a-z/.%])(?: high| tall| up)? *"));
    static const QRegularExpression plain(QStringLiteral("^")+setting+QStringLiteral("(?: of| to| is)? ")+least+u' '+number+
                                          QStringLiteral("(?:")+unit+QStringLiteral(")?(?![0-9a-z/.%]) *"));
    static const QRegularExpression amount(QStringLiteral("^(?:")+least+u'|'+smallest+QStringLiteral("(?: of)?) ")+number+unit+
        QStringLiteral(R"((?: (high|tall|up|in the air|(?:off|above) the ground|of height|height|fast|of speed|speed)\b)? *)"));
    static const QRegularExpression bare(QStringLiteral("^(?:at |going |flying )?(faster|higher) than ")+number+QStringLiteral("(?![0-9a-z/.%]| ?")+
                                         unit.mid(2)+QStringLiteral(") *"));
    static const QRegularExpression tall(QStringLiteral("^")+number+unit+QStringLiteral(" (?:high|tall|up|in the air|(?:off|above) the ground)\\b *"));
    static const QRegularExpression missing(QStringLiteral("^")+smallest+u' '+setting+QStringLiteral("(?: (?:of|to|at|is))?$"));
    static const QRegularExpression none(QStringLiteral("^(?:(?:no|without(?: a| any)?) ")+smallest+QStringLiteral("|any) ")+setting+
                                         QStringLiteral("\\b *"));
    static const QRegularExpression half(QStringLiteral(R"(\bhalf (?:a |an )?(met(?:er|re))\b)"));
    t.replace(half,QStringLiteral("0.5 \\1"));
    while (!t.isEmpty()) {
        const char *problem=nullptr;
        QRegularExpressionMatch m;
        if (m=kind.match(t);m.hasMatch()) {
            const auto k=m.captured(1)==u"running" ? m.captured(1) : m.captured(1)+u's';
            if (args.contains("kind") && args.value("kind").toString()!=k) problem="Choose one kind: forwards, backwards or running.";
            args.insert("kind",k);
        } else if (m=named.match(t);m.hasMatch()) {
            problem=Least64(args,m.captured(1),m.captured(2),m.captured(3));
        } else if (m=plain.match(t);m.hasMatch()) {
            problem=Least64(args,m.captured(1),m.captured(2),m.captured(3));
        } else if (m=amount.match(t);m.hasMatch()) {
            const auto word=m.captured(3);
            problem=Least64(args,word.isEmpty() ? QString{} : word==u"fast" || word.endsWith(QLatin1String("speed"))
                                 ? QStringLiteral("speed") : QStringLiteral("height"),m.captured(1),m.captured(2));
        } else if (m=bare.match(t);m.hasMatch()) {
            problem=Least64(args,m.captured(1)==u"faster" ? QStringLiteral("speed") : QStringLiteral("height"),m.captured(2),{});
        } else if (m=tall.match(t);m.hasMatch()) {
            problem=Least64(args,QStringLiteral("height"),m.captured(1),m.captured(2));
        } else if (missing.match(t).hasMatch()) {
            problem="Say how much, for example: minimum height 2 metres.";
        } else if (m=none.match(t);m.hasMatch()) {
            problem=Least64(args,m.captured(1),"0",{});
        } else if (m=skip.match(t);!m.hasMatch() || m.capturedEnd()==t.size()) {
            problem="A bazooka has only a kind, a minimum height and a minimum speed. Say anything else, such as the time "
                    "window or starting the search, as its own command.";
        }
        if (problem) return Invalid64(problem);
        t=t.mid(m.capturedEnd());
    }
    return Command{QString::fromLatin1(kBazookaName64),QString::fromLatin1(kBazooka64),args,{},false};
}

inline std::optional<Command> ParseBazooka64(QString t) {
    if (!Potential64(t)) return {};
    static const QRegularExpression spelling(QStringLiteral(R"(\b(?:bazookas?|bazooker|bazukas?|bazoukas?)\b)"));
    t.replace(spelling,QStringLiteral("bazooka"));
    const bool named=t.contains("bazooka");
    if (named) {
        // "Find a …" and "set the target to …" choose it; "use …" and "make it …" only with an article, a kind or the word
        // target, since a setup or a tab can have that name too.
        static const QRegularExpression choose(QStringLiteral(
            R"(^(?:(?:find|search for|look for|hunt for|aim for|go for|optimi[sz]e for|target)(?: me)? |(?:set|switch|change) (?:the |my )?(?:(?:evaluation|search|scoring) )?target to |((?:use|select|choose|pick|switch to|(?:make|change) (?:it|(?:the |my )?target)(?: to| into)?) ))(a |an |the )?((?:(?:forward|backward|running)s? )*)bazooka( target)?(?![\w'-])(?! (?:setup|tab|script|box|shape|replay|run|map|file)\b) ?(.*)$)"));
        if (const auto m=choose.match(t);m.hasMatch()) {
            const auto kind=m.captured(3);
            const bool clear=m.captured(1).isEmpty() || m.captured(2).startsWith(u'a') || !kind.isEmpty() || !m.captured(4).isEmpty();
            if (!clear) return {};
            return Details64(kind+m.captured(5),{});
        }
        static const QRegularExpression start(QStringLiteral(
            R"(^(?:start|run|begin|launch) (?:(?:a |the |my )?(?:(?:forward|backward|running)s? )?bazooka search\b|(?:(?:a |the )?search|searching|looking|hunting) for (?:a |the )?(?:(?:forward|backward|running)s? )?bazooka\b))"));
        if (start.match(t).hasMatch())
            return Invalid64("Set the bazooka target first, then start the search as its own command.");
    }
    // Its own settings: "the bazooka's minimum height …", or without its name while it is the target.
    if (!named && !Bazooka64().selected) return {};
    static const QRegularExpression edit(QStringLiteral(
        R"(^(?:(set|change|make|raise|lower|increase|reduce|decrease|switch) )?(?:(the |my )?bazooka(?:'s)?(?: target)?(?:'s)? )?(?:(?:the |its )?(?:(kind) )?(?:to |is )?)(.+)$)"));
    static const QRegularExpression limit(QStringLiteral(
        R"(^(?:(?:minimum|min|least|lowest|minimal) (?:launch |take-?off )?(?:height|speed)(?: gained| gain)?(?: (?:of|to|at|is|=))? ?(?:-?[0-9]|at least|$)|(?:no|without(?: a| any)?) (?:minimum|min|least) (?:launch |take-?off )?(?:height|speed)\b))"));
    static const QRegularExpression turn(QStringLiteral(R"(^(?:(?:it|this)(?: to| into)? )?(?:(?:a|the) )?(forward|backward|running)s?(?: (?:one|1))?$)"));
    const auto m=edit.match(t);
    if (!m.hasMatch()) return {};
    const auto rest=m.captured(4);
    const auto way=turn.match(rest);
    // A kind alone is no command ("running"), nor is a limit of anything else ("set the minimum speed limit").
    const bool kind=way.hasMatch() && !(m.captured(1).isEmpty() && m.captured(3).isEmpty());
    if (!kind && !limit.match(rest).hasMatch()) return {};
    if (!Bazooka64().selected) return Invalid64("The target is not a bazooka. Say, for example: find a bazooka, minimum height 2 metres.");
    return Details64(kind ? way.captured(1) : rest,{});
}

inline QString Resolve64(const QJsonObject &context,const QSet<QString> &fields) {
    const auto key=QString::fromLatin1(kBazookaContext64);
    const auto state=context.value(key).toObject();
    if (!fields.contains(key) || !state.value("selected").isBool() || !state.value("editable").isBool())
        return "This ForeverTAS can't verify the Bazooka target.";
    if (!state.value("editable").toBool()) return "The target can't be changed right now. If a search is running, stop it first.";
    return {};
}

}  // namespace fvoice::post052
#endif
