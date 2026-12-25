#ifndef FV_VOICE_POST061_FRAMES_H
#define FV_VOICE_POST061_FRAMES_H

// Definitions for the typed setup extension; included after the common
// parser's types and helpers. No reflection or host version inference.
namespace fvoice::post052 {
inline constexpr char kDistance61[] = "setup.checkpoint_collision_distance_v1";
inline constexpr char kGoal61[] = "setup.race_goal_v1";
inline constexpr char kPanel61[] = "setup.search_controls_panel_v1";
inline constexpr char kComparison61[] = "setup.comparison_inputs_v1";

inline bool Potential61(const QString &t) {
    return LiveTarget60(t) || (t.contains("comparison path") && t.contains("target")) || (t.contains("checkpoint") &&
                ((t.contains("car") && (t.contains("collision") || t.contains("distance"))) ||
                 t.contains("collision gap"))) ||
           (t.contains("search control") || (t.contains("panel") && t.contains("start") && t.contains("stop"))) ||
           (t.contains("comparison") && (t.contains("base") || t.contains("history") ||
                t.contains("saved tas") || t.contains("paste") || t.contains("staged input")));
}

inline bool New61(const QString &name) {
    return name == QLatin1String(kDistance61) || name == QLatin1String(kGoal61) ||
           name == QLatin1String(kPanel61) || name == QLatin1String(kComparison61);
}

inline bool LegacyCompatibleGoal61(const QString &surface,const QString &goal) {
    QString problem;
    const auto old=forevertas::app::ParseLocalIntent(Clean(surface),problem);
    if (!old || old->action!=forevertas::app::LocalAction::SetTarget)return false;
    auto id=old->argument.toLower().trimmed();
    id.replace(u' ',u'-');
    return id==goal;
}

inline bool LegacyBarePanel61(const QString &text) {
    static const QRegularExpression oldHelp(R"(^(?:show|bring up) (?:the |my )?search controls$)");
    return oldHelp.match(text).hasMatch();
}

inline std::optional<int> Millimetres61(const QString &number, const QString &unit) {
    bool ok = false;
    const auto value=number.toDouble(&ok);
    if (!ok || !std::isfinite(value) || value < 0)return {};
    const auto scaled = unit == u"mm" || unit.startsWith(QLatin1String("milli")) ? value :
                        unit == u"cm" || unit.startsWith(QLatin1String("centi")) ? 10.0 * value : 1000.0 * value;
    const auto rounded = std::round(scaled);
    if (std::abs(rounded-scaled)>1e-7 || rounded>10000000)return {};
    return static_cast<int>(rounded);
}

inline std::optional<Command> ParseDedicated61(const QString &t) {
    if (!Potential61(t))return {};
    if (LiveTarget60(t)) {
        static const QRegularExpression goal(
            R"(^(?:(?:set|switch|change) (?:the |my )?(?:(?:evaluation|search|scoring) )?target to |(?:select|choose|pick|use) (?:(?:the |my )?(?:(?:evaluation|search|scoring) )?target )?|make |score by |score by using )(path[ -]follow|stunts?[ -]points)(?: (?:as|for) (?:the |my )?(?:(?:evaluation|search|scoring) )?target| (?:the |my )(?:(?:evaluation|search|scoring) )?target)?(?: for (?:my |the )?(?:already[ -])?loaded comparison)?[.,]?(?: (?:and leave the search stopped|without (?:starting|running) (?:the |a )?search|just pick the target))?$)");
        if (const auto m=goal.match(t);m.hasMatch())
            return Command{"Race goal",kGoal61,{{"goal",m.captured(1).startsWith(QLatin1String("path"))
                       ? QStringLiteral("path-follow") : QStringLiteral("stunt-points")}}, {}, false};
    }
    if (t.contains("comparison path") && t.contains("target")) {
        static const QRegularExpression path(
            R"(^(?:configure|set) (?:the )?target to follow (?:the |my )?comparison path(?: without starting (?:a |the )search)?$)");
        if (path.match(t).hasMatch())return Command{"Race goal",kGoal61,{{"goal","path-follow"}},{},false};
    }
    if (t.contains("panel") || t.contains("search control")) {
        static const QRegularExpression visible(
            R"(^(show|open|reveal|bring up|bring|hide|close) (?:the |my )?(?:search controls(?: panel)?|start\s*(?:[/–-]| and | or | )\s*stop panel|panel (?:labelled|labeled|named) start\s*(?:[/–-]| and | )\s*stop)(?: back(?: into view)?)?(?:[.,]? (?:leave my search alone|without stopping the current search))?$)");
        if (const auto m=visible.match(t);m.hasMatch())
            return Command{"Search controls panel",kPanel61,{{"operation",
                m.captured(1)==u"hide" || m.captured(1)==u"close"?QStringLiteral("hide"):QStringLiteral("show")}}, {}, false};
    }
    if (t.contains("checkpoint") && (t.contains("car") || t.contains("collision gap"))) {
        static const QString prefix=QStringLiteral(
            R"(^(?:require |(?:add|set) (?:the |a )?condition:? (?:requiring |that )?|only (?:keep|accept|score)(?: (?:runs?|attempts?))? (?:if|when) ))");
        static const QString point=QStringLiteral(
            R"((?:(?:the )?nearest checkpoint|(?:the )?(?:physical )?checkpoint(?: (?:number |slot )?([0-9]{1,4}))?))");
        static const QString order=QStringLiteral(
            R"((less than|under|below|at most|no more than|greater than|above|over|at least|no less than|within))");
        static const QString quantity=QStringLiteral(
            R"((-?[0-9]{1,6}(?:[.][0-9]{1,4})?) ?(m|metres?|meters?|cm|centimetres?|centimeters?|mm|millimetres?|millimeters?))");
        static const QRegularExpression geometry(
            prefix + QStringLiteral(R"((?:the )?(?:car(?:'s)? (?:collision )?distance (?:to|from)|(?:collision )?distance (?:from|between) (?:the )?car (?:to|and)) )") +
            point + QStringLiteral(R"( (?:is |to be |must be )?)") + order + u' ' + quantity + u'$');
        static const QRegularExpression hull(
            prefix + QStringLiteral(R"((?:the )?car(?:'s)? (?:collision (?:hull|shape)|hull) (?:is |to be |must be )?)") +
            order + u' ' + quantity + QStringLiteral(R"( (?:to|from|of) )") + point + u'$');
        static const QRegularExpression gap(
            prefix + QStringLiteral(R"((?:the )?collision gap (?:from (?:the )?car )?to )")+
            point+QStringLiteral(R"( (?:is |to be |must be )?)")+order+u' '+quantity+u'$');
        static const QRegularExpression pairFirst(
            prefix+QStringLiteral(R"((?:the )?car[ -]to[ -]checkpoint collision distance for )")+point+
            QStringLiteral(R"( (?:is |to be |must be )?)")+order+u' '+quantity+u'$');
        static const QRegularExpression pairLast(
            prefix+QStringLiteral(R"((?:the )?car[ -]to[ -]checkpoint collision distance (?:is |to be |must be )?)")+
            order+u' '+quantity+QStringLiteral(" for ")+point+u'$');
        static const QRegularExpression surface(
            prefix+QStringLiteral(R"((?:the )?car (?:is |to be |must be )?)")+order+u' '+quantity+
            QStringLiteral(R"( (?:from|of) )")+point+QStringLiteral(R"('s collision (?:surface|shape)$)"));
        auto m=geometry.match(t);
        if (!m.hasMatch())m=gap.match(t);
        if (!m.hasMatch())m=pairFirst.match(t);
        const bool pointFirst=m.hasMatch();
        if (!pointFirst) {
            m=hull.match(t);
            if (!m.hasMatch())m=pairLast.match(t);
            if (!m.hasMatch())m=surface.match(t);
        }
        if (m.hasMatch()) {
            const auto word=m.captured(pointFirst?2:1);
            const auto mm=Millimetres61(m.captured(pointFirst?3:2),m.captured(pointFirst?4:3));
            const auto slot=m.captured(pointFirst?1:4);
            const auto cp=Int(slot,0,1023);
            if (!mm || (!slot.isEmpty() && !cp))
                return Invalid("Checkpoint collision distance",kDistance61,
                      "Give a nonnegative distance to the nearest millimetre and a map checkpoint from 0 to 1023, as numbered in the race view.");
            const auto op=word==u"at most"||word==u"no more than"||word==u"within"?QStringLiteral("lte"):
                          word==u"at least"||word==u"no less than"?QStringLiteral("gte"):
                          word==u"above"||word==u"over"||word==u"greater than"?QStringLiteral("gt"):QStringLiteral("lt");
            QJsonObject args{{"millimetres",*mm},{"relation",op}};
            if (cp)args.insert("checkpoint",*cp);
            return Command{"Checkpoint collision distance",kDistance61,args,{},false};
        }
    }
    if (t.contains("comparison") && !t.contains("offset") && !t.contains("timing")) {
        static const QString source=QStringLiteral(
            R"((?:(?:the |my )?(base)(?: run| inputs)?|(?:the |my )?(?:(?:selected|highlighted) history (?:run|result|improvement)|history (?:run|result|improvement)(?: named)? (.{1,80}?))|(?:the |my )?(pasted inputs|inputs i pasted|staged inputs|inputs i staged)|(?:the |my |a )?saved tas(?: named)? (.{1,80}?)))");
        static const QString comparison=QStringLiteral(R"((?:the |my |our )?comparison(?: car| ghost| inputs| replay| slot))");
        static const QRegularExpression choose(
            QStringLiteral(R"(^(?:use|load|select|make|put) )")+source+
            QStringLiteral(R"( (?:as |into |for )?)")+comparison+u'$');
        static const QRegularExpression from(
            QStringLiteral(R"(^(?:set|load|build) )")+comparison+QStringLiteral(R"( (?:from|to) )")+source+u'$');
        auto m=choose.match(t);
        if (!m.hasMatch())m=from.match(t);
        if (m.hasMatch()) {
            const auto named=m.captured(4).trimmed();
            const auto historyName=m.captured(2).trimmed();
            // The context resolves names to opaque native IDs in Answer.
            // Detection of a selected History row is deliberately explicit.
            const auto type=!m.captured(1).isEmpty()?QStringLiteral("base"):
                !m.captured(3).isEmpty()?QStringLiteral("pasted"):
                !named.isEmpty()?QStringLiteral("tas"):QStringLiteral("history");
            return Command{"Comparison inputs",kComparison61,{{"source_kind",type},{"source_name",named.isEmpty()?historyName:named}}, {}, false};
        }
    }
    return {};
}

inline QString Resolve61(Command &command,const QJsonObject &context,const QSet<QString> &fields) {
    if (command.capability==QLatin1String(kGoal61)) {
        const auto key=QStringLiteral("race_goal_choices_v1");
        const auto state=context.value(key).toObject();
        if (fields.contains(key) && state.value("editable").toBool()) {
            for (const auto &goal:state.value("available").toArray())
                if (goal==command.arguments.value("goal"))return {};
        }
        return "That target is not available for editing in this tab.";
    }
    if (command.capability==QLatin1String(kPanel61)) {
        const auto key=QStringLiteral("search_controls_panel_ready_v1");
        if (fields.contains(key) && context.value(key).toBool())return {};
        return "Search controls cannot be changed in the current layout.";
    }
    if (command.capability==QLatin1String(kComparison61)) {
        const auto key=QStringLiteral("comparison_input_sources_v1");
        if (!fields.contains(key))return "This tab has no verified comparison sources.";
        const auto type=command.arguments.value("source_kind").toString();
        const auto name=command.arguments.value("source_name").toString().trimmed();
        QString id;
        for (const auto &value:context.value(key).toArray()) {
            const auto row=value.toObject();
            if (row.value("kind").toString()!=type ||
                (!name.isEmpty() && row.value("name").toString().trimmed().toLower()!=name.toLower()))continue;
            const auto next=row.value("id").toString();
            if (next.isEmpty() || next.size()>160 || !id.isEmpty())return "That comparison source is ambiguous.";
            id=next;
        }
        if (id.isEmpty())return "That comparison source is not available in this tab.";
        command.arguments=QJsonObject{{"source_id",id}};
    }
    return {};
}
}  // namespace fvoice::post052

#endif
