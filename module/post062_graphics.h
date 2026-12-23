#ifndef FV_VOICE_POST062_GRAPHICS_H
#define FV_VOICE_POST062_GRAPHICS_H

namespace fvoice::post052 {

inline constexpr char kInGameWireframe62[] = "setup.ingame_wireframe_v1";
inline constexpr char kSimplifiedRealCar62[] = "setup.simplified_real_car_v1";

inline bool Potential62(const QString &text) {
    return text.contains("real car model") || text.contains("wireframe overlay") || text.contains("wire frame overlay") ||
           ((text.contains("wireframe") || text.contains("wire frame") || text.contains("mesh edges") ||
             text.contains("triangle edges")) &&
            (text.contains("in-game") || text.contains("in game") || text.contains("ingame") ||
             text.contains("rendered") || text.contains("game textures"))) ||
           (text.contains("simplified") && (text.contains("car") || text.contains("collision shape")));
}

inline bool New62(const QString &capability) {
    return capability==QLatin1String(kInGameWireframe62) || capability==QLatin1String(kSimplifiedRealCar62);
}

inline std::optional<Command> ParseDedicated62(const QString &source) {
    if (!Potential62(source))return {};
    auto t=source;
    static const QRegularExpression leadingGame(R"(^in (?:the )?in[ -]?game (?:renderer|view|mode)[,]? )");
    if (const auto m=leadingGame.match(t);m.hasMatch())
        t=t.mid(m.capturedEnd())+QStringLiteral(" in in-game view");
    static const QRegularExpression keepTextures(R"([,]? (?:leaving|keeping) (?:the )?(?:game )?textures (?:on|visible)$)");
    t.replace(keepTextures,QStringLiteral(""));
    static const QRegularExpression notShapes(R"([,]? instead of (?:the )?(?:car )?collision shapes$)");
    if (t.contains("simplified")) t.replace(notShapes,QStringLiteral(""));
    // Exact bare checkbox label names this setting. All other car aliases
    // remain view-scoped; no bare "use the game car" or implicit view switch.
    static const QString game=QStringLiteral(R"(in[ -]?game(?: view| mode)?)");
    static const QString simple=QStringLiteral(R"(simplified(?: view| mode)?)");
    static const QString edges=QStringLiteral(R"((?:(?:rendered |visible )?(?:mesh |triangle )?edges|(?:rendered |track )?wire[ -]?frame(?: overlay)?))");
    static const QString overlay=QStringLiteral(R"((?:the )?(?:wire[ -]?frame overlay|(?:rendered )?(?:mesh|triangle) edges over (?:the )?game textures|(?:rendered )?(?:wire[ -]?frame(?: overlay)?|(?:mesh|triangle) edges) (?:over|from) (?:the )?in[ -]?game (?:textures|map)|)") +
        game + u' ' + edges + u'|' + edges + QStringLiteral(R"( (?:in|for|on|from) (?:the )?)") + game +
        QStringLiteral(R"())");
    static const QString car=QStringLiteral(R"((?:the )?(?:(?:real|actual) (?:car model|car body|car)|game car model|car body))");
    static const QString carTarget=QStringLiteral(R"((?:)") + car + QStringLiteral(R"( (?:in|for) (?:the )?)") + simple +
        QStringLiteral(R"(|(?:the )?)") + simple + u' ' + car +
        QStringLiteral(R"(|(?:the )?real car model))");
    static const QString shape=QStringLiteral(R"((?:the )?(?:car's |car )?collision shapes (?:in|for) (?:the )?)") + simple;

    const auto toCommand=[](bool wireframe, bool on) {
        return Command{wireframe?QStringLiteral("In-game wireframe overlay"):QStringLiteral("Real car model in Simplified"),
            wireframe?QString::fromLatin1(kInGameWireframe62):QString::fromLatin1(kSimplifiedRealCar62),
            {{"enabled",on}}, {}, false};
    };

    static const QRegularExpression questions(
        R"(^(?:who|what|when|where|why|which|how|is|are|can|could|would|should|do(?! not\b)|does|did|will|may|has|have)\b)");
    if (questions.match(t).hasMatch())
        return Invalid("Graphics",{},"That sounds like a question about a Graphics setting.");

    static const QRegularExpression verbFirst(QStringLiteral(
        R"(^(enable|disable|show|hide|remove|turn on|turn off|switch on|switch off|display) (?:()") +
        overlay + QStringLiteral(R"()|)") + carTarget + QStringLiteral(R"()$)"));
    static const QRegularExpression stateLast(QStringLiteral(
        R"(^(?:turn|switch|set) (?:()") +
        overlay + QStringLiteral(R"()|)") + carTarget + QStringLiteral(R"()(?: to)? (on|off)$)"));
    if (const auto m=verbFirst.match(t);m.hasMatch()) {
        const auto verb=m.captured(1);
        return toCommand(!m.captured(2).isEmpty(),verb!=u"disable" && verb!=u"hide" && verb!=u"remove" &&
                         verb!=u"turn off" && verb!=u"switch off");
    }
    if (const auto m=stateLast.match(t);m.hasMatch())
        return toCommand(!m.captured(1).isEmpty(),m.captured(2)==u"on");

    static const QRegularExpression useCar(QStringLiteral(
        R"(^(use|keep using|stop using|don't use|do not use) )") + carTarget + u'$');
    static const QRegularExpression useShape(QStringLiteral(
        R"(^(?:show|use|switch back to|switch to) )") + shape + u'$');
    if (const auto m=useCar.match(t);m.hasMatch())
        return toCommand(false,m.captured(1)==u"use" || m.captured(1)==u"keep using");
    if (useShape.match(t).hasMatch())return toCommand(false,false);

    static const QRegularExpression noDirection(QStringLiteral(R"(^(?:toggle|flip) (?:)") + overlay +
                                  u'|' + carTarget + QStringLiteral(R"()$)"));
    if (noDirection.match(t).hasMatch())
        return Invalid("Graphics",{},"Say whether to turn that setting on or off.");
    return {};
}

inline QString Resolve62(const Command &command, const QJsonObject &context, const QSet<QString> &fields,
                         const QJsonObject &descriptor) {
    const bool wireframe=command.capability==QLatin1String(kInGameWireframe62);
    const auto key=wireframe?QStringLiteral("ingame_wireframe_ready_v1"):QStringLiteral("simplified_real_car_ready_v1");
    const auto ready=context.value(key);
    bool declared=false;
    for (const auto &field:descriptor.value("context").toArray())
        if (field.toString()==key) {declared=true;break;}
    if (!declared || !fields.contains(key) || !ready.isBool())
        return QStringLiteral("This ForeverTAS can't verify that Graphics control.");
    if (!ready.toBool())
        return wireframe?QStringLiteral("Rendered wireframe isn't available in this In-game view.")
                        :QStringLiteral("The real car model isn't available in this Simplified view.");
    return {};
}

}  // namespace fvoice::post052
#endif
