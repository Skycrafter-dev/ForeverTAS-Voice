#ifndef FV_VOICE_POST062_WINDOWS_H
#define FV_VOICE_POST062_WINDOWS_H

namespace fvoice::post052 {

inline constexpr char kWindowSearchContext62[] = "condition_search_windows_v1";

inline bool PotentialWindow62(const QString &t) {
    if (!(t.contains("iteration") || t.contains("attempt") || t.contains("time_since") ||
          t.contains("restart") ||
          t.contains("last improvement") || t.contains("last improved"))) return false;
    // "Notify once it hits N attempts" and "Once it hits N attempts, notify me"
    // are notifications, not race windows. Only scoped words can enter the new
    // setup grammar: a leading Always/Once needs its two race times.
    static const QRegularExpression leadingWindow(QStringLiteral(
        R"(^(?:always|once) (?:(?:from|between) )?-?[0-9][0-9.]*?(?: ?(?:seconds?|s))? *(?:-|[.][.]|to |and ) *-?[0-9])"));
    return leadingWindow.match(t).hasMatch() ||
           t.contains("always condition") || t.contains("once condition") ||
           t.contains("always rule") || t.contains("once rule") ||
           t.contains("always window") || t.contains("once window") ||
           t.contains("condition always ") || t.contains("condition once ") ||
           t.contains("condition \"always ") || t.contains("condition \"once ") ||
           ((t.contains("from ") || t.contains("between ")) &&
            (t.contains("require at least one tick ") || t.contains("require at least 1 tick ") ||
             t.contains("ensure at least one tick ") || t.contains("ensure at least 1 tick ") ||
             t.contains("require every tick ") || t.contains("ensure every tick ") ||
             t.contains(" at least once") || t.contains(" on every tick") ||
             t.contains("somewhere between") || t.contains("throughout the interval")));
}

inline QString WindowSeconds62(int ms) {
    auto number=QString::number(ms / 1000., 'f', 3);
    while (number.endsWith(u'0')) number.chop(1);
    if (number.endsWith(u'.')) number.chop(1);
    return number;
}

inline QString Compare62(const QString &word) {
    if (word==u"is" || word==u"be" || word==u"equal to" || word==u"equals" || word==u"equal" || word==u"=" || word==u"==")return "=";
    if (word==u"not equal to" || word==u"!=")return "!=";
    if (word==u"at least" || word==u"no less than" || word==u">=")return ">=";
    if (word==u"at most" || word==u"no more than" || word==u"<=")return "<=";
    if (word==u"more than" || word==u"greater than" || word==u"over" || word==u">")return ">";
    if (word==u"less than" || word==u"under" || word==u"below" || word==u"<")return "<";
    return {};
}

inline QString WindowRule62(const QString &r) {
    static const QString relation=QStringLiteral(
        R"((equal to|equals|equal|not equal to|at least|no less than|at most|no more than|more than|greater than|over|less than|under|below|>=|<=|!=|==|=|>|<|is|be))");
    static const QString time=QStringLiteral(R"(([0-9]{1,5}(?:[.][0-9]{1,3})?))");
    static const QString unit=QStringLiteral(R"((milliseconds?|msecs?|ms|seconds?|secs?|s))");
    static const QRegularExpression raw(QStringLiteral(
        R"(^(iterations|time_since\(last_(?:restart|improvement)[.]time\)) *)") + relation +
        QStringLiteral(R"( *)") + time + u'$');
    if (const auto m=raw.match(r);m.hasMatch()) {
        const auto name=m.captured(1), op=Compare62(m.captured(2)), n=m.captured(3);
        if (name==u"iterations") {
            if (const auto count=Int(n,0,999999999)) return name+u' '+op+u' '+QString::number(*count);
        } else if (const auto ms=Milliseconds(n,"s",0,36000000))
            return name+u' '+op+u' '+WindowSeconds62(*ms);
        return {};
    }
    static const QRegularExpression ordinal(QStringLiteral(
        R"(^(?:the )?(?:attempt(?: number)?|iteration(?: number)?)(?: must| should| is| to)?(?: be| to)? )") +
        QStringLiteral(R"((?:)") + relation + QStringLiteral(R"( )?([0-9]{1,9})$)"));
    static const QRegularExpression countFirst(QStringLiteral(R"(^)") + relation +
        QStringLiteral(R"( ([0-9]{1,9}) (?:attempts?|iterations?)(?: (?:have |has )?(?:passed|elapsed|completed))?$)"));
    auto n=ordinal.match(r);
    if (!n.hasMatch())n=countFirst.match(r);
    if (n.hasMatch()) {
        const auto op=n.captured(1).isEmpty()?QStringLiteral("="):Compare62(n.captured(1));
        if (const auto count=Int(n.captured(2),0,999999999))
            return QStringLiteral("iterations ")+op+u' '+QString::number(*count);
    }
    // The restart clock is the search's clock, never a race restart, a
    // respawn or an app relaunch. Only a scoped Always/Once row reaches here.
    static const QString source=QStringLiteral(
        R"((?:the )?(last (?:search )?restart|search (?:last )?restarted|(?:search )?restart|last (?:search )?improvement|search last improved))");
    static const QRegularExpression clock(QStringLiteral(R"(^(?:be )?)") + relation + u' ' + time + u' ' + unit +
        QStringLiteral(R"( (?:(?:has |have )?(?:passed|elapsed) )?(?:since|after) )") + source + u'$');
    static const QRegularExpression clockSubject(
        QStringLiteral(R"(^(?:the )?(?:elapsed )?(?:search )?(?:clock|time) since )") + source +
        QStringLiteral(R"((?: must be | should be | is | be | ))") + relation + u' ' + time + u' ' + unit + u'$');
    const auto clockRule=[](const QString &name, const QString &op, const QString &n, const QString &u) -> QString {
        const auto ms=Milliseconds(n,u,0,36000000);
        const auto comparison=Compare62(op);
        if (!ms || comparison.isEmpty())return {};
        return (name.contains("restart")?QStringLiteral("time_since(last_restart.time) "):
                                         QStringLiteral("time_since(last_improvement.time) "))+
               comparison+u' '+WindowSeconds62(*ms);
    };
    if (const auto m=clock.match(r);m.hasMatch())
        return clockRule(m.captured(4),m.captured(1),m.captured(2),m.captured(3));
    if (const auto m=clockSubject.match(r);m.hasMatch())
        return clockRule(m.captured(1),m.captured(2),m.captured(3),m.captured(4));
    return {};
}

inline std::optional<Command> ParseWindow62(const QString &t) {
    if (!PotentialWindow62(t))return {};
    static const QString seconds=QStringLiteral(R"((-?[0-9]{1,5}(?:[.][0-9]{1,3})?))");
    static const QString interval=QStringLiteral(R"((?:from|between) )")+seconds+
        QStringLiteral(R"((?: seconds?| s)? (?:to|and) )")+seconds+QStringLiteral(R"( (?:race )?(?:seconds?|s))");
    static const QRegularExpression literal(QStringLiteral(
        R"(^(?:(?:add|set) (?:a |the )?condition:? )?("?)(always|once) )")+seconds+
        QStringLiteral(R"( *(?:-|[.][.]) *)")+seconds+QStringLiteral(R"( *: *([^"]+)\1$)"));
    static const QRegularExpression named(QStringLiteral(
        R"(^(?:(?:add|set) (?:a |an |the )?)?(always|once) (?:condition|rule|window) )")+interval+
        QStringLiteral(R"([,:]? (?:require |where |that )?(.+)$)"));
    static const QRegularExpression leading(QStringLiteral(R"(^)")+interval+
        QStringLiteral(R"([,:]? (?:require|ensure) (.+?) (at least once|on every tick|every tick|throughout)$)"));
    static const QRegularExpression allTicks(QStringLiteral(
        R"(^(?:require|ensure) (at least (?:1|one) tick|every tick) )")+interval+
        QStringLiteral(R"([,:]? (?:where |to be |when |that )(.+)$)"));
    static const QRegularExpression wholeWindow(QStringLiteral(
        R"(^(?:add (?:a |the )?condition:? )?(somewhere|throughout (?:the )?interval) )")+interval+
        QStringLiteral(R"([,:]? (?:require |ensure )?(.+)$)"));

    bool once=false;
    QString a,b,rule;
    if (const auto m=literal.match(t);m.hasMatch()) {
        once=m.captured(2)==u"once"; a=m.captured(3); b=m.captured(4); rule=m.captured(5);
    } else if (const auto m=named.match(t);m.hasMatch()) {
        once=m.captured(1)==u"once"; a=m.captured(2); b=m.captured(3); rule=m.captured(4);
    } else if (const auto m=leading.match(t);m.hasMatch()) {
        once=m.captured(4)==u"at least once"; a=m.captured(1); b=m.captured(2); rule=m.captured(3);
    } else if (const auto m=allTicks.match(t);m.hasMatch()) {
        once=m.captured(1).startsWith(QLatin1String("at least")); a=m.captured(2); b=m.captured(3); rule=m.captured(4);
    } else if (const auto m=wholeWindow.match(t);m.hasMatch()) {
        once=m.captured(1)==u"somewhere"; a=m.captured(2); b=m.captured(3); rule=m.captured(4);
    } else {
        return Invalid("Search condition window",{},"Name one Always or Once window in race seconds and one search clock or attempt comparison.");
    }
    const auto from=Milliseconds(a,"s",0,36000000,10), to=Milliseconds(b,"s",0,36000000,10);
    if (!from || !to || *to<*from)
        return Invalid("Search condition window",{},"Use ordered race times on 10 ms ticks.");
    const auto test=WindowRule62(rule.trimmed());
    if (test.isEmpty())
        return Invalid("Search condition window",{},"Use one attempt-number or elapsed search-clock comparison.");
    return Command{"Search condition window","setup.condition",
       {{"expr",(once?QStringLiteral("once "):QStringLiteral("always "))+WindowSeconds62(*from)+u'-'+
                   WindowSeconds62(*to)+QStringLiteral(": ")+test}}, {}, false};
}

inline bool IsWindow62(const Command &cmd) {
    return cmd.capability==u"setup.condition" && cmd.name==u"Search condition window";
}

}  // namespace fvoice::post052
#endif
