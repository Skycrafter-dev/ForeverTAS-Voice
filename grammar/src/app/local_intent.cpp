#include "local_semantic_program.h"
#include "local_language.h"
#include "local_catalog_language.h"
#include "local_number_normalizer.h"
#include <QHash>
#include "app/local_intent.h"
#include "app/local_frames.h"
#include "app/local_program.h"
#include <QSet>
#include "searches/algorithm_registry.h"
#include "app/local_help_words.inc" // ids only (header constants)
#include "app/local_pass_subset_intent.h"
#include "app/local_pass_window.h"

#include "mutations/input_event_formatter.h"
#include "searches/search_runner.h"
#include "viewer/go_to.h"

#include <QHash>
#include <QRegularExpression>

#include <array>
#include <cmath>

#ifdef FV_PARSE_MEMO
#include "module/work.h"
#endif

namespace forevertas::app {
#ifdef FV_PARSE_MEMO
// ParseLocalIntent through the memo of one request (module/parse_memo.cpp), for the parses started in this file.
std::optional<LocalIntent> ParseTextAgain(const QString &text, QString &problem);
#else
static std::optional<LocalIntent> ParseTextAgain(const QString &text, QString &problem) { return ParseLocalIntent(text, problem); }
#endif
namespace {

using A = LocalAction;
using E = LocalEffect;
struct Spec {
    A action;
    E effect;
    const char *id;
    const char *example;
    // Exact standalone utterances. Parameter parsers below match complete
    // utterances too; completion suggestions are deliberately not actions.
    const char *phrases;
};

constexpr Spec kCommands[]{
    {A::Status, E::Read, "app.status", "status", "status|what is happening|what's happening|what is my status|show status"},
    {A::Clock, E::Read, "viewer.clock", "where am I?", "time|what time is it|what tick am i on|where am i|current tick|current time"},
    {A::Seek, E::View, "viewer.seek", "go at checkpoint time", ""},
    {A::Speed, E::View, "viewer.speed", "speed 0.5x", ""},
    {A::PassDisable, E::Undoable, "passes.disable", "disable all passes that modify brake inputs", ""},
    {A::PassList, E::Read, "passes.list", "list passes that read steering inputs", ""},
    {A::PassEnable, E::Undoable, "passes.enable", "enable all passes that modify acceleration inputs", ""},
    {A::PassWindow, E::Undoable, "passes.set_window", "set input modification window from half a second until the next checkpoint", ""},
    {A::PassUndo, E::Undoable, "passes.undo", "undo last pass edit", "undo last pass edit|undo the last pass edit"},
    {A::Explain, E::Read, "app.explain", "explain adaptive escalation", ""},
    {A::Inputs, E::Read, "tas.inputs", "show inputs", "inputs|show inputs|check inputs|check my inputs|show base inputs|is my script valid"},
    {A::Search, E::Read, "search.status", "search status", "search status|how many attempts|is my search running|why can't i start|why can't i start a search|show search settings"},
    {A::StrategySettings, E::Read, "search.strategy_settings", "show strategy settings",
     "show strategy settings|show the active strategy settings|show active strategy settings|"
     "show the active strategy's settings|what are the active strategy settings|show the selected strategy settings"},
    {A::CurrentBest, E::Read, "search.current_best", "show current best result",
     "show current best result|show the current best result|what is the current best result|"
     "what is the current search's best result|show the current search best result"},
    {A::OpenHistoryCopy, E::Create, "history.open_copy", "open the selected history result in a new tab",
     "open the selected history result in a new tab|open the selected result in a new tab|"
     "open the selected saved result in a new tab|open selected history result in a new tab|"
     "open the selected completed history result in a new tab|open the selected completed result in a new tab|"
     "copy the selected history result to a new tab|make a new tas from the selected history result"},
    {A::OpenFirstRun, E::Create, "guide.open_first", "open the guided first run",
     "open the guided first run|open guided first run|start the guided first run|show me the guided first run|"
     "open the guided a12 run|show me the guided a12 run|open the guided a twelve run|show me the guided a twelve run"},
    {A::BuildOnBest, E::Undoable, "search.set_build_on_best", "turn on build on best",
     "turn on build on best|turn off build on best|enable build on best|disable build on best|"
     "turn on build on best for the active strategy|turn off build on best for the active strategy|"
     "enable build on each new best|disable build on each new best|"
     "turn on build on each new best|turn off build on each new best"},
    {A::CompareFirstPickup, E::Read, "history.compare_first_pickup",
     "compare the selected history run with the comparison car at the first checkpoint", ""},
    {A::Telemetry, E::Read, "viewer.telemetry", "show car state",
     "show car state|show the car state|what is my speed|show telemetry"},
    {A::Checkpoints, E::Read, "map.checkpoints", "list checkpoints",
     "list checkpoints|list the checkpoints|how many checkpoints|show checkpoints"},
    {A::Available, E::Read, "app.available", "what can i do here",
     "what can i do here|what can i say here|what works here"},
    {A::BaseScore, E::Read, "search.base_score", "show base score",
     "show base score|show the base score|what is the base score"},
    {A::SetStrategy, E::Review, "search.set_strategy", "set strategy to tree search", ""},
    {A::SetTarget, E::Review, "search.set_target", "set target to velocity", ""},
    {A::UseCpu, E::Review, "search.use_cpu", "search on the cpu only",
     "search on the cpu only|use the cpu only|use only the cpu"},
    {A::KeepBest, E::Review, "tas.keep_best", "keep the current best",
     "keep the current best|keep current best|use the current best as base"},
    {A::UndoBase, E::Review, "tas.undo_base", "undo the last base change",
     "undo the last base change|undo last base change"},
    {A::EvaluateBase, E::Review, "search.evaluate_base", "evaluate the base",
     "evaluate the base|evaluate base"},
    {A::DeleteInputsAfter, E::Review, "tas.delete_inputs_after", "delete all inputs after 5 seconds", ""},
    {A::HistoryList, E::Read, "history.list", "list saved results",
     "list saved results|list history|show history|how many saved results"},
    {A::PassSetOne, E::Review, "passes.set_one", "disable pass 2", ""},
    {A::PassAdd, E::Review, "passes.add", "add a random steering pass", ""},
    {A::PassRemove, E::Review, "passes.remove", "remove pass 2", ""},
    {A::PassMove, E::Review, "passes.move", "move pass 2 to position 1", ""},
    {A::CpuWorkers, E::Review, "settings.cpu_workers", "use 4 cpu workers", ""},
    {A::SelectRun, E::View, "viewer.select_run", "show the base run", ""},
    {A::CopyBest, E::View, "results.copy_best", "copy the best inputs",
     "copy the best inputs|copy the current best inputs|copy best inputs"},
    {A::RestartEvery, E::Review, "search.restart_every", "restart the search every 5 minutes", ""},
    {A::RestartsOff, E::Review, "search.restarts_off", "turn off automatic restarts",
     "turn off automatic restarts|turn off auto restart|disable automatic restarts|no automatic restarts"},
    {A::CancelEvaluation, E::Review, "search.cancel_evaluation", "cancel the base evaluation",
     "cancel the base evaluation|cancel base evaluation|stop the base evaluation"},
    {A::DeleteInputsBetween, E::Review, "tas.delete_inputs_between", "delete inputs between 1 and 2 seconds", ""},
    {A::SetOption, E::Review, "search.set_option", "set strategy option build on each new best to off", ""},
    {A::Camera, E::View, "viewer.camera", "far camera",
     "far camera|near camera|internal camera|use the far camera|use the near camera|use the internal camera|"
     "switch to the far camera|switch to the near camera|switch to the internal camera"},
    {A::OpenPicker, E::View, "replay.open_picker", "open a map or replay",
     "open a map or replay|open a replay|open a map|open map or replay"},
    {A::PreviewAttempts, E::View, "analysis.preview_attempts", "turn on attempt preview",
     "turn on attempt preview|turn off attempt preview|preview attempts|stop previewing attempts"},
    {A::AttemptPreviewRead, E::Read, "analysis.attempt_preview", "show attempt preview",
     "show attempt preview|show the attempt preview|what does the attempt preview say"},
    {A::SetupsList, E::Read, "setups.list", "list setups", "list setups|list my setups|show setups|which setups are there"},
    {A::SetupUse, E::Review, "setups.use", "use the speed setup", ""},
    {A::SetupSave, E::Review, "setups.save", "save this setup as my speed setup", ""},
    {A::ComparisonPicker, E::View, "replay.compare_picker", "compare with a replay",
     "compare with a replay|load a comparison car|add a comparison car"},
    {A::RemoveComparison, E::View, "replay.remove_comparison", "remove the comparison car",
     "remove the comparison car|remove comparison car|hide the comparison car"},
    {A::PacksPicker, E::View, "settings.packs_picker", "set the packs folder",
     "set the packs folder|choose the packs folder|set packs folder"},
    {A::UseHistorySetup, E::Review, "history.use_setup", "use the setup of the selected history result",
     "use the setup of the selected history result|use the selected history result's setup|use the selected result's setup"},
    {A::DriveStart, E::View, "viewer.drive_start", "start driving", "start driving|take over|drive it myself"},
    {A::DriveStop, E::View, "viewer.drive_stop", "stop driving", "stop driving|stop manual driving|end the drive"},
    {A::ImprovementSound, E::Review, "settings.improvement_sound", "play a sound on every improvement",
     "play a sound on every improvement|play a sound on the first improvement|turn off the improvement sound|"
     "tell me when the search improves|beep when it improves|no improvement sound"},
    {A::ShiftInputs, E::Review, "tas.shift_inputs_after", "shift inputs after 2 seconds by 0.1 seconds", ""},
    // ("debugger" is not in the recognizer's vocabulary; "debug" is.)
    {A::DebugStart, E::View, "analysis.debug_start", "start debugging",
     "start debugging|debug this tick|open the simulation debugger|start the simulation debugger"},
    {A::DebugStop, E::View, "analysis.debug_stop", "stop debugging",
     "stop debugging|close the simulation debugger|stop the simulation debugger"},
    {A::TabNew, E::View, "tabs.new", "open a new tab", "open a new tab|new tab|add a tab"},
    {A::TabDuplicate, E::View, "tabs.duplicate", "duplicate this tab", "duplicate this tab|duplicate the tab|copy this tab"},
    {A::TabClose, E::Review, "tabs.close", "close this tab", "close this tab|close the tab|close the current tab"},
    {A::CopyRunCode, E::View, "results.copy_run_code", "copy the run code",
     "copy the run code|share the run|copy the best run code|share this run"},
    {A::CopySettingsCode, E::View, "setups.copy_code", "copy the settings code",
     "copy the settings code|share the settings|copy the setup code"},
    {A::ConditionRead, E::Read, "search.condition", "show the condition",
     "show the condition|show the conditions|what is the condition|show the search condition"},
    {A::ConditionClear, E::Review, "search.clear_condition", "clear the condition",
     "clear the condition|clear the conditions|remove the condition|remove all conditions"},
    {A::RandomizeSeeds, E::Review, "search.randomize_seeds", "randomize seeds on start",
     "randomize seeds on start|turn on random seeds|turn off random seeds|keep the same seeds|use fixed seeds"},
    {A::SetBackend, E::Review, "search.set_backend", "use the optimized cpu simulation", ""},
    {A::TasBranchHere, E::Review, "tas.branch_here", "branch a new tas here",
     "branch a new tas here|make a new tas with the inputs up to here|branch here|new tas from here"},
    {A::TasFromStart, E::Review, "tas.new_from_start", "make a new tas from the start",
     "make a new tas from the start|new tas from the start of the map|start a new tas"},
    {A::TabRename, E::Review, "tabs.rename", "rename this tab to speed test", ""},
    {A::SetupToTas, E::Review, "tas.save_setup", "save the setup to the tas",
     "save the setup to the tas|save this setup to the tas|keep this setup with the tas"},
    {A::HistoryKeep, E::Review, "history.keep_selected", "make the selected history result the base",
     "make the selected history result the base|keep the selected history result|use the selected history result as the base"},
    {A::HistoryShareRun, E::View, "history.share_run", "share the selected history run",
     "share the selected history run|copy the selected history run code"},
    {A::HistoryCopyInputs, E::View, "history.copy_inputs", "copy the selected history inputs",
     "copy the selected history inputs|copy the inputs of the selected history result"},
    {A::ShowPanel, E::View, "app.show_panel", "show the history panel", ""},
    {A::HidePanel, E::View, "app.hide_panel", "close the history panel", ""},
    {A::HideAllPanels, E::View, "app.hide_all_panels", "hide all panels",
     "hide all panels|show all panels|hide the panels|show the panels"},
    {A::ResetLayout, E::Review, "app.reset_layout", "reset the layout", "reset the layout|reset layout|reset the panels"},
    // ("tases" is not in the recognizer's vocabulary.)
    {A::TasList, E::Read, "tas.list", "list every tas",
     "list every tas|list each tas|which tas are on this map|list the tas on this map"},
    {A::TasOpen, E::Review, "tas.open", "open tas 2", ""},
    {A::InputsBetween, E::Read, "tas.inputs_between", "show inputs from 5 to 6 seconds", ""},
    {A::VideoExport, E::View, "results.video_export", "export a video",
     "export a video|export the video|make a video|record a video of this run"},
    {A::CueMode, E::View, "settings.cue_mode", "use still highlights",
     "use the guided cursor|use still highlights|turn off cues|turn off the cues|turn on the guided cursor"},
    {A::HistorySelect, E::View, "history.select", "select history result 1", ""},
    {A::RestartAfterAttempts, E::Review, "search.restart_after_attempts", "restart the search after 1000 attempts", ""},
    {A::RestartOnStall, E::Review, "search.restart_on_stall", "restart the search after 2 minutes without improvement", ""},
    {A::PassRange, E::Review, "passes.set_range", "disable passes 2 to 3", ""},
    {A::UndoVoiceEdit, E::Undoable, "app.undo_voice_edit", "undo that",
     "undo that|undo the last voice change|undo my last voice edit|take that back"},
    {A::RedoVoiceEdit, E::Undoable, "app.redo_voice_edit", "redo that", "redo that|redo the last voice change"},
    {A::DeleteInputsAt, E::Review, "tas.delete_inputs_at", "delete the inputs at 1.2 seconds", ""},
    {A::ChangeInput, E::Review, "tas.change_input", "change the steer at 1.2 seconds to 20000", ""},
    {A::TimeUnit, E::View, "settings.time_unit", "show times in seconds",
     "show times in seconds|show times in milliseconds|show times as a clock|show times in minutes and seconds"},
    {A::TogglePreference, E::View, "settings.toggle", "turn on eco mode", ""},
    {A::NearestCheckpoint, E::Read, "map.nearest_checkpoint", "how far is the nearest checkpoint",
     "how far is the nearest checkpoint|where is the nearest checkpoint|how far is the finish|where is the finish"},
    {A::ExamplesAbout, E::Read, "app.examples_about", "what can i say about passes", ""},
    {A::SetupSummary, E::Read, "search.setup_summary", "summarize the setup",
     "summarize the setup|summarize the search setup|what is the setup|describe the setup"},
    {A::PassDescribe, E::Read, "passes.describe", "describe pass 1", ""},
    {A::TasRename, E::Review, "tas.rename", "rename the tas to speed test", ""},
    {A::Whiteboard, E::View, "map.whiteboard", "start drawing",
     "start drawing|stop drawing"},
    {A::DrawingsVisible, E::View, "map.drawings_visible", "hide the drawings",
     "hide the drawings|show the drawings"},
    // Spoken as "trajectory on/off": "show/hide the trajectory" hints lowered
    // a long scoped window sequence below the action threshold. Typed, both work.
    {A::Trajectory, E::View, "viewer.trajectory", "trajectory on", "trajectory on|trajectory off"},
    {A::PassesAll, E::Read, "passes.list_all", "list the passes", "list the passes|list all passes|which passes are there"},
    {A::OptionsList, E::Read, "search.list_options", "which strategies are there",
     "which strategies are there|which targets are there|which pass types are there"},
    // Typed-only so far (no hint phrases): free phrasing is for the planned model.
    {A::PassDuplicate, E::Review, "passes.duplicate", "duplicate pass 1", ""},
    {A::PassReset, E::Review, "passes.reset", "reset pass 1 to its defaults", ""},
    {A::TabByName, E::View, "tabs.focus_name", "switch to the speed test tab", ""},
    {A::InputJump, E::View, "viewer.input_jump", "go to the next input", ""},
    {A::ResultsFolder, E::Read, "results.folder", "where are results saved", ""},
    {A::RestartGoal, E::Review, "search.restart_on_goal", "restart when the best reaches 12.5", ""},
    {A::JumpBack, E::View, "viewer.back", "go back in time", "navigation back|go back in time|go back|back to where i was"},
    {A::Rewind, E::View, "viewer.rewind", "rewind 2 seconds", ""},
    // No hint phrases: as hints they dropped "where are results saved" to 0.66.
    {A::ResultsPicker, E::View, "settings.results_picker", "choose the results folder", ""},
    {A::ExportBest, E::Review, "results.export", "export the best inputs as finish run", ""},
    {A::UndoExport, E::Review, "results.undo_export", "undo the last export",
     "undo the last export|undo my last export|undo last export"},
    {A::AttemptAlert, E::Review, "notifications.existing_job", "ping me at 5000 attempts", ""},
    {A::RemoveAttemptAlert, E::Review, "notifications.cancel_existing", "remove my attempt alert",
     "remove my attempt alert|cancel my attempt alert|remove the attempt alert"},
    {A::InspectLayout, E::Read, "map.inspect_layout", "show the map layout",
     "show the map layout|show map layout|describe the map layout|how long is the driven line"},
    {A::CompareLines, E::Read, "analysis.compare_lines", "compare all splits with the comparison car",
     "compare all splits with the comparison car|compare all checkpoints with the comparison car|compare my line with the comparison car"},
    {A::Tabs, E::Read, "tabs.list", "list tabs", "tabs|list tabs|show tabs|how many tabs"},
    {A::JumpTab, E::View, "tabs.focus", "switch to tab 2", ""},
    {A::NextTab, E::View, "tabs.next", "next tab", "next tab|go to next tab|switch to next tab"},
    {A::PreviousTab, E::View, "tabs.previous", "previous tab", "previous tab|prev tab|go to previous tab|switch to previous tab"},
    {A::Play, E::View, "viewer.play", "play", "play|resume|play replay|play the replay|resume playback|playback"},
    {A::Pause, E::View, "viewer.pause", "pause", "pause|pause replay|pause the replay|pause playback"},
    {A::Faster, E::View, "viewer.faster", "faster", "faster|speed up|speed it up"},
    {A::Slower, E::View, "viewer.slower", "slower", "slower|slow down|slow it down"},
    {A::Step, E::View, "viewer.step", "step back 3 ticks", "step|step forward|next tick|step back|previous tick"},
    {A::Horizon, E::Review, "search.horizon", "set search end to 12.5s", ""},
    {A::AddInput, E::Review, "tas.add_input", "press left at 1.20", ""},
    {A::Start, E::Review, "search.start", "start search", "start search|start the search|run search|start a search"},
    {A::Stop, E::Review, "search.stop", "stop search", "stop search|stop the search|stop searching"},
    {A::Help, E::Read, "app.help", "help", "help|commands|list commands|what can i say|what can you do"}
};

const Spec &Describe(A action) {
    for (const Spec &spec : kCommands)
        if (spec.action == action) return spec;
    Q_UNREACHABLE();
}

const QStringList &SmallWords() {
    static const QStringList words{QStringLiteral("zero"), QStringLiteral("one"), QStringLiteral("two"),
        QStringLiteral("three"), QStringLiteral("four"), QStringLiteral("five"), QStringLiteral("six"),
        QStringLiteral("seven"), QStringLiteral("eight"), QStringLiteral("nine"), QStringLiteral("ten"),
        QStringLiteral("eleven"), QStringLiteral("twelve"), QStringLiteral("thirteen"), QStringLiteral("fourteen"),
        QStringLiteral("fifteen"), QStringLiteral("sixteen"), QStringLiteral("seventeen"), QStringLiteral("eighteen"),
        QStringLiteral("nineteen")};
    return words;
}
const QStringList &TensWords() {
    static const QStringList words{QStringLiteral("twenty"), QStringLiteral("thirty"), QStringLiteral("forty"),
        QStringLiteral("fifty"), QStringLiteral("sixty"), QStringLiteral("seventy"), QStringLiteral("eighty"),
        QStringLiteral("ninety")};
    return words;
}

std::optional<int> UnderHundred(const QStringList &parts) {
    if (parts.size() == 1) {
        const auto n = SmallWords().indexOf(parts.first());
        if (n >= 0) return static_cast<int>(n);
    }
    if (parts.empty() || parts.size() > 2) return {};
    const auto tens = TensWords().indexOf(parts.first());
    if (tens < 0) return {};
    const auto unit = parts.size() == 2 ? SmallWords().indexOf(parts.last()) : 0;
    if (unit < (parts.size() == 2 ? 1 : 0) || unit > 9) return {};
    return (static_cast<int>(tens) + 2) * 10 + static_cast<int>(unit);
}

std::optional<int> UnderThousand(QStringList parts) {
    if (parts.size() < 2 || parts[1] != QLatin1String("hundred")) return UnderHundred(parts);
    const auto hundred = SmallWords().indexOf(parts.takeFirst());
    if (hundred < 1 || hundred > 9) return {};
    parts.removeFirst();
    if (parts.empty()) return static_cast<int>(hundred) * 100;
    if (parts.first() == QLatin1String("and")) parts.removeFirst();
    const auto rest = UnderHundred(parts);
    if (!rest || *rest == 0) return {};
    return static_cast<int>(hundred) * 100 + *rest;
}

QString SpokenNumber(QString value) {
    auto words = value.simplified().replace(u'-', u' ').split(u' ', Qt::SkipEmptyParts);
    const auto thousand = words.indexOf(QStringLiteral("thousand"));
    if (thousand < 0) {
        const auto number = UnderThousand(words);
        return number ? QString::number(*number) : value;
    }
    const auto leading = UnderHundred(words.mid(0, thousand));
    if (!leading || *leading == 0) return value;
    words = words.mid(thousand + 1);
    if (words.empty()) return QString::number(*leading * 1000);
    if (words.first() == QLatin1String("and")) words.removeFirst();
    const auto rest = UnderThousand(words);
    if (!rest || *rest == 0) return value;
    return QString::number(*leading * 1000 + *rest);
}

// Only rewrite a complete grammar value in a parameter position. A
// malformed number is not truncated to a plausible shorter input.
QString SpokenArguments(QString text) {
    static const auto small = SmallWords().join(u'|');
    static const auto tens = TensWords().join(u'|');
    static const auto first = QStringLiteral("(?:%1|%2)").arg(small, tens);
    static const auto compound = first + QStringLiteral("(?:[ -](?:%1|hundred|thousand|and)){0,6}").arg(first);
    static const auto digit = QStringLiteral("(?:[0-9]|%1)").arg(SmallWords().mid(0, 10).join(u'|'));
    static const QRegularExpression decimal(QStringLiteral(R"(\b([0-9]+|%1) point (%2(?: %2){0,2})\b)").arg(compound,digit));
    static const QRegularExpression number(QStringLiteral(R"(\b(%1)\b)").arg(compound));
    // Resolve fractional digits before generic whole-number replacement.
    const auto fraction = decimal.match(text);
    if (fraction.hasMatch()) {
        auto parts = fraction.captured(2).split(u' ');
        for (auto &part : parts) part = SpokenNumber(part);
        text.replace(fraction.capturedStart(), fraction.capturedLength(),
                     SpokenNumber(fraction.captured(1)) + u'.' + parts.join(QString()));
    }
    auto words = number.globalMatch(text);
    QString out;
    qsizetype start = 0;
    while (words.hasNext()) {
        const auto word = words.next();
        out += text.mid(start, word.capturedStart() - start);
        out += SpokenNumber(word.captured(0));
        start = word.capturedEnd();
    }
    out += text.mid(start);
    return out;
}

QString Normalize(QString text) {
    text = text.simplified().toLower();
    // "CPU" is spoken as letters; the recognizer writes them as words.
    static const QRegularExpression cpu(QStringLiteral(R"(\b(?:c p u|cp you|c pu)\b)"));
    text.replace(cpu, QStringLiteral("cpu"));
    if (text.endsWith(u'?') || text.endsWith(u'.') || text.endsWith(u'!')) text.chop(1);
    for (const char *intro : {"could you ", "can you ", "please "}) {
        if (text.startsWith(QLatin1String(intro))) text.remove(0, QLatin1String(intro).size());
    }
    if (text.endsWith(QLatin1String(" please"))) text.chop(7);
    return text.trimmed();
}


std::optional<LocalIntent> ReplayEventIntent(QString text,bool allowNumberedFirst=false) {
    if (!text.contains(QLatin1String("checkpoint")) && !text.contains(QLatin1String("check point")) &&
        !text.contains(QLatin1String("cp")) && !text.contains(QLatin1String("pickup")) &&
        !text.contains(QLatin1String("finish"))) return {};
    // Movement verbs are independent of the reference. Never interpret a
    // question about a checkpoint's timing as permission to move there.
    static const QRegularExpression move(QStringLiteral(
        R"(^(?:(?:put|set|move) (?:the |my )?(?:playhead|replay|race) (?:back )?(?:(?:to|at|on) )?|(?:take|put|bring) me (?:straight )?(?:(?:to|at|on) )?|(?:go|jump|skip|seek|move|advance)(?: straight)?(?: to| at)? |back to ))"));
    static const QRegularExpression when(QStringLiteral(
        R"(^(?:(?:at |to )?the (?:time|moment|tick) (?:where|when) |when )(?:it|the car|we|i) (?:picks? up|reach(?:es)?|hits?|cross(?:es)?|collects?) )"));
    static const QRegularExpression just(QStringLiteral(R"(^(?:just|immediately) (before|after) )"));
    static const QRegularExpression later(QStringLiteral(
        R"(^(.{1,38}?) (milliseconds?|ms|seconds?|secs?|s|ticks?) (before|after) )"));
    static const QRegularExpression fractional(QStringLiteral(
        R"(^(?:(?:([1-9][0-9]?|one|two|three|four|five|six|seven|eight|nine) |a )?(half|halves|quarters?|fifths?|tenths?|hundredths?)) of (?:a|one|1) second (before|after|past) )"));
    static const QRegularExpression checkpoint(QStringLiteral(
        R"(^(?:the )?(?:(current|next|previous|first|second|third|fourth|last) )?checkpoint(?: (?:number )?([a-z0-9 -]{1,34}))?(?: (?:pick ?up )?time)?$)"));
    static const QRegularExpression clockWords(QStringLiteral(R"( (?:pick ?up )?time$)"));
    static const QRegularExpression finish(QStringLiteral(
        R"(^((?:the )?(?:finish|finish line|finish time|finish crossing|recorded finish tick)(?: of (?:this|the selected|the current) run)?|when (?:it|the car|we|this run) (?:finishes|finish|crosses the finish line))$)"));
    auto chop=[&text](const QRegularExpression &pattern) {
        const auto m=pattern.match(text);
        if (m.hasMatch()) text=text.mid(m.capturedEnd());
        return m;
    };
    text.replace(QStringLiteral("check point"), QStringLiteral("checkpoint"));
    static const QRegularExpression currentRun(QStringLiteral(R"(^(?:on|in) this run,? )"));
    if (text.startsWith(QLatin1String("on this run")) || text.startsWith(QLatin1String("in this run")))
        chop(currentRun);  // Current run only: never choose another displayed run.
    const bool askedToMove = chop(move).hasMatch();
    if (askedToMove && text.size() <= 150) {
        // These are timeline aliases, not numbers/targets guessed by
        // text matching. The live replay still resolves the typed mark,
        // including ambiguity, out-of-range and stale checks.
        static const QRegularExpression cp(QStringLiteral(R"(\bcp ?(?=\d)|\bcp\b)"));
        text.replace(cp, QStringLiteral("checkpoint "));
        text = text.simplified();
        static const QRegularExpression pickupFor(QStringLiteral(R"(^(?:the )?pickup for (?:the )?checkpoint\b)"));
        text.replace(pickupFor, QStringLiteral("checkpoint"));
        // A numbered checkpoint's first pickup is not the first pickup
        // of the race. Number resolution only moves if the run has one
        // matching pickup; repeated IDs still open the native chooser.
        static const QRegularExpression firstPossessive(QStringLiteral(
            R"(\bcheckpoint (?:number )?([a-z0-9 -]{1,34})['’]s (?:first|1st) pick(?:[ -])?up(?: time)?$)"));
        static const QRegularExpression firstOfNumber(QStringLiteral(
            R"(\b(?:the )?(?:first|1st) pick(?:[ -])?up (?:of|at|for) (?:the )?checkpoint (?:number )?([a-z0-9 -]{1,34})$)"));
        if (allowNumberedFirst) for (const auto *form : {&firstPossessive,&firstOfNumber}) {
            if (const auto m=form->match(text);m.hasMatch()) {
                bool ok=false;
                const int number=SpokenNumber(m.captured(1)).toInt(&ok);
                if (!ok || number<1 || number>99999)return {};
                text.replace(m.capturedStart(),m.capturedLength(),QStringLiteral("checkpoint %1").arg(number));
                static const QRegularExpression shortFraction(QStringLiteral(
                    R"(^(?:(?:[1-9][0-9]?|one|two|three|four|five|six|seven|eight|nine|a) )?(?:half|halves|quarters?|fifths?|tenths?|hundredths?)(?= (?:before|after|past) checkpoint ))"));
                if (const auto fraction=shortFraction.match(text);fraction.hasMatch())
                    text.insert(fraction.capturedEnd(),QStringLiteral(" of a second"));
                break;
            }
        }
        static const QRegularExpression namedPickup(QStringLiteral(R"(\b(next|previous|first|last) pickup\b)"));
        text.replace(namedPickup, QStringLiteral("\\1 checkpoint"));
        static const QRegularExpression hitOrTime(QStringLiteral(R"(^(?:the )?checkpoint (?:hit|pickup|pick up)$)"));
        if (hitOrTime.match(text).hasMatch()) text=QStringLiteral("checkpoint");
        static const QRegularExpression nextWithScope(QStringLiteral(R"(^(?:the )?next checkpoint (?:from here|the car actually reaches|my car will get)$)"));
        if (nextWithScope.match(text).hasMatch()) text=QStringLiteral("next checkpoint");
        static const QRegularExpression previousWithScope(QStringLiteral(
            R"(^(?:the )?(?:last checkpoint (?:i|we) passed before now|checkpoint immediately before the playhead)$)"));
        if (previousWithScope.match(text).hasMatch()) text=QStringLiteral("previous checkpoint");
        static const QRegularExpression aroundPickup(QStringLiteral(
            R"(^(?:the )?(next|previous|first|last) checkpoint\s*,? (plus|minus) (\d+(?:\.\d+)?)\s*(milliseconds?|ms|seconds?|secs?|s|ticks?)$)"));
        if (const auto offset=aroundPickup.match(text);offset.hasMatch()) {
            text=offset.captured(3)+u' '+offset.captured(4)+
                (offset.captured(2)==u"minus"?" before ":" after ")+offset.captured(1)+" checkpoint";
        }
    }
    ReplayEventReference ref;
    if (const auto seam=chop(just); seam.hasMatch()) {
        // The native replay clock advances in 10 ms ticks.
        ref.offsetMs = seam.captured(1) == QLatin1String("before") ? -10 : 10;
    } else if (const auto span=chop(fractional); span.hasMatch()) {
        const auto count=span.captured(1).isEmpty()?1:SpokenNumber(span.captured(1)).toInt();
        const auto unit=span.captured(2);
        const int base=unit.startsWith(QLatin1String("half"))||unit==QLatin1String("halves")?500:
                       unit.startsWith(QLatin1String("quarter"))?250:
                       unit.startsWith(QLatin1String("fifth"))?200:
                       unit.startsWith(QLatin1String("tenth"))?100:10;
        if (count<=0) return {};
        ref.offsetMs=count*base*(span.captured(3)==QLatin1String("before")?-1:1);
    } else if (const auto span=chop(later); span.hasMatch()) {
        const auto amountText=SpokenArguments(span.captured(1));
        const auto unit=span.captured(2);
        bool read=false;
        double amount=amountText.toDouble(&read);
        if (!read && (amountText == "half" || amountText == "half a")) {
            amount=0.5;
            read=true;
        }
        const double scale = unit.startsWith(QLatin1String("tick")) ? 10. :
            (unit == QLatin1String("ms") || unit.startsWith(QLatin1String("millisecond"))) ? 1. : 1000.;
        const double ms=amount * scale;
        if (!read || !std::isfinite(ms) || ms < 0 || ms > 600000 ||
            std::abs(ms/10. - std::round(ms/10.)) > 1e-8) return {};
        ref.offsetMs = static_cast<qint64>(std::llround(ms)) *
                       (span.captured(3) == QLatin1String("before") ? -1 : 1);
    }
    static const QRegularExpression relativePickup(QStringLiteral(
        R"(^(?:it|the car|we|i) (?:picks? up|reach(?:es)?|hits?|cross(?:es)?|collects?) )"));
    const bool pickupWording=chop(when).hasMatch() || (ref.offsetMs && chop(relativePickup).hasMatch());
    QString label;
    if (finish.match(text).hasMatch()) {
        if (!askedToMove && ref.offsetMs == 0) return {};
        ref.kind = ReplayEventKind::Finish;
        label = QStringLiteral("finish");
    } else {
        const auto clock=clockWords.match(text);
        if (clock.hasMatch()) text=text.left(clock.capturedStart());
        const auto selected=checkpoint.match(text);
        if (!selected.hasMatch()) return {};
        const auto modifier=selected.captured(1), number=selected.captured(2);
        if (!askedToMove && !ref.offsetMs && !pickupWording && modifier.isEmpty() && number.isEmpty()) return {};
        if (!modifier.isEmpty() && !number.isEmpty()) return {};
        label=QStringLiteral("checkpoint");
        if (!number.isEmpty()) {
            bool valid=false;
            const int index=SpokenNumber(number).toInt(&valid);
            if (!valid || index <= 0 || index > 99999) return {};
            ref.kind=ReplayEventKind::Number;
            ref.number=index;
            label += QStringLiteral(" %1").arg(index);
        } else if (!modifier.isEmpty()) {
            if (modifier == QLatin1String("current")) ref.kind=ReplayEventKind::Current;
            if (modifier == QLatin1String("next")) ref.kind=ReplayEventKind::Next;
            if (modifier == QLatin1String("previous")) ref.kind=ReplayEventKind::Previous;
            if (modifier == QLatin1String("first")) ref.kind=ReplayEventKind::First;
            if (modifier == QLatin1String("last")) ref.kind=ReplayEventKind::Last;
            if (modifier=="second" || modifier=="third" || modifier=="fourth") {
                ref.kind=ReplayEventKind::Ordinal;
                ref.number=modifier=="second" ? 2 : modifier=="third" ? 3 : 4;
            }
            label = modifier + u' ' + label;
        }
    }
    LocalIntent intent{A::Seek, label};
    intent.replayEvent=ref;
    return intent;
}

std::optional<int> PassWindowStart(QString text) {
    if (text == "start" || text == "the start" || text == "the beginning") return 0;
    static const QRegularExpression duration(QStringLiteral(
        R"(^(.{1,40}?)\s*(milliseconds?|ms|seconds?|secs?|s|ticks?)$)"));
    static const QRegularExpression value(QStringLiteral(R"(^(\d{0,10})(?:\.(\d{1,3}))?$)"));
    const auto unit = duration.match(text);
    if (!unit.hasMatch()) return {};
    auto quantity = SpokenArguments(unit.captured(1).trimmed());
    if (quantity == "half" || quantity == "half a") quantity = QStringLiteral("0.5");
    const auto digits = value.match(quantity);
    if (!digits.hasMatch() || (digits.captured(1).isEmpty() && digits.captured(2).isEmpty())) return {};
    const auto kind = unit.captured(2);
    const auto whole = digits.captured(1).toLongLong();
    const auto fraction = digits.captured(2).leftJustified(3, u'0').toLongLong();
    qint64 ms = 0;
    if (kind.startsWith(QLatin1String("tick"))) {
        if (fraction) return {};
        ms = whole * 10;
    } else if (kind == "ms" || kind.startsWith(QLatin1String("millisecond"))) {
        if (fraction) return {};
        ms = whole;
    } else {
        ms = whole * 1000 + fraction;
    }
    if (ms > kMaximumSimulationHorizonMs || ms % 10) return {};
    return static_cast<int>(ms);
}

std::optional<LocalPassCapability> PassWindowCapability(QString text, bool &preserve) {
    // All ordinals refer to the unchanged ordered capability match. An
    // unqualified "the first" is not inferred to be an exclusion.
    static const QRegularExpression exception(QStringLiteral(
        R"( except (?:the )?(?:first matching(?: one| pass)?|first match)$)"));
    static const QRegularExpression compact(QStringLiteral(
        R"(^(?:all |the )?(brake|steering|acceleration|accelerate|gas)[ -](writing|reading) passes$)"));
    static const QRegularExpression descriptive(QStringLiteral(
        R"(^(?:all |the )?passes (?:that|which) (write|modify|change|read)(?: to)? (?:the )?(brake|steering|acceleration|accelerate|gas)(?: inputs?)?$)"));
    if (const auto except = exception.match(text); except.hasMatch()) {
        preserve = true;
        text = text.left(except.capturedStart());
    }
    const auto fixed = compact.match(text);
    const auto described = descriptive.match(text);
    if (!fixed.hasMatch() && !described.hasMatch()) return {};
    const auto channel = fixed.hasMatch() ? fixed.captured(1) : described.captured(2);
    const bool read = fixed.hasMatch() ? fixed.captured(2) == "reading" : described.captured(1) == "read";
    return LocalPassCapability{
        channel == "brake" ? ModifierChannel::Brake :
        channel == "steering" ? ModifierChannel::Steering :
        channel == "gas" ? ModifierChannel::Gas : ModifierChannel::Accelerate,
        read ? ModifierAccess::Reads : ModifierAccess::Writes};
}

std::optional<ReplayEventReference> PassWindowEvent(QString text) {
    text.replace(QStringLiteral("pick-up"), QStringLiteral("pickup"));
    text.replace(QStringLiteral("check point"), QStringLiteral("checkpoint"));
    // The range's "until" already denotes time; restore "when" before a
    // natural event clause for the shared replay-reference reader.
    if (text.startsWith("it ") || text.startsWith("the car ") || text.startsWith("we "))
        text.prepend(QStringLiteral("when "));
    const auto event = ReplayEventIntent(QStringLiteral("go to ") + text);
    return event ? event->replayEvent : std::nullopt;
}

std::optional<LocalWindowNavigation> WindowFollowUp(const QString &target, const LocalPassWindowPlan &plan) {
    static const QRegularExpression endpoint(QStringLiteral(
        R"(^(?:the |that )?window (start|end)$|^(?:its |the )(start|end)(?: of (?:the |that )?window)?$)"));
    if (target.isEmpty()) return LocalWindowNavigation::None;
    if (target == "there") return LocalWindowNavigation::End;  // the last named bound
    if (const auto bound = endpoint.match(target); bound.hasMatch())
        return (bound.captured(1) == "start" || bound.captured(2) == "start")
            ? LocalWindowNavigation::Start : LocalWindowNavigation::End;
    if (target == "that checkpoint" || target == "the checkpoint") {
        const auto anchor = plan.endAtStartEvent ? plan.startEvent : plan.endEvent;
        if (anchor && anchor->kind != ReplayEventKind::Finish && (plan.endAtStartEvent || !anchor->offsetMs))
            return LocalWindowNavigation::End;
    }
    return {};
}

// Questions and refusals the grammar gives on purpose: the wording layers
// may not turn them into an action (see ParseLocalIntent).
static const QString kAskAllPasses = QStringLiteral("Do you mean all matching passes? Say ‘all passes’ to apply to every match.");
static const QString kAskPauseOrStop = QStringLiteral("Pause playback or stop search? Specify which.");
static const QString kAskOneThing = QStringLiteral("Ask one thing at a time.");
static const QString kCancelled = QStringLiteral("Cancelled. Nothing changed.");
static const QString kSwitchTabsFirst = QStringLiteral("Switch tabs first, then ask for that checkpoint.");
static const QString kLabelsNotPaths = QStringLiteral("Use ‘export the best inputs as finish run’. Labels only, not paths.");
static const QString kOneInputOnly = QStringLiteral("Add just one input, without a comment or another command.");
static const QString kOneShortCommand = QStringLiteral("Use a single command of at most 256 characters.");
static const QString kAskPassFilter = QStringLiteral("Name a pass input and an explicit filter. Say first matching pass for an exclusion.");
static bool DecisiveProblem(const QString &problem) {
    for (const QString *p : {&kAskAllPasses, &kAskPauseOrStop, &kAskOneThing, &kCancelled, &kSwitchTabsFirst, &kLabelsNotPaths, &kOneInputOnly, &kOneShortCommand, &kAskPassFilter})
        if (problem == *p) return true;
    return false;
}
std::optional<LocalIntent> PassWindowIntent(const QString &text, QString &problem) {
    static const QRegularExpression general(QStringLiteral(
        R"(^(?:set|change|make|limit|restrict|keep) (?:the )?(?:(?:all )?enabled pass windows?|(?:input )?(?:modifications|mutations)|(?:(?:input )?modifications?|mutation|pass) windows?) from )"));
    static const QRegularExpression scoped(QStringLiteral(
        R"(^for (.{1,118}?)(?:,)? (?:set|change|limit) (?:the )?(?:(?:input modification|modifier|pass) )?windows? from )"));
    static const QRegularExpression range(QStringLiteral(R"(^(.{1,68}?) (?:to|until|through) (.{1,95})$)"));
    const auto generalOrder = general.match(text);
    const auto scopedOrder = scoped.match(text);
    if (!generalOrder.hasMatch() && !scopedOrder.hasMatch()) return {};
    LocalPassWindowPlan plan;
    if (scopedOrder.hasMatch()) {
        plan.capability = PassWindowCapability(scopedOrder.captured(1), plan.preserveFirstMatch);
        if (!plan.capability) {
            problem = kAskPassFilter;
            return {};
        }
    }
    problem = QStringLiteral("Use a start time and a checkpoint in the selected replay.");
    auto body = text.mid(scopedOrder.hasMatch() ? scopedOrder.capturedEnd() : generalOrder.capturedEnd());
    static const QRegularExpression sequence(QStringLiteral(
        R"((?:(?:[,.;])? (?:and )?then(?:,)? |(?:[,.;])? after that(?:,)? |,? and |[.;] )(?:go|jump|seek|move (?:the )?play ?head)(?: to| at)? (.{1,55})$)"));
    const auto following = sequence.match(body);
    if (following.hasMatch()) body = body.left(following.capturedStart());
    const auto parts = range.match(body);
    if (!parts.hasMatch()) return {};
    if (const auto fixed = PassWindowStart(parts.captured(1)); fixed) {
        plan.startMs = *fixed;
    } else {
        plan.startEvent = PassWindowEvent(parts.captured(1));
        if (!plan.startEvent) {
            problem = QStringLiteral("Use a 10 ms-aligned start or a replay event with an offset.");
            return {};
        }
    }
    auto endText = parts.captured(2);
    endText.replace(QStringLiteral("check point"), QStringLiteral("checkpoint"));
    if (plan.startEvent &&
        ((plan.startEvent->kind != ReplayEventKind::Finish && (endText == "that checkpoint" || endText == "the checkpoint")) ||
         (plan.startEvent->kind == ReplayEventKind::Finish && (endText == "the finish" || endText == "that finish")))) {
        plan.endAtStartEvent = true;
    } else {
        plan.endEvent = PassWindowEvent(endText);
        if (!plan.endEvent) return {};
    }
    const auto navigation = WindowFollowUp(following.captured(1), plan);
    if (!navigation) {
        problem = QStringLiteral("Say ‘then go to the window start’ or ‘then go to the window end’.");
        return {};
    }
    plan.navigation = *navigation;
    LocalIntent intent{A::PassWindow, {}};
    intent.passWindow = std::make_shared<const LocalPassWindowPlan>(std::move(plan));
    problem.clear();
    return intent;
}

const Spec *ExactStandalonePhrase(const QString &text) {
    // The catalog is immutable. Keep the same first matching Spec when
    // aliases overlap, without scanning every alias for every failed parse.
    static const auto index = [] {
#ifdef FV_PARSE_MEMO
        const QtliteUncounted uncounted;
#endif
        QHash<QString, const Spec *> table;
        for (const Spec &spec : kCommands) {
            for (const auto &phrase : QString::fromLatin1(spec.phrases).split(u'|', Qt::SkipEmptyParts)) {
                if (!table.contains(phrase)) table.insert(phrase, &spec);
            }
        }
        return table;
    }();
    return index.value(text, nullptr);
}

bool HasPhrase(const Spec &spec, const QString &text) {
    if (!spec.phrases[0]) return false;
    const QLatin1String phrases(spec.phrases);
    qsizetype start = 0;
    for (;;) {
        const qsizetype end = phrases.indexOf(QLatin1Char('|'), start);
        if (text == phrases.mid(start, end == -1 ? -1 : end - start)) return true;
        if (end == -1) return false;
        start = end + 1;
    }
}

std::optional<LocalIntent> CheckpointComparison(const QString &text) {
    // The History subject, first pickup, and orientation are explicit;
    // no generic "compare" can reinterpret Base or a different result.
    static const QRegularExpression inquiry(QStringLiteral(
        R"(^(?:how (?:far|much) (?:ahead|behind) (?:was|is) |compare )(?:the )?selected (?:completed )?history (?:run|result|preview) at (?:the |its )?first (?:checkpoint|check point|pick ?up)(?: (compared (?:with|to)|versus|against|with) (?:the |a )?(?:loaded )?comparison car)?$)"));
    static const QRegularExpression reverseOrder(QStringLiteral(
        R"(^compare (?:the )?selected (?:completed )?history (?:run|result|preview) (?:with|against|to) (?:the |a )?(?:loaded )?comparison car at (?:the |its )?first (?:checkpoint|check point|pick ?up)$)"));
    static const QRegularExpression reply(QStringLiteral(
        R"(^(?:compare (?:it )?with )?(?:the |a )?(?:loaded )?comparison car$)"));
    LocalIntent intent{A::CompareFirstPickup,{}};
    if (const auto match=inquiry.match(text); match.hasMatch()) {
        intent.pickupReference=match.captured(1).isEmpty()
            ? LocalPickupReference::Unspecified : LocalPickupReference::LoadedComparisonCar;
        return intent;
    }
    if (reverseOrder.match(text).hasMatch()) {
        intent.pickupReference=LocalPickupReference::LoadedComparisonCar;
        return intent;
    }
    if (reply.match(text).hasMatch()) {
        intent.pickupReference=LocalPickupReference::ClarificationReply;
        return intent;
    }
    return {};
}

QRegularExpressionMatch OrderedLocalParts(const QString &text) {
    // Separate two clauses only where order is explicit. Callers must
    // fully parse both clauses and explicitly permit that dependency.
    static const QRegularExpression order(QStringLiteral(
        R"(^(.[^;]{0,150}?)(?:\s*[,.;]\s*|\s+)(?:and )?then (.+)$)"));
    return order.match(text);
}

std::optional<LocalIntent> ReplayViewSequence(const QString &text, QString &problem) {
    // Playback from a named point is one bound effect. Do not start
    // playback if the referenced marker can't be resolved.
    static const QRegularExpression direct(QStringLiteral(
        R"(^(?:play (?:the replay )?from|resume (?:playback )?from) (.{1,118})$)"));
    if (const auto start=direct.match(text);start.hasMatch()) {
        auto seek=ReplayEventIntent(QStringLiteral("go to ")+start.captured(1));
        if (seek && seek->replayEvent) {
            seek->replayFollowup=LocalReplayFollowup::PlayFromResolvedEvent;
            return seek;
        }
    }
    const auto parts=OrderedLocalParts(text);
    if (!parts.hasMatch()) return {};
    auto seek=ReplayEventIntent(parts.captured(1).trimmed());
    if (!seek || !seek->replayEvent) return {};
    const auto next=parts.captured(2).trimmed();
    static const QRegularExpression fromBound(QStringLiteral(
        R"(^(?:play|resume(?: playback)?) from (?:there|that (?:one|point|checkpoint))$)"));
    if (!HasPhrase(Describe(A::Play),next) && next!="start playback" && !fromBound.match(next).hasMatch()) {
        problem=QStringLiteral("After a replay jump, say ‘then play from there’. No steps were applied.");
        return {};
    }
    seek->replayFollowup=LocalReplayFollowup::PlayFromResolvedEvent;
    return seek;
}

std::optional<LocalIntent> OpenReplaySequence(const QString &text) {
    static const QRegularExpression move(QStringLiteral(R"(^(?:go|jump|seek|move) (?:to|at) )"));
    // Speech cannot distinguish the spellings "its" and "it's". Admit
    // either spelling only in this closed, same-new-tab destination.
    static const QRegularExpression possessive(QStringLiteral(R"(\bit(?:['’])?s )"));
    const auto parts=OrderedLocalParts(text);
    if (!parts.hasMatch() || !HasPhrase(Describe(A::OpenHistoryCopy),parts.captured(1).trimmed())) return {};
    auto destination=parts.captured(2);
    const auto verb=move.match(destination);
    if (!verb.hasMatch()) return {};
    if (destination.endsWith(QLatin1String(" in the new tab"))) destination.chop(15);
    destination.replace(possessive,QStringLiteral("the "));
    const auto seek=ReplayEventIntent(destination);
    if (!seek || !seek->replayEvent || seek->replayEvent->offsetMs!=0) return {};
    switch (seek->replayEvent->kind) {
    case ReplayEventKind::Only: case ReplayEventKind::First: case ReplayEventKind::Last:
    case ReplayEventKind::Number: case ReplayEventKind::Ordinal:
        break;
    default: return {};
    }
    LocalIntent intent{A::OpenHistoryCopy,{}};
    intent.openedReplaySeek=seek->replayEvent;
    return intent;
}

// These narrowly scoped acoustic spellings never modify typed commands.
// Every successful match is parsed again into the complete semantic plan,
// which must agree with the other decoder on all effect-bearing fields.
// The free witness decoder's observed spellings of pass-number and worker
// commands (generated speech): "disabled past to", "move cast free to
// position one", "used to workers", "use far superior workers", "use to cp
// you workers". Only these
// actions, only whole words; the repaired witness must still parse to the
// same typed command, so a different number never agrees.
std::optional<LocalIntent> RepairRegistryNumberWitness(const LocalIntent &chosen, const QString &independent) {
    const bool passes = chosen.action == A::PassSetOne || chosen.action == A::PassRemove || chosen.action == A::PassMove;
    const bool workers = chosen.action == A::CpuWorkers;
    const bool cuts = chosen.action == A::DeleteInputsAfter || chosen.action == A::DeleteInputsBetween;
    if (!passes && !workers && !cuts) return {};
    static const QHash<QString, QString> verbs{{QStringLiteral("disabled"), QStringLiteral("disable")},
        {QStringLiteral("enabled"), QStringLiteral("enable")}, {QStringLiteral("removed"), QStringLiteral("remove")},
        {QStringLiteral("moved"), QStringLiteral("move")}, {QStringLiteral("used"), QStringLiteral("use")},
        {QStringLiteral("past"), QStringLiteral("pass")}, {QStringLiteral("passed"), QStringLiteral("pass")},
        {QStringLiteral("cast"), QStringLiteral("pass")}, {QStringLiteral("path"), QStringLiteral("pass")}};
    static const QHash<QString, QString> numbers{{QStringLiteral("to"), QStringLiteral("two")},
        {QStringLiteral("too"), QStringLiteral("two")}, {QStringLiteral("for"), QStringLiteral("four")},
        {QStringLiteral("fore"), QStringLiteral("four")}, {QStringLiteral("won"), QStringLiteral("one")},
        {QStringLiteral("free"), QStringLiteral("three")}, {QStringLiteral("tree"), QStringLiteral("three")},
        {QStringLiteral("ate"), QStringLiteral("eight")}};
    auto heard = Normalize(independent);
    if (workers) heard.replace(QStringLiteral(" cp you "), QStringLiteral(" cpu "));
    if (cuts) {
        heard.replace(QStringLiteral(" and puts "), QStringLiteral(" inputs "));
        heard.replace(QStringLiteral(" in puts "), QStringLiteral(" inputs "));
    }
    auto words = heard.split(u' ', Qt::SkipEmptyParts);
    for (qsizetype i = 0; i < words.size(); ++i) {
        auto &word = words[i];
        if (verbs.contains(word)) { word = verbs.value(word); continue; }
        const bool beforePosition = i + 1 < words.size() && words[i + 1] == QLatin1String("position");
        if (numbers.contains(word) && !beforePosition) word = numbers.value(word);
        else if (workers && word == QLatin1String("far")) word = QStringLiteral("four");
        else if (workers && word == QLatin1String("superior")) word = QStringLiteral("cpu");
    }
    QString problem;
    auto repaired = ParseTextAgain(words.join(u' '), problem);
    if (!repaired || repaired->action != chosen.action) return {};
    return repaired;
}

// This works on a complete, otherwise unparseable audio reading only.
// A checkpoint's displayed number is not its position in the sequence:
// never reinterpret "first" as "one", or guess a missing reference.
QString ReplayPairWitness(QString heard, bool openingCopy) {
    static const QRegularExpression thenSound(QStringLiteral(
        R"(\bthan (?=(?:play|resume|start playback|jump|seek|go|move|moved)\b))"));
    heard.replace(thenSound, QStringLiteral("then "));
    if (!openingCopy) {
        // "And play from there" has one possible causal ordering once
        // the general decoder has heard an explicit seek-then-play pair.
        // Never infer order for independent actions or an unspecified Play.
        static const QRegularExpression dependent(QStringLiteral(
            R"(\band (?=(?:play the replay|(?:play|resume(?: playback)?) from (?:there|that (?:checkpoint|point|one)))$))"));
        heard.replace(dependent,QStringLiteral("then "));
    }
    const auto parts = OrderedLocalParts(heard);
    if (!parts.hasMatch()) return {};
    auto left = parts.captured(1).trimmed();
    auto right = parts.captured(2).trimmed();
    if (openingCopy) {
        if (!HasPhrase(Describe(A::OpenHistoryCopy),left)) return {};
        if (right.startsWith(QLatin1String("moved to ")))
            right.replace(0,5,QStringLiteral("move"));
    } else if (right.startsWith(QLatin1String("resume play back"))) {
        right.replace(7,9,QStringLiteral("playback"));
    }

    // Only the single number occupying the last slot of the event clause.
    // Both the reference and the continuation have to parse in full again.
    static const QRegularExpression numberSound(QStringLiteral(
        R"(\bcheck ?point (?:number )?(won|to|too|for|fore|ate)(?=$| in the new tab$))"));
    auto &event = openingCopy ? right : left;
    if (const auto match=numberSound.match(event); match.hasMatch()) {
        static const QHash<QString, QString> spelling{
            {QStringLiteral("won"),QStringLiteral("one")}, {QStringLiteral("to"),QStringLiteral("two")},
            {QStringLiteral("too"),QStringLiteral("two")}, {QStringLiteral("for"),QStringLiteral("four")},
            {QStringLiteral("fore"),QStringLiteral("four")}, {QStringLiteral("ate"),QStringLiteral("eight")}};
        event.replace(match.capturedStart(1), match.capturedLength(1), spelling.value(match.captured(1)));
    }
    return left + QStringLiteral(" then ") + right;
}

std::optional<LocalIntent> RepairScopedIndependentSpelling(const LocalIntent &chosen,
                                                         const QString &independent) {
    if (independent.size()>256 || independent.contains(u'\n') || independent.contains(u'\r') ||
        independent.contains(QChar::LineSeparator) || independent.contains(QChar::ParagraphSeparator)) return {};
    auto heard=Normalize(independent);
    bool changed=false;
    const bool copy = chosen.action==A::OpenHistoryCopy && chosen.openedReplaySeek;
    if (copy || (chosen.action==A::Seek && chosen.replayEvent &&
                 chosen.replayFollowup==LocalReplayFollowup::PlayFromResolvedEvent)) {
        const auto repaired=ReplayPairWitness(heard,copy);
        if (repaired.isEmpty() || repaired==heard) return {};
        heard=repaired;
        changed=true;
    } else if (chosen.action==A::PassWindow && chosen.passWindow) {
        if (chosen.passWindow->capability && chosen.passWindow->capability->access==ModifierAccess::Writes) {
            // Only the verb after "passes that" is a write homophone. A
            // direction, right-side input, or an explicit read is not.
            static const QRegularExpression verb(QStringLiteral(
                R"(^(for (?:the )?passes that )right(?= (?:the )?(?:steering|brake|gas|acceleration) inputs?\b))"));
            const auto match=verb.match(heard);
            if (match.hasMatch()) {
                heard.replace(match.capturedEnd(1),5,QStringLiteral("write"));
                changed=true;
            }
        }
        // A named input channel, never a generic "break" or Stop command.
        if (chosen.passWindow->capability && chosen.passWindow->capability->channel==ModifierChannel::Brake) {
            static const QRegularExpression compact(QStringLiteral(
                R"(^(for (?:the |all )?)break(?=[ -](?:writing|reading) passes\b))"));
            if (const auto match=compact.match(heard); match.hasMatch()) {
                heard.replace(match.capturedEnd(1),5,QStringLiteral("brake"));
                changed=true;
            }
            static const QRegularExpression brake(QStringLiteral(
                R"(^(for (?:the |all )?passes (?:that|which) (?:write|modify|change|read)(?: to)? (?:the )?)break(?= inputs?\b))"));
            const auto match=brake.match(heard);
            if (match.hasMatch()) {
                heard.replace(match.capturedEnd(1),5,QStringLiteral("brake"));
                changed=true;
            }
        }
        if (chosen.passWindow->navigation!=LocalWindowNavigation::None) {
            static const QRegularExpression possessive(QStringLiteral(
                R"(\b((?:go|jump|seek) (?:to|at) )it['’]s (?=(?:start|end)$))"));
            const auto match=possessive.match(heard);
            if (match.hasMatch()) {
                heard.replace(match.capturedEnd(1),match.capturedEnd()-match.capturedEnd(1),QStringLiteral("its "));
                changed=true;
            }
        }
    } else if (chosen.action==A::CompareFirstPickup &&
               chosen.pickupReference==LocalPickupReference::LoadedComparisonCar) {
        // Only function-word pronunciation. Do not repair "previous"
        // into "preview", a different run role, or a changed checkpoint.
        static const QRegularExpression copula(QStringLiteral(
            R"(^(how (?:far|much) (?:ahead|behind) )his(?= (?:the )?selected (?:completed )?history (?:run|result|preview)\b))"));
        const auto lead=copula.match(heard);
        if (lead.hasMatch()) {
            heard.replace(lead.capturedEnd(1),3,QStringLiteral("is"));
            changed=true;
        }
        // The boundary in "the selected" can slide one phoneme.
        // This is a question about an explicit History/Comparison pair,
        // never permission to copy, edit or infer a missing subject.
        static const QRegularExpression selected(QStringLiteral(
            R"(^compare this elected (?=(?:completed )?history (?:run|result|preview)\b))"));
        if (selected.match(heard).hasMatch()) {
            heard.replace(8,12,QStringLiteral("the selected"));
            changed=true;
        }
        static const QRegularExpression ownership(QStringLiteral(
            R"(\b((?:history (?:run|result|preview)|comparison car) at )it(?:['’]s)?(?= first (?:checkpoint|check point|pick ?up)\b))"));
        const auto whose=ownership.match(heard);
        if (whose.hasMatch()) {
            heard.replace(whose.capturedEnd(1),whose.capturedEnd()-whose.capturedEnd(1),QStringLiteral("its"));
            changed=true;
        }
    }
    QString problem;
    return changed ? ParseTextAgain(heard,problem) : std::nullopt;
}

}  // namespace

const char *LocalActionId(A action) { return Describe(action).id; }
LocalEffect LocalActionEffect(A action) { return Describe(action).effect; }

QStringList LocalVoicePhrases() {
    QStringList phrases=language::CommandHints();
    for (const Spec &spec : kCommands)
        phrases.append(QString::fromLatin1(spec.phrases).split(u'|', Qt::SkipEmptyParts));
    phrases += {
        // Keep the comparison graph anchors narrow: generic checkpoint
        // alternatives measurably biased a previously working pass window.
        QStringLiteral("how far ahead was the selected history run at the first checkpoint compared with the loaded comparison car"),
        QStringLiteral("how far behind was the selected history result at the first checkpoint versus the comparison car"),
        QStringLiteral("compare the selected history run with the loaded comparison car at the first checkpoint"),
        QStringLiteral("the comparison car"), QStringLiteral("the loaded comparison car")
    };
    // Bounded language hints for one native create→seek dependency. The
    // independently decoded complete text must still agree on the result.
    for (const auto *open : {"open the selected history result in a new tab",
                             "open the selected completed history result in a new tab",
                             "open the selected saved result in a new tab",
                             "copy the selected history result to a new tab"}) {
        for (const auto *destination : {"go to its first checkpoint","jump to its first checkpoint",
                                        "go to its last checkpoint","go to its checkpoint",
                                        "go to its checkpoint one","go to its checkpoint two"})
            phrases.append(QStringLiteral("%1 then %2").arg(QLatin1String(open),QLatin1String(destination)));
    }
    phrases += {QStringLiteral("speed half"), QStringLiteral("set playback speed to one point five"),
                QStringLiteral("step back three ticks"), QStringLiteral("step forward two ticks"),
                QStringLiteral("go to the start"), QStringLiteral("go to start"), QStringLiteral("go to end"),
                QStringLiteral("go to finish"), QStringLiteral("go to tick ten"),
                QStringLiteral("go to checkpoint three"), QStringLiteral("next checkpoint"),
                QStringLiteral("go at checkpoint time"), QStringLiteral("go to the checkpoint pickup time"),
                QStringLiteral("put the race at the checkpoint time"),
                QStringLiteral("move to half a second before the next checkpoint"),
                QStringLiteral("go to when it picks up the checkpoint"),
                QStringLiteral("go to when the car picks up the checkpoint"),
                QStringLiteral("just before the last checkpoint"), QStringLiteral("just after the first checkpoint"),
                QStringLiteral("go to the last checkpoint"), QStringLiteral("go to the first checkpoint"),
                QStringLiteral("go to the second checkpoint"), QStringLiteral("go to the third checkpoint"),
                QStringLiteral("go to the fourth checkpoint"),
                QStringLiteral("go to one second before the next checkpoint"),
                QStringLiteral("go to the finish line"), QStringLiteral("just before the finish"),
                QStringLiteral("previous checkpoint"), QStringLiteral("switch to tab two"),
                // Existing seek, Play and competing Pause/Search
                // words still serve both routes. A small hint list avoids
                // perturbing unrelated pass and checkpoint phrases.
                QStringLiteral("then resume playback"), QStringLiteral("play from there"),
                QStringLiteral("set search end to five seconds"), QStringLiteral("set horizon to two seconds"),
                QStringLiteral("set the search end to zero point five seconds"),
                QStringLiteral("set the search end to half a second"),
                QStringLiteral("press left at one second"), QStringLiteral("release right at two seconds"),
                QStringLiteral("press up at zero"), QStringLiteral("release down at three"),
                QStringLiteral("zero one two three four five six seven eight nine ten"),
                QStringLiteral("do not"), QStringLiteral("don't"), QStringLiteral("cancel"),
                QStringLiteral("stop"), QStringLiteral("[unk]")};
    for (const char *verb : {"disable all", "enable all", "turn off all", "turn on all", "list", "show"}) {
        for (const char *channel : {"brake", "steering", "acceleration", "gas"}) {
            phrases.append(QStringLiteral("%1 passes that modify %2 inputs")
                                   .arg(QString::fromLatin1(verb), QString::fromLatin1(channel)));
            phrases.append(QStringLiteral("%1 passes that read %2 inputs")
                                   .arg(QString::fromLatin1(verb), QString::fromLatin1(channel)));
        }
    }
    phrases += {QStringLiteral("speed two"), QStringLiteral("please do not disable all passes"),
                QStringLiteral("don't disable all passes"), QStringLiteral("except brake inputs"),
                QStringLiteral("only read brake inputs"), QStringLiteral("no wait"), QStringLiteral("not now")};
    phrases += {QStringLiteral("explain adaptive escalation"), QStringLiteral("help with steering"),
                QStringLiteral("explain search end"), QStringLiteral("what is input insertion")};
    // Competing quantities belong in the short graph even when their
    // spelling is close to an existing hint (three vs thirty, etc.).
    for (const auto &n : SmallWords().mid(11) + TensWords()) {
        phrases.append(QStringLiteral("step back %1 ticks").arg(n));
        phrases.append(QStringLiteral("step forward %1 ticks").arg(n));
        phrases.append(QStringLiteral("go to tick %1").arg(n));
        phrases.append(QStringLiteral("press left at %1 seconds").arg(n));
        phrases.append(QStringLiteral("set search end to %1 seconds").arg(n));
    }
    // Add non-action acoustic competitors so literal “take N” isn't
    // forced onto a dangerous-lookalike command. The parser does NOT
    // make these phrases executable.
    for (const auto &n : SmallWords() + TensWords()) {
        phrases.append(QStringLiteral("go to take %1").arg(n));
    }
    phrases += {QStringLiteral("first one"), QStringLiteral("second one"), QStringLiteral("third one"),
                QStringLiteral("fourth one"), QStringLiteral("fifth one"), QStringLiteral("sixth one"),
                QStringLiteral("last one"), QStringLiteral("the first one"), QStringLiteral("the last one")};
    phrases += {QStringLiteral("one hundred"), QStringLiteral("one thousand"),
                QStringLiteral("thirty seconds"), QStringLiteral("thirteen milliseconds"),
                QStringLiteral("thirty milliseconds"), QStringLiteral("two seconds"),
                QStringLiteral("abort"), QStringLiteral("forget it"), QStringLiteral("hold on")};
    phrases += {
        QStringLiteral("set input modification window from half a second until the next checkpoint"),
        QStringLiteral("set the input modification window from half a second until it picks up the checkpoint"),
        QStringLiteral("make the input modifications from zero point five seconds to the checkpoint pickup time"),
        QStringLiteral("set enabled pass windows from five hundred milliseconds to the next checkpoint"),
        QStringLiteral("set enabled pass windows from thirty milliseconds to checkpoint one"),
        QStringLiteral("limit mutations from the start until the first checkpoint"),
        QStringLiteral("set pass windows from half a second until the finish"),
        QStringLiteral("change the pass window from five seconds to the last checkpoint"),
        QStringLiteral("all enabled pass windows"), QStringLiteral("the checkpoint pickup time"),
        QStringLiteral("until it picks up the checkpoint"), QStringLiteral("until the previous checkpoint"),
        QStringLiteral("until the first checkpoint"), QStringLiteral("until the next checkpoint"),
        QStringLiteral("do not set pass windows"), QStringLiteral("except the first pass"),
        QStringLiteral("for steering writing passes except the first matching one set the window from half a second before the next checkpoint to the checkpoint"),
        QStringLiteral("for passes that write brake inputs set the window from just before the last checkpoint to that checkpoint"),
        QStringLiteral("for steering writing passes"), QStringLiteral("for brake writing passes"),
        QStringLiteral("for steering reading passes"), QStringLiteral("for gas writing passes"),
        QStringLiteral("for passes that write steering inputs"), QStringLiteral("for passes that modify steering inputs"),
        QStringLiteral("for passes that read steering inputs"), QStringLiteral("except the first matching one"),
        QStringLiteral("except the first matching pass"), QStringLiteral("from half a second before"),
        QStringLiteral("just before the first checkpoint"), QStringLiteral("just before the last checkpoint"),
        QStringLiteral("to that checkpoint"), QStringLiteral("set the window from"),
        QStringLiteral("then go to the window end"), QStringLiteral("then go to the window start"),
        QStringLiteral("then jump there"), QStringLiteral("then go there"),
        // The small English vocabulary has "play" and "head" but no
        // "playhead"; one missing token otherwise discards the whole hint.
        QStringLiteral("then move the play head to the window start"),
        QStringLiteral("then move the play head to the window end"), QStringLiteral("go to the end of that window"),
        QStringLiteral("after that seek to its start"), QStringLiteral("then go to that checkpoint"),
        QStringLiteral("set pass windows from half a second until the next checkpoint then go to the window end"),
        QStringLiteral("for steering writing passes except the first matching one set the window from half a second before the next checkpoint to the checkpoint then jump there")
    };
    // One test utterance per parameterized registry command; free phrasing
    // is left to the later model.
    phrases += {QStringLiteral("set strategy to tree search"),
                QStringLiteral("set target to velocity"), QStringLiteral("delete all inputs after five seconds"),
                QStringLiteral("disable pass two"), QStringLiteral("enable pass one"), QStringLiteral("remove pass three"),
                QStringLiteral("move pass two to position one"), QStringLiteral("add a steering pass"),
                QStringLiteral("use four cpu workers"), QStringLiteral("show the base run"),
                QStringLiteral("restart the search every five minutes"),
                QStringLiteral("delete inputs between one and two seconds"),
                QStringLiteral("set strategy option build on best to off"),
                QStringLiteral("set pass one option window start to half a second"),
                QStringLiteral("set strategy option build on each new best to off"),
                QStringLiteral("add a random steering pass"), QStringLiteral("move pass three to position one"),
                QStringLiteral("save this setup as speed"), QStringLiteral("use the speed setup"),
                QStringLiteral("show the preview run"),
                QStringLiteral("shift inputs after two seconds by zero point one seconds"),
                QStringLiteral("shift inputs after one second by minus fifty milliseconds"),
                QStringLiteral("use the reference simulation"), QStringLiteral("use the optimized c p u simulation"),
                QStringLiteral("use the multi threaded c p u simulation"),
                QStringLiteral("set strategy to basic brute force"), QStringLiteral("rename this tab to speed test"),
                QStringLiteral("show the history panel"), QStringLiteral("show the passes panel"),
                QStringLiteral("show the telemetry panel"), QStringLiteral("close the history panel"),
                QStringLiteral("open tas one"), QStringLiteral("open tas two"), QStringLiteral("open tas three"),
                QStringLiteral("open tas two here"), QStringLiteral("show inputs from five to six seconds"),
                QStringLiteral("show inputs between one and two seconds"),
                QStringLiteral("open history search one"), QStringLiteral("open history search two"),
                QStringLiteral("select history result one"), QStringLiteral("select history result two"),
                QStringLiteral("export the best inputs"), QStringLiteral("export the best inputs as finish run"),
                QStringLiteral("save the best inputs as first try"),
                QStringLiteral("ping me at five thousand attempts"),
                QStringLiteral("notify me at one thousand attempts"),
                QStringLiteral("restart the search after one thousand attempts"),
                QStringLiteral("restart the search after two minutes without improvement"),
                // ("to three" here measurably competed with "to tree search".)
                QStringLiteral("disable passes one to two"), QStringLiteral("enable passes one to two"),
                QStringLiteral("turn off passes one to two"), QStringLiteral("turn on passes one to two"),
                QStringLiteral("delete the inputs at one point two seconds"),
                QStringLiteral("change the steer at one point two seconds to twenty thousand"),
                QStringLiteral("change the gas at two seconds to sixty five thousand"),
                QStringLiteral("turn on eco mode"), QStringLiteral("turn off eco mode"), QStringLiteral("show checkpoint numbers"),
                QStringLiteral("hide checkpoint numbers"), QStringLiteral("show ghost cars"), QStringLiteral("hide ghost cars"),
                QStringLiteral("show the race view"), QStringLiteral("hide the race view"),
                QStringLiteral("what can i say about passes"), QStringLiteral("what can i say about history"),
                QStringLiteral("what can i say about inputs"), QStringLiteral("describe pass one"),
                QStringLiteral("describe pass two"), QStringLiteral("rename the tas to speed test"),
                QStringLiteral("which passes are there"), QStringLiteral("which strategies are there"),
                QStringLiteral("duplicate pass one"), QStringLiteral("duplicate pass two"),
                QStringLiteral("reset pass one"), QStringLiteral("reset pass two"),
                QStringLiteral("go to the next input"), QStringLiteral("go to the previous input"),
                QStringLiteral("go to the first input"), QStringLiteral("go to the last input"),
                QStringLiteral("where are results saved")};
    // Keep a single anchor for the driving vocabulary, not a row for
    // each duration. The elapsed time must be independently witnessed.
    phrases.append(QStringLiteral("rewind two seconds"));
    // Small closed number ranges for the pass-number and worker commands.
    for (const auto &n : SmallWords().mid(1, 6)) {
        for (const char *verb : {"disable pass", "enable pass", "remove pass"})
            phrases.append(QStringLiteral("%1 %2").arg(QLatin1String(verb), n));
    }
    phrases += {QStringLiteral("search on the c p u only"), QStringLiteral("use the c p u only"),
                QStringLiteral("use only the c p u")};
    for (const char *n : {"one", "two", "four", "six", "eight", "twelve", "sixteen"})
    {
        phrases.append(QStringLiteral("use %1 c p u workers").arg(QLatin1String(n)));
        phrases.append(QStringLiteral("use %1 cpu workers").arg(QLatin1String(n)));
        phrases.append(QStringLiteral("use %1 workers").arg(QLatin1String(n)));
    }
    phrases += BrakeWriterExclusionSpeechHints();
    phrases.removeDuplicates();
    return phrases;
}

QStringList LocalPickupComparisonVoicePhrases() {
    // Closed role/event slots with actual opposing references also in the
    // graph. One spelling of "pick up" avoids splitting the same event's
    // word alignment between two homophonic spellings. No full request
    // template or source/id choice is taken from a candidate utterance.
    auto words=QStringLiteral(
        "how far ahead|how far behind|how much ahead|how much behind|how many|how long|what time|"
        "is the selected|was the selected|selected history run|selected completed history run|"
        "selected history result|selected completed history result|selected history preview|"
        "history previous|previous history run|last history result|current replay|current run|live result|the base run|"
        "compare the selected|compare against|compared with|compared to|versus a loaded|versus the loaded|versus the base run|"
        "with a loaded comparison car|with the loaded comparison car|a loaded comparison car|the loaded comparison car|the comparison car|"
        "at its first pick up|at its first checkpoint|at the first pick up|at the first checkpoint|"
        "at the second pick up|at the second checkpoint|at the previous checkpoint|at its last pick up|at the finish|"
        "do not|stop|no wait|no cancel|forget it|never mind|then start the search|no not that|instead|[unk]|"
        "selected completed history preview"
    ).split(u'|');
    for (const char *subject : {"history run","history result","history preview","comparison car"})
        for (const char *event : {"first pick up","first checkpoint","last checkpoint","second checkpoint",
                                  "second pick up","previous checkpoint","finish"})
            for (const char *owner : {"its","the"})
                words.append(QStringLiteral("%1 at %2 %3").arg(QLatin1String(subject),QLatin1String(owner),QLatin1String(event)));
    for (const char *op : {"compared to","compared with","against","versus","with"})
        for (const char *role : {"a loaded comparison car","the current run","the base run"})
            words.append(QStringLiteral("%1 %2").arg(QLatin1String(op),QLatin1String(role)));
    words.removeDuplicates();
    return words;
}

QStringList LocalOrderedReplayVoicePhrases() {
    // Separate grammar means a new checkpoint hint cannot bias the
    // main graph's pass settings, search or registry commands. Include
    // competing numbers, other subjects, stops, and corrections.
    auto words=QStringLiteral(
        "go to|go at|jump to|skip to|seek to|move to|take me to|put the race at|move the replay to|"
        "please go to|set the race to|"
        "open the selected|copy the selected|open selected|the selected completed result|"
        "selected completed history result|selected history result|selected saved result|the selected result|"
        "the current best|the current tab|the original tab|the previous tab|the selected tab|the new tab|"
        "in a new tab|to a new tab|in this tab|in that tab|in the new tab|the base run|the latest result|"
        "the checkpoint|its checkpoint|checkpoint time|checkpoint pick up time|first checkpoint|"
        "last checkpoint|next checkpoint|previous checkpoint|current checkpoint|checkpoint number|"
        "the first checkpoint|the second checkpoint|the third checkpoint|the fourth checkpoint|"
        "the next checkpoint|the last checkpoint|the previous checkpoint|"
        "its first checkpoint|its last checkpoint|the finish|the finish line|the start|the end|"
        "just before|just after|half a second before|half a second after|five hundred milliseconds|"
        "ten ticks before|one second before|zero point five seconds|it picks up|when it reaches|"
        "and then|then play|then resume|then pause|then stop|then go to|then move to|then jump to|then seek to|"
        "then start|resume playback|play the replay|play replay|start playback|from there|from that one|"
        "from that point|from that checkpoint|from a different one|here|"
        "no wait|do not|please do not|don't|stop|no|cancel|forget it|never mind|hold on|actually|instead|"
        "start the search|keep it|the original|or two|or three|or four|or five|or six|[unk]"
    ).split(u'|');
    // Give every number the same transitions into both supported
    // continuations and competitors. Keep literal "to" and "two": never
    // obtain a high score by taking the competing word out of the graph.
    const auto numbers=SmallWords()+TensWords();
    for (const auto &n : numbers) words.append(QStringLiteral("checkpoint ") + n);
    for (const auto &n : numbers)
        for (const char *tail : {"then play","then resume","and then","or","in the new tab","instead",
                                "then pause","then stop","then go","then move","then start","now"})
            words.append(QStringLiteral("checkpoint %1 %2").arg(n,QLatin1String(tail)));
    for (const auto &n : numbers) words.append(QStringLiteral("checkpoint number ") + n);
    for (const char *link : {"then","and then","now"})
        for (const char *action : {"play the replay","play from there","play from that checkpoint","resume from there",
                                   "resume playback","pause the replay","stop","start the search"})
            words.append(QStringLiteral("%1 %2").arg(QLatin1String(link),QLatin1String(action)));
    words.removeDuplicates();
    return words;
}

QStringList LocalScopedWindowVoicePhrases() {
    // All channels, both access roles, exclusions, competing destinations
    // and corrections remain alternatives. No full demonstration scripts.
    auto words=QStringLiteral(
        "for passes|for the passes|for the first pass|for the current pass|for the selected pass|for all passes|"
        "passes that|passes which|have to|write|right steering|write steering|modify steering|read steering|"
        "change steering|change brake|modify brake|read brake|write brake|change gas|modify gas|read gas|"
        "write gas|"
        "brake inputs|brake input|gas inputs|steering inputs|read only|steer inputs|acceleration inputs|"
        "accelerator inputs|"
        "except the first matching pass|except the first matching one|except the last matching pass|"
        "except the first enabled pass|except the last enabled pass|set the window|set windows|pass window|"
        "set their window|"
        "the whole run|from the start|from half a second|from five hundred milliseconds|from the end|"
        "one second before|"
        "just before|just after|before the next|after the next|first checkpoint|next checkpoint|"
        "previous checkpoint|"
        "last checkpoint|current checkpoint|checkpoint time|to that checkpoint|until that checkpoint|the finish|"
        "and then|then go|then jump|then move|then seek|go to its end|go to its start|to the window start|"
        "to the window end|go there|to the middle|the start|the end|later|pause|play|start the search|"
        "begin the search|"
        "instead|do not|not that one|cancel|don't|no wait|actually|stop|no|forget it|never mind|[unk]"
    ).split(u'|');
    for (const auto &number : SmallWords() + TensWords())
        words.append(QStringLiteral("checkpoint ") + number);
    for (const char *channel : {"steering","brake","gas","acceleration"})
        for (const char *access : {"writing","reading"})
            words.append(QStringLiteral("for %1 %2 passes").arg(QLatin1String(channel),QLatin1String(access)));
    words+=QStringLiteral(
        "then move the play head|move play head to|the window end|the window start|the window middle|the replay|"
        "the play time|the end of the window|the beginning of that window|the first enabled one|the first matching one|"
        "the last matching one|the last enabled one|the last checkpoint|the first checkpoint|to that checkpoint|"
        "the second checkpoint|the third checkpoint|the fourth checkpoint|"
        "before the last|before the first|after the last|after the first"
    ).split(u'|');
    return words;
}

bool CorroborateReplayPlayback(const QString &ordinary, const QString &focused, const QString &independent) {
    QString reason;
    const auto plan = ParseTextAgain(focused,reason);
    if (!plan || plan->action!=A::Seek || !plan->replayEvent ||
        plan->replayFollowup!=LocalReplayFollowup::PlayFromResolvedEvent ||
        !ConfirmShortVoiceIntent(*plan,independent)) return false;
    // A competing ordinary instruction, including a standalone seek, is
    // always a veto. Normalise only unparseable grammar-specific spellings;
    // neither the original number nor the continuation may be discarded.
    if (ParseTextAgain(ordinary,reason)) return ConfirmShortVoiceIntent(*plan,ordinary);
    // Never use two unparseable readings to back each other up.
    if (!ParseTextAgain(independent,reason)) return false;
    if (ConfirmShortVoiceIntent(*plan,ordinary)) return true;
    static const QRegularExpression plural(QStringLiteral(
        R"(\bcheckpoint numbers (?=[a-z]+ (?:and )?then ))"));
    auto corrected=ordinary;
    corrected.replace(plural,QStringLiteral("checkpoint number "));
    if (corrected!=ordinary && ConfirmShortVoiceIntent(*plan,corrected)) return true;
    const auto order=ReconcileSpokenReplayOrder(ordinary,independent);
    return order && ConfirmShortVoiceIntent(*plan,*order);
}

bool NeedsIndependentShortVoice(const LocalIntent &intent) {
    // Names resolved against a live list (strategy, target, pass type, setup,
    // run), option labels/values, pass moves, input shifts and new setup names are shown in the review
    // before anything changes, and the preview toggle is harmless; they need
    // no second decoder, whose free vocabulary misses those words.
    // A constrained decoder can drop a quantity altogether: a bare
    // "step back" or "the checkpoint" is not proof no qualifier was spoken.
    return intent.action == A::JumpBack || intent.action == A::Rewind || intent.action == A::ExportBest || intent.action == A::UndoExport ||
           intent.action == A::AttemptAlert || intent.action == A::RemoveAttemptAlert ||
           intent.action == A::HistorySelect ||
           intent.action == A::Step || intent.action == A::Seek || intent.action == A::Horizon ||
           intent.action == A::Speed || intent.action == A::AddInput || intent.action == A::JumpTab ||
           intent.action == A::PassWindow || intent.action == A::OpenHistoryCopy || intent.action == A::OpenFirstRun ||
           intent.action == A::BuildOnBest || intent.action == A::CompareFirstPickup ||
           intent.action == A::DeleteInputsAfter || intent.action == A::PassSetOne ||
           intent.action == A::PassRemove || intent.action == A::CpuWorkers ||
           intent.action == A::RestartEvery || intent.action == A::DeleteInputsBetween ||
           intent.action == A::Camera || intent.action == A::RestartAfterAttempts || intent.action == A::RestartOnStall;
}

std::optional<QString> ReconcileSpokenReplayOrder(const QString &restricted, const QString &independent) {
    // A literal replay end is not an "and". Only reparse one homophone
    // immediately before a heard "then", and require a real event seek on
    // its left plus the independently named exact same continuation.
    const auto heard=Normalize(restricted);
    static const QRegularExpression seam(QStringLiteral(R"(\bend then )"));
    const auto found=seam.match(heard);
    if (!found.hasMatch() || seam.match(heard,found.capturedEnd()).hasMatch()) return {};
    auto command=heard;
    command.replace(found.capturedStart(),3,QStringLiteral("and"));
    QString problem;
    const auto candidate=ReplayViewSequence(command,problem);
    const auto witness=ParseTextAgain(independent,problem);
    if (!candidate || !witness || !candidate->replayEvent ||
        witness->replayFollowup!=LocalReplayFollowup::PlayFromResolvedEvent ||
        witness->replayEvent!=candidate->replayEvent) return {};
    return command;
}

bool ConfirmShortVoiceIntent(const LocalIntent &chosen, const QString &independent) {
    QString problem;
    auto other = ParseTextAgain(independent, problem);
    // An actually parsed competing effect is not spelling noise. Only
    // repair an unreadable witness, not a different typed interpretation.
    if (!other) other=RepairScopedIndependentSpelling(chosen,independent);
    if (!other) other=RepairRegistryNumberWitness(chosen,independent);
    if (!other || chosen.action != other->action ||
        (chosen.action == A::Seek && chosen.argument != other->argument)) {
        const auto heard = Normalize(independent);
        // Observed free-model pronunciations of "ticks". They only
        // normalize as the final unit of the same complete Step, never
        // as a seconds/ms unit, plain number, or unrelated target.
        static const QRegularExpression stepTickSound(QStringLiteral(
            R"(^(step (?:back|backward|backwards|forward|forwards) [a-z0-9 -]{1,38}) (?:tex|tax|tics)$)"));
        if (chosen.action == A::Step) {
            const auto match = stepTickSound.match(heard);
            if (match.hasMatch()) other = ParseTextAgain(match.captured(1) + QStringLiteral(" ticks"), problem);
        }
        if (chosen.action == A::Horizon) {
            static const QRegularExpression endSound(QStringLiteral(R"(^set (?:the )?search and to (.+)$)"));
            const auto match = endSound.match(heard);
            if (match.hasMatch())
                other = ParseTextAgain(QStringLiteral("set search end to ") + match.captured(1), problem);
        }
        // An open recognizer may spell "tick N" as "take N". The chosen
        // parse must still explicitly say tick and agree on the count.
        if (chosen.action == A::Seek && chosen.argument.startsWith(QLatin1String("tick "))) {
            static const QRegularExpression tickSound(QStringLiteral(
                R"(^(go to|seek to|jump to) take ([a-z0-9 -]{1,38})$)"));
            const auto match = tickSound.match(heard);
            if (match.hasMatch()) other = ParseTextAgain(match.captured(1)+QStringLiteral(" tick ")+match.captured(2), problem);
        }
    }
    if (!other || chosen.action != other->action) return false;
    switch (chosen.action) {
    case A::Rewind:
    case A::Step: case A::JumpTab: case A::Horizon: case A::BuildOnBest:
        return chosen.integer == other->integer;
    case A::Speed:
        return std::abs(chosen.rate - other->rate) < 1e-10;
    case A::PassWindow:
        return chosen.passWindow && other->passWindow && *chosen.passWindow == *other->passWindow;
    case A::OpenHistoryCopy:
        return chosen.openedReplaySeek==other->openedReplaySeek;
    case A::OpenFirstRun: case A::JumpBack:
        return true;
    case A::SetStrategy: case A::SetTarget:
        return chosen.argument == other->argument;
    case A::DeleteInputsAfter: case A::PassRemove: case A::CpuWorkers:
        return chosen.integer == other->integer;
    case A::ExportBest: case A::UndoExport:
    case A::AttemptAlert: case A::RemoveAttemptAlert:
    case A::HistorySelect:
    case A::PassSetOne: case A::PassMove: case A::DeleteInputsBetween: case A::ShiftInputs:
        return chosen.integer == other->integer && chosen.argument == other->argument;
    case A::RestartEvery: case A::Camera: case A::PreviewAttempts: case A::RestartAfterAttempts: case A::RestartOnStall:
        return chosen.integer == other->integer;
    case A::SetOption:
        return chosen.integer == other->integer && chosen.argument == other->argument &&
               chosen.optionValue == other->optionValue;
    case A::SelectRun: case A::SetupUse: case A::SetupSave:
        return chosen.argument == other->argument;
    case A::PassAdd:
        return chosen.argument == other->argument;
    case A::CompareFirstPickup:
        return chosen.pickupReference==other->pickupReference;
    case A::Seek:
        if (chosen.replayFollowup != other->replayFollowup) return false;
        if (chosen.replayChoice || other->replayChoice) return chosen.replayChoice == other->replayChoice;
        return chosen.replayEvent || other->replayEvent ? chosen.replayEvent == other->replayEvent
                                                     : chosen.argument == other->argument;
    case A::AddInput: {
        const auto a = ParseInputScript(chosen.argument.toStdString());
        const auto b = ParseInputScript(other->argument.toStdString());
        if (!a || !b || a.commands.size() != b.commands.size()) return false;
        for (std::size_t i = 0; i < a.commands.size(); ++i) {
            const auto &x = a.commands[i], &y = b.commands[i];
            if (x.userTimeMs != y.userTimeMs || x.action != y.action ||
                x.value.kind != y.value.kind || x.value.switchState != y.value.switchState ||
                x.value.analog != y.value.analog) return false;
        }
        return true;
    }
    default:
        return false;
    }
}

// A viewer request in free word order, read by the one viewer value it names (a playback rate, the current time, the
// car's state, a run, a point of the replay) and written as that command's own phrase; empty when it names none,
// more than one, a negation, or anything outside the viewer.
QString LocalViewerCanonical(const QString &raw) {
    if (raw.contains(QLatin1String("..")) || raw.contains(QChar(0x2026))) return {};  // trailing off: not a whole request
    static const QRegularExpression purposeFirst(R"(^\s*(?:for (?:my|the|a|this|checking|the next|a quick)[^,;]{0,50}|(?:the|this) (?:replay|run) is for [^,;]{0,40})[,;]\s*)",
                                                 QRegularExpression::CaseInsensitiveOption);
    QString t = language::NormalizeSpoken(QString(raw).remove(purposeFirst)).toLower();
    t.replace(QRegularExpression(QStringLiteral(R"([“”"‘’'`]s\b)")), QStringLiteral(" s"));
    if (t.size() > 160 || t.contains(u'"') || t.contains(QChar(0x201c)) || t.contains(u'-')) return {};
    // A purpose does not change the request: "..., so i can inspect the landing", "for the next comparison, ...".
    static const QRegularExpression purposeAfter(R"([\s,;]*(?:so (?:that )?(?:i|we) (?:can|could|may)|so i can|to (?:check|compare|inspect|see|study|review|look at)|for (?:my|the|a|this|checking|the next|a quick) [a-z' ]{0,40}(?:check|review|comparison|inspection|speed)|for (?:viewing|watching|review))\b.*$)");
    static const QRegularExpression purposeBefore(R"(^(?:for (?:my|the|a|this|checking|the next|a quick)[^,;]{0,50}[,;]\s*|this (?:replay|run|pb run|pb replay) (?:has|needs)[^;]{0,60};\s*))");
    // Whose car: "for the base and comparison car side by side" is not this car's state (checked before a purpose goes).
    static const QRegularExpression runs(R"(\b(?:base|best|comparison|both|side by side)\b.*\bcar\b|\bcar\b.*\b(?:base|best|comparison|both|side by side)\b)");
    const bool otherCars = runs.match(t).hasMatch();
    // The car state of another run ("the car state of the base run") is not something the viewer shows: no reading.
    static const QRegularExpression carWords(R"(\b(?:state|stats|status|data|readout|telemetry|condition)\b)");
    if (otherCars && carWords.match(t).hasMatch()) return {};
    // A "purpose" naming runs says whose ("trajectory on for the base run and comparison car"): not a purpose.
    static const QRegularExpression namesRuns(R"(\b(?:base|best|comparison|both|together|each)\b)");
    for (const auto *purpose : {&purposeBefore, &purposeAfter})
        if (const auto m = purpose->match(t); m.hasMatch() && namesRuns.match(m.captured(0)).hasMatch()) return {};
    t.remove(purposeBefore);
    t.remove(purposeAfter);
    // Who is addressed and how (  "simply", "on the replay"): the rest is the request.
    static const QRegularExpression framing(R"(^(?:(?:simply|quickly|right|um|uh|okay|ok|so|then|on the replay|in the viewer|let us|let's|please|hey|yo|chat|stream|viewers|everyone|everybody|folks)[\s,]+)+)");
    static const QRegularExpression framingEnd(R"((?:[\s,.]+(?:now|cheers|ta|thanks|thank you|please|mate|buddy|bro|pal|dude|if you could|if that's alright|if that s alright|if that is alright|again|would you|uh|um))+[\s,.!?]*$)");
    QString bare = QString(t).remove(framing).remove(framingEnd).trimmed();
    // Faster / slower by no amount is never a rate ("a notch faster" is no "speed 2x").
    static const QRegularExpression relativeRx(R"(\b(?:faster|slower|quicker|speed (?:\w+ )?(?:up|down)|slow|raise|increase|decrease|lower|notch|tad|slightly)\b)");
    const bool relativeRate = relativeRx.match(t).hasMatch();
    // A rate is only read from a stated amount ("half", "2x", "normal speed"), not from "slow motion".
    static const QRegularExpression statedRate(R"(\d|\b(?:half|quarter|twice|double|normal|regular|real|full)\b)");
    if (bare != t.trimmed() && !bare.isEmpty()) {
        QString why;
        if (const auto framed = ParseTextAgain(bare, why);
            framed && QLatin1String(LocalActionId(framed->action)).startsWith(QLatin1String("viewer.")) &&
            !((relativeRate || !statedRate.match(bare).hasMatch()) && framed->action == LocalAction::Speed) &&
            framed->action != LocalAction::Step)  // a step asks how far when it is not said
            return bare;
    }
    t = bare;
    // A question about what it would do is not a request: "would it show the car at the checkpoint?".
    static const QRegularExpression askAbout(R"(^(?:would|will|does|did|is|are|can|could|should|might|may|shall|was|were)\s+(?!you\b|we\b|i\b|u\b)(?:the|a|it|this|that|they|he|she|there|playback|replay|car|my|our|its)\b|^(?:it|this|that|they|the car|playback|the replay)\s+(?:would|will|might|may|could|should)\b)");
    if (askAbout.match(t).hasMatch()) return {};
    static const QRegularExpression sendTo(R"(\bsend\s+(?=(?:the|this|our)\s+(?:playhead|replay|run|viewer|pb)\b|us\b))");
    t.replace(sendTo, QStringLiteral("take "));
    // Every word must belong to the request: the value's own words, viewing verbs and objects, politeness. Anything
    // else ("in tokyo", "every time i cough", "and email the clip", "after i finish", "maybe", "it will") leaves it to
    // the other readings.
    static const QSet<QString> allowed = [] {
        QSet<QString> out;
        for (const char *w : {"take","me","to","the","a","an","go","jump","skip","rewind","back","all","way","very","of","replay","run",
                              "playback","viewer","video","clip","please","could","you","can","would","i","want","need","like","d",
                              "see","show","watch","play","it","this","that","at","on","in","speed","times","time","mark","second",
                              "seconds","position","put","set","make","let","us","we","our","look","now","right","current","present",
                              "into","how","many","far","am","where","m","what","point","is","are","spot","moment","tick","know","tell",
                              "report","remind","give","display","car","vehicle","s","state","stats","status","data","readout",
                              "telemetry","condition","info","information","numbers","doing","live","for","switch","over","base",
                              "best","comparison","attempt","one","select","view","return","bring","load","open","swap","up","screen",
                              "start","beginning","finish","line","checkpoint","seek","scrub","move","x","just","so","ok","okay","uh",
                              "um","and","then","there","here","again","kindly","mind","with","normal","regular","real","full","slow",
                              "mo","motion","half","quarter","twice","as","fast","quick","bit","little","thanks","thank","ta",
                              "yeah","currently","shown","showing","which","has","have","got","get","be","being","my","your","its",
                              "whole","entire","from","onto","up","to","pick","picks","checkpoints","speeds","rate","pace","is","playhead","scrub",
                              "place","placed","positioned","land","sitting","marker","ideally","alright","quickly","simply",
                              "cheers","should","needed","visible","cp","pb","sat","sit","moving","scrubbing","taking","placing","putting",
                              "jumping","going","setting","needs","input","next","previous","advance","ahead","halt",
                              "driving","drive","session","begin","stop","slow","slower",
                              })
            out.insert(QString::fromLatin1(w));
        return out;
    }();
    // Words allowed since the other viewer commands joined (function words and those commands' own words). A
    // stated rate keeps the narrower word set it was built on.
    static const QSet<QString> broad = [] {
        QSet<QString> out;
        for (const char *w : {
                              // function words: they never carry a request of their own
                              "he","she","they","them","these","those","will","shall","must","do","does",
                              "did","done","ll","re","ve","wanna","gotta","gonna","hey","yo","oh","er","hmm","well",
                              "actually","really","also","too","around",
                              "assistant","computer","pls","plz","by","about","some","bit","real","quickly",
                              "go","ahead","lets","pretty","straight","directly","immediately","instantly","fine","cool",
                              "great","good","nice","sure","yes","alright","right","sorry","excuse","hi","hello",
                              // the other viewer commands' own words
                              "camera","cam","far","distant","wide","near","nearer","closer","trajectory","trail","path",
                              "racing","driven","enable","disable","hide","remove","off","visible","invisible","turn",
                              "without","rid","resume","unpause","continue","playing","freeze","hold","faster","quicker",
                              "down","pause","paused","toggle","line","slightly","tad","notch","touch","raise",
                              "increase","decrease","lower","roll"})
            out.insert(QString::fromLatin1(w));
        return out;
    }();
    static const QRegularExpression wordRx(R"([a-z]+)");
    const auto known = [&](const QString &w) { return allowed.contains(w) || broad.contains(w); };
    // A word one edit away from exactly one word of the request ("chekpoint", "driveing", "camra") is that word.
    const auto withinOne = [](const QString &a, const QString &b) {
        if (qAbs(a.size() - b.size()) > 1 || a == b) return false;
        int i = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
        if (a.size() == b.size())
            return a.mid(i + 1) == b.mid(i + 1) ||
                   (i + 1 < a.size() && a[i] == b[i + 1] && a[i + 1] == b[i] && a.mid(i + 2) == b.mid(i + 2));
        return a.size() > b.size() ? a.mid(i + 1) == b.mid(i) : a.mid(i) == b.mid(i + 1);
    };
    {
        QString corrected;
        int from = 0;
        for (auto it = wordRx.globalMatch(t); it.hasNext();) {
            const auto m = it.next();
            const QString w = m.captured(0);
            corrected += t.mid(from, m.capturedStart() - from);
            from = m.capturedEnd();
            if (known(w)) { corrected += w; continue; }
            if (w.size() < 5) return {};
            // A negative or an inability is never a slip ("unable" is no "enable", "cannot" no command).
            static const QRegularExpression negative(R"(^(?:un|dis|non|in|im|cannot|cant|never|nothing|nobody|refuse|stop)\w*)");
            if (negative.match(w).hasMatch()) return {};
            QString only;
            int found = 0;
            // Only toward the request's own content words, never a function word ("world" is no "would").
            static const QSet<QString> content = {"checkpoint", "driving", "camera", "trajectory", "state", "telemetry",
                "replay", "playback", "playhead", "seconds", "second", "finish", "beginning", "comparison", "faster",
                "slower", "resume", "pause", "speed", "input", "previous", "start", "status", "stats", "position",
                "rewind", "select", "switch", "display", "marker", "quarter", "normal", "regular", "viewer", "vehicle",
                "readout", "current", "advance", "scrub", "distant", "nearer", "closer"};  // no polarity word: said, not guessed
            for (const QString &k : content)
                if (w[0] == k[0] && withinOne(w, k)) { only = k; ++found; }  // a slip keeps the first letter
            if (found != 1) return {};
            corrected += only;
        }
        t = corrected + t.mid(from);
    }
    if (t.split(u' ', Qt::SkipEmptyParts).size() > 16) return {};
    static const QRegularExpression number(R"(\d+(?:\.\d+)?)");
    int numbers = 0;
    for (auto it = number.globalMatch(t); it.hasNext(); it.next()) ++numbers;
    // Taking something away: only the trajectory can be hidden here ("hide the car stats" is no "show car state").
    static const QRegularExpression offWords(R"(\b(?:off|hide|disable|remove|rid|without|invisible)\b)");
    static const QRegularExpression onWords(R"(\b(?:on|show|display|enable|visible|see)\b)");
    static const QRegularExpression trajectory(R"(\b(?:trajectory|trail|racing line|driven path|car path)\b)");
    const bool off = offWords.match(t).hasMatch();
    static const QRegularExpression whose(R"(\b(?:base|best|comparison|both|together|each|all)\b)");
    if (trajectory.match(t).hasMatch() && (numbers != 0 || whose.match(t).hasMatch())) return {};
    if (trajectory.match(t).hasMatch()) {
        const bool on = onWords.match(t).hasMatch();
        if (on != off) return off ? QStringLiteral("trajectory off") : QStringLiteral("trajectory on");
        return {};
    }
    if (off) return {};
    static const QRegularExpression distanceWord(R"(\b(?:far|distant|wide|near|nearer|closer)\b)");
    static const QRegularExpression cameraWord(R"(\b(?:camera|cam)\b)");
    if (distanceWord.match(t).hasMatch() && !cameraWord.match(t).hasMatch()) return {};  // "move checkpoint 4 closer"
    // A playback rate: "play it back at 0.5x speed", "stick it on 2.5x", "back to normal speed".
    static const QRegularExpression rate(R"((?:^|\s)(\d+(?:\.\d+)?)\s*x(?:\s+speed)?\b)");
    static const QRegularExpression normal(R"(\b(?:normal|regular|real|full)\s+(?:speed|time|pace)\b)");
    // "twice as slow": half the rate.
    static const QRegularExpression twiceSlow(R"(^(?:make|play|set)\s+(?:it|the replay|playback|the playback)\s+twice as slow$)");
    if (twiceSlow.match(t).hasMatch()) return QStringLiteral("speed 0.5x");
    if (relativeRate) {
        static const QRegularExpression up(R"(\b(?:faster|quicker|speed (?:\w+ )?up|raise|increase)\b)");
        static const QRegularExpression down(R"(\b(?:slower|speed (?:\w+ )?down|slow (?:\w+ )?down|decrease|lower)\b)");
        static const QRegularExpression amount(R"(\b(?:twice|half|quarter|normal|times|x|double)\b|\d)");
        const bool u = up.match(t).hasMatch(), d = down.match(t).hasMatch();
        if (u != d && !amount.match(t).hasMatch()) return u ? QStringLiteral("faster") : QStringLiteral("slower");
        return {};
    }
    bool usesBroad = false;
    for (auto it = wordRx.globalMatch(t); it.hasNext();)
        if (!allowed.contains(it.next().captured(0))) usesBroad = true;
    if (usesBroad && (rate.match(t).hasMatch() || normal.match(t).hasMatch())) return {};
    if (const auto m = rate.match(t); m.hasMatch() && numbers == 1) return QStringLiteral("speed %1x").arg(m.captured(1));
    static const QRegularExpression factor(QLatin1String(R"(\b(?:half|quarter|twice|double)\b)"));
    if (normal.match(t).hasMatch() && numbers == 0 && !factor.match(t).hasMatch())
        return QStringLiteral("speed 1x");
    // The current time or place: "how many seconds into the run am i", "the current playback position".
    static const QRegularExpression clock(R"(\b(?:(?:current|present)\s+(?:replay\s+|playback\s+|run\s+)?(?:time|position|point|spot|moment|tick)|how (?:many seconds|far) into (?:the |this )?(?:run|replay)|where(?: m| am) i(?: at)?(?: in (?:the |this )?(?:replay|run|playback))?$|what (?:point|time) (?:am i|are we)|where the viewer is|what time the viewer|(?:spot|position|place) in the (?:playback|replay|run))\b)");
    if (clock.match(t).hasMatch() && numbers == 0) return QStringLiteral("where am i");
    // The car's state: "car stats", "the vehicle state", "the readout for the car", "how the car is doing".
    static const QRegularExpression car(R"(\b(?:car|vehicle)(?:\s+s)?\s+(?:current\s+|live\s+)?(?:state|stats|status|data|readout|telemetry|condition|info|information|numbers)\b|\b(?:state|stats|readout|telemetry|data)\s+(?:of|for)\s+the\s+(?:car|vehicle)\b|\bhow the car(?:\s+s|\s+is)? doing\b)");
    if (car.match(t).hasMatch() && numbers == 0 && !otherCars) return QStringLiteral("show car state");
    // A run: "switch the viewer to the base run", "put the base run up", "let me see the comparison run".
    static const QRegularExpression run(R"(\b(?:the\s+)?(?<!current\s)(base|best|comparison)\s+(?:run|attempt|one)\b)");
    static const QRegularExpression see(R"(\b(?:switch|put|show|display|look|see|select|watch|view|return|bring|load|open|swap)\b)");
    if (const auto m = run.match(t); m.hasMatch() && see.match(t).hasMatch() && numbers == 0)
        return QStringLiteral("show the %1 run").arg(m.captured(1));
    // A point of the replay with a motion or show verb: "take me to the 3 second mark", "rewind all the way to the
    // start", "show me checkpoint 3".
    static const QRegularExpression line(R"(\bline\b)");  // only the racing line is a viewer object
    if (line.match(t).hasMatch()) return {};
    // The camera: "switch to the far cam", "closer camera please".
    static const QRegularExpression camera(R"(\b(?:camera|cam)\b)");
    static const QRegularExpression far(R"(\b(?:far|distant|wide)\b)");
    static const QRegularExpression near(R"(\b(?:near|nearer|closer)\b)");
    if (camera.match(t).hasMatch() && numbers == 0) {
        const bool f = far.match(t).hasMatch(), n = near.match(t).hasMatch();
        if (f != n) return f ? QStringLiteral("far camera") : QStringLiteral("near camera");
        return {};
    }
    // Playing and pausing the replay itself, nothing else named: "could you just resume the replay for me".
    static const QRegularExpression other(R"(\b(?:speed|slow|slower|fast|faster|quicker|half|quarter|twice|normal|back|run|checkpoint|cp|start|beginning|finish|from|car|input|driving|drive|mark|seconds?|position|time|where)\b)");
    static const QRegularExpression play(R"(\b(?:play|resume|unpause|continue playing|continue the (?:replay|playback|video))\b)");
    static const QRegularExpression pause(R"(\b(?:pause|freeze|hold)\b|\bstop\s+(?:the\s+|this\s+)?(?:replay|playback|video)\b)");
    if (numbers == 0 && !other.match(t).hasMatch()) {
        const bool pl = play.match(t).hasMatch(), pa = pause.match(t).hasMatch();
        if (pl != pa) return pl ? QStringLiteral("play") : QStringLiteral("pause");
    }
    // Faster / slower, no amount: "speed it up a bit", "slow things down".
    static const QRegularExpression faster(R"(\b(?:faster|quicker|speed (?:it |things |this |playback |the replay )?up)\b)");
    static const QRegularExpression slower(R"(\b(?:slower|slow (?:it |things |this |playback |the replay )?down)\b)");
    static const QRegularExpression amount(R"(\b(?:twice|half|quarter|normal|times|x)\b)");
    if (numbers == 0 && !amount.match(t).hasMatch()) {
        const bool fa = faster.match(t).hasMatch(), sl = slower.match(t).hasMatch();
        if (fa != sl) return fa ? QStringLiteral("faster") : QStringLiteral("slower");
    }
    // The next / previous input: "take the playhead to the next input", "advance to the next input".
    static const QRegularExpression input(R"(\b(?:the\s+)?(next|previous)\s+input\b)");
    static const QRegularExpression toInput(R"(\b(?:take|go|jump|skip|move|advance|bring|put|set|seek|scrub)\b)");
    if (const auto m = input.match(t); m.hasMatch() && numbers == 0 && toInput.match(t).hasMatch())
        return QStringLiteral("go to the %1 input").arg(m.captured(1));
    // Driving: "halt the driving session", "begin driving".
    static const QRegularExpression driveStop(R"(^(?:stop|halt|end)\s+(?:the\s+)?(?:driving|drive)(?:\s+session)?$)");
    static const QRegularExpression driveStart(R"(^(?:start|begin)\s+(?:the\s+)?(?:driving|drive)(?:\s+session)?$)");
    if (driveStop.match(t).hasMatch()) return QStringLiteral("stop driving");
    if (driveStart.match(t).hasMatch()) return QStringLiteral("start driving");
    // A move back by an amount: "move back two seconds from here" (rewind).
    static const QRegularExpression backBy(R"(^(?:move|go|jump|skip|roll|take (?:us|me|it))\s+back\s+(\d+(?:\.\d+)?)\s*(?:seconds?|s)(?:\s+from here)?$)");
    if (const auto m = backBy.match(t); m.hasMatch() && numbers == 1) return QStringLiteral("rewind %1 seconds").arg(m.captured(1));
    // The checkpoint time, with or without a verb: "cp time, scrub there", "the replay, at checkpoint time, if you could".
    static const QRegularExpression checkpointTime(R"((?<!next |previous |last |first )\b(?:checkpoint|cp)\s+(?:time|marker|scrub)\b|\bits (?:cp|checkpoint)(?: time| marker)?\b)");
    if (checkpointTime.match(t).hasMatch() && numbers == 0) return QStringLiteral("go at checkpoint time");
    static const QRegularExpression move(R"(\b(?:take|go|jump|skip|move|position|put|back|see|show|seek|bring|set|scrub)\b)");
    static const QRegularExpression rewind(R"(\brewind\b)");  // the rewind command has its own reading
    if (!move.match(t).hasMatch() || rewind.match(t).hasMatch()) return {};
    static const QRegularExpression secondsAt(R"(\b(\d+(?:\.\d+)?)\s*(?:seconds?|s)(?:\s+mark)?\b)");
    static const QRegularExpression checkpoint(R"(\bcheckpoint\s+(\d+)\b)");
    static const QRegularExpression start(R"(\bthe\s+(?:very\s+)?(?:start|beginning)\b|\bstart of (?:the\s+)?(?:replay|run)\b)");
    static const QRegularExpression finish(R"(\bfinish(?: line)?\b)");
    int kinds = 0;
    QString target;
    // "move back 3 seconds", "2 seconds earlier": a move by an amount (rewind / step), not a place.
    static const QRegularExpression relative(R"(\b(?:back|backwards|earlier|forward|forwards|ahead|further|later|by|ago)\b)");
    if (const auto m = secondsAt.match(t); m.hasMatch() && numbers == 1 && !relative.match(t).hasMatch()) { ++kinds; target = QStringLiteral("go to %1 seconds").arg(m.captured(1)); }
    if (const auto m = checkpoint.match(t); m.hasMatch() && numbers == 1) { ++kinds; target = QStringLiteral("go to checkpoint %1").arg(m.captured(1)); }
    if (start.match(t).hasMatch() && numbers == 0) { ++kinds; target = QStringLiteral("go to 0 seconds"); }
    if (finish.match(t).hasMatch() && numbers == 0) { ++kinds; target = QStringLiteral("go to the finish"); }
    return kinds == 1 ? target : QString();
}

QStringList LocalCommandsStartingWith(const QString &word) {
    const QString w = word.trimmed().toLower();
    QStringList out;
    if (w.isEmpty() || w.contains(u' ')) return out;
    for (const Spec &spec : kCommands) {
        QStringList phrases = QString::fromLatin1(spec.phrases).split(u'|', Qt::SkipEmptyParts);
        phrases << QString::fromLatin1(spec.example);
        QString starts;
        for (QString p : phrases) {
            p = p.toLower().trimmed();
            while (p.endsWith(u'?') || p.endsWith(u'.') || p.endsWith(u'!')) p.chop(1);
            if (p == w) return {};  // a command's own phrase
            if (starts.isEmpty() && p.startsWith(w + u' ')) starts = p;
        }
        if (!starts.isEmpty()) out << starts;
    }
    return out;
}

QStringList LocalExamples(const QString &prefix, int limit) {
    const QString query = Normalize(prefix.left(256));
    QStringList out;
    for (const Spec &spec : kCommands) {
        if (out.size() >= limit) break;
        if (query.isEmpty() || QLatin1String(spec.example).contains(query, Qt::CaseInsensitive) ||
            QLatin1String(spec.phrases).contains(query) || QLatin1String(spec.id).contains(query)) {
            out.append(QString::fromLatin1(spec.example));
        }
    }
    return out;
}

namespace {
// A seek target must be one whole place the viewer's own Go to reads. Try it
// on a long synthetic race with every checkpoint and a finish, so only the
// wording decides: leftover words ("tab three and tell me ...") never reach
// the viewer as a partly understood request.
bool IsWholeGoToTarget(const QString &target) {
    static const viewer::GoToContext everywhere = [] {
        viewer::GoToContext context;
        context.durationMs = 24LL * 3600 * 1000;
        context.currentMs = context.durationMs / 2;
        for (int i = 1; i <= 9999; ++i)
            context.marks.push_back({context.currentMs - 10000 + i, i, false});
        context.marks.push_back({context.durationMs - 10, 0, true});
        return context;
    }();
    return viewer::ResolveGoTo(target, everywhere).timeMs.has_value();
}
}  // namespace

namespace {
// A spoken name followed by a retraction ("... no wait") is not a name.
bool EndsRetracted(const QString &name) {
    for (const char *tail : {" no wait", " cancel", " no cancel", " never mind", " forget it", " wait no"})
        if (name.endsWith(QLatin1String(tail))) return true;
    return false;
}
}  // namespace

static const QString kNoLocalMatch = QStringLiteral("No match. Type help or choose an example below.");
static std::optional<LocalIntent> ParseLegacyIntent(const QString &raw, QString &problem) {
    problem.clear();
    if (raw.size() > 256 || raw.contains(u'\n') || raw.contains(u'\r') ||
        raw.contains(QChar::Null) || raw.contains(QChar::LineSeparator) ||
        raw.contains(QChar::ParagraphSeparator)) {
        problem = kOneShortCommand;
        return {};
    }
    QString normalized = Normalize(raw);
    static const QRegularExpression finishThing(QStringLiteral(
        R"(^(?:finish (?:thing|time)|(?:(?:set|switch|change) (?:the )?(?:search )?target to|use|select|choose) (?:the )?finish thing(?: target)?)$)"));
    if (finishThing.match(normalized).hasMatch()) return LocalIntent{A::SetTarget,QStringLiteral("finish time")};

    if (normalized == QStringLiteral("show the active strategy’s settings"))
        normalized = QStringLiteral("show the active strategy's settings");
    if (normalized == QStringLiteral("what is the current search’s best result"))
        normalized = QStringLiteral("what is the current search's best result");
    if (normalized.startsWith(QLatin1String("export the best ")) ||
        normalized.startsWith(QLatin1String("export best ")) ||
        normalized.startsWith(QLatin1String("save the best inputs")) ||
        normalized.startsWith(QLatin1String("save best inputs"))) {
        static const QRegularExpression request(QStringLiteral(
                R"(^(?:export|save) (?:the )?best inputs(?: as ([a-z0-9]+(?: [a-z0-9]+){0,4}))?$)"));
        static const QRegularExpression reserved(QStringLiteral(
                R"(\b(?:and|then|wait|stop|no|cancel|instead|actually|never|mind|forget|or|overwrite|to|into|from|under|dot|slash|backslash|folder|directory|path)\b)"));
        const auto match = request.match(normalized);
        const auto label = match.captured(1);
        // "as a CSV spreadsheet", "as a ghost car": a kind or a format, not a name.
        static const QRegularExpression kind(QStringLiteral(R"(^(?:a|an)\s|\b(?:file|files|spreadsheet|csv|xml|json|pdf|zip|txt|png|jpe?g|mp4|gif|format|ghost|replay file)\b)"));
        if (!match.hasMatch() || label.size() > 32 || EndsRetracted(label) || reserved.match(label).hasMatch() || kind.match(label).hasMatch()) {
            problem = kLabelsNotPaths;
            return {};
        }
        return LocalIntent{A::ExportBest, label};
    }
    if (auto compare=CheckpointComparison(normalized)) return compare;
    if (auto sequence=OpenReplaySequence(normalized)) return sequence;
    if (auto sequence=ReplayViewSequence(normalized,problem)) return sequence;
    if (!problem.isEmpty()) return {};
    if (auto replay = ReplayEventIntent(normalized,true)) return replay;
    static const QStringList choices{QStringLiteral("last"), QStringLiteral("first"), QStringLiteral("second"),
        QStringLiteral("third"), QStringLiteral("fourth"), QStringLiteral("fifth"), QStringLiteral("sixth")};
    static const QRegularExpression choiceWord(QStringLiteral(
        R"(^(?:the )?(last|first|second|third|fourth|fifth|sixth)(?: one| pickup| option)?$)"));
    if (const auto option = choiceWord.match(normalized); option.hasMatch()) {
        LocalIntent answer{A::Seek, QString()};
        answer.replayChoice = static_cast<int>(choices.indexOf(option.captured(1)));
        return answer;
    }
    if (const Spec *match = ExactStandalonePhrase(normalized)) {
        const Spec &spec = *match;
        LocalIntent intent{spec.action, {}};
        if (spec.action == A::Step)
            intent.integer = normalized == QLatin1String("step back") || normalized == QLatin1String("previous tick") ? -1 : 1;
        if (spec.action == A::CueMode)
            intent.integer = normalized.contains(QLatin1String("still")) ? 1 : normalized.contains(QLatin1String("cues")) ? 2 : 0;
        if (spec.action == A::OptionsList)
            intent.argument = normalized.contains(QLatin1String("target")) ? QStringLiteral("target")
                            : normalized.contains(QLatin1String("pass")) ? QStringLiteral("pass") : QStringLiteral("strategy");
        if (spec.action == A::Trajectory) intent.integer = normalized.endsWith(QLatin1String(" on")) ? 1 : 0;
        if (spec.action == A::Whiteboard)
            intent.integer = normalized.startsWith(QLatin1String("start")) || normalized.startsWith(QLatin1String("open")) ? 1 : 0;
        if (spec.action == A::DrawingsVisible) intent.integer = normalized.startsWith(QLatin1String("show")) ? 1 : 0;
        if (spec.action == A::TimeUnit)
            intent.argument = normalized.contains(QLatin1String("milli")) ? QStringLiteral("ms")
                            : normalized.contains(QLatin1String("clock")) || normalized.contains(QLatin1String("minutes"))
                            ? QStringLiteral("clock") : QStringLiteral("seconds");
        if (spec.action == A::HideAllPanels) intent.integer = normalized.startsWith(QLatin1String("hide")) ? 1 : 0;
        if (spec.action == A::RandomizeSeeds)
            intent.integer = normalized.contains(QLatin1String("turn off")) || normalized.contains(QLatin1String("same")) ||
                             normalized.contains(QLatin1String("fixed")) ? 0 : 1;
        if (spec.action == A::ImprovementSound)
            intent.argument = normalized.contains(QLatin1String("first")) ? QStringLiteral("first")
                    : normalized.contains(QLatin1String("turn off")) || normalized.startsWith(QLatin1String("no "))
                    ? QStringLiteral("off") : QStringLiteral("every");
        if (spec.action == A::Camera)
            intent.integer = normalized.contains(QLatin1String("far")) ? 1 : normalized.contains(QLatin1String("near")) ? 2 : 3;
        if (spec.action == A::PreviewAttempts)
            intent.integer = normalized.startsWith(QLatin1String("turn off")) || normalized.startsWith(QLatin1String("stop")) ? 0 : 1;
        if (spec.action == A::BuildOnBest)
            intent.integer = normalized.startsWith(QLatin1String("turn on ")) ||
                             normalized.startsWith(QLatin1String("enable ")) ? 1 : 0;
        return intent;
    }
    static const QRegularExpression about(QStringLiteral(R"(^what can i (?:say|do) (?:about|with|for) (?:the )?([a-z ]{2,30})$)"));
    if (const auto match = about.match(normalized); match.hasMatch())
        return LocalIntent{A::ExamplesAbout, match.captured(1).trimmed()};
    for (const char *intro : {"explain ", "what is ", "what are ", "how do i ", "how to ", "help with ", "help "}) {
        if (!normalized.startsWith(QLatin1String(intro))) continue;
        const QString query = normalized.mid(QLatin1String(intro).size()).trimmed();
        // "help with steering and start the search": the topic must not
        // hide a second command that would be silently dropped.
        static const QRegularExpression joint(QStringLiteral(R"( (?:and then|and|then) )"));
        // The last rest first: each one then finds the rests inside it already parsed. From the first one on, every
        // question would open the parse of the next inside its own, one level of the module's 64 KiB stack for each.
        QList<qsizetype> rests;
        for (auto it = joint.globalMatch(query); it.hasNext();) rests.prepend(it.next().capturedEnd());
        for (const auto at : rests) {
            QString ignored;
            const auto rest = ParseTextAgain(query.mid(at), ignored);
            if (rest && rest->action != A::Explain) {
                problem = kAskOneThing;
                return {};
            }
        }
        // "what are some pass commands": the commands about a topic.
        static const QRegularExpression commandsAbout(QStringLiteral(R"(^(?:some|the|all|any|all the)?\s*([a-z ]{2,30}?) (?:commands|voice commands|phrases)$)"));
        if (const auto m = commandsAbout.match(query); m.hasMatch() && !m.captured(1).trimmed().isEmpty()) {
            // A noun before "commands" is singular ("pass commands"); topics are plural ("about passes").
            QString topic = m.captured(1).trimmed();
            if (!topic.contains(u' ') && (!topic.endsWith(u's') || topic.endsWith(QLatin1String("ss"))))
                topic += (topic.endsWith(u's') || topic.endsWith(u'x') || topic.endsWith(QLatin1String("ch")) || topic.endsWith(QLatin1String("sh"))) ? QStringLiteral("es") : QStringLiteral("s");
            return LocalIntent{A::ExamplesAbout, topic};
        }
        if (query.size() >= 2) return LocalIntent{A::Explain, query};
    }
    if (auto window = PassWindowIntent(normalized, problem)) return window;
    if (!problem.isEmpty()) return {};
    if (const auto subset=ParseBrakeWriterExclusion(normalized))
        return LocalIntent{A::PassDisable, QStringLiteral("brake"), static_cast<int>(*subset)};
    const QString text = (normalized.contains(QLatin1String("point ")) ||
                          normalized.endsWith(QLatin1String(" second")) ||
                          normalized.endsWith(QLatin1String(" seconds")) ||
                          normalized.endsWith(QLatin1String(" milliseconds")) ||
                          normalized.endsWith(QLatin1String(" millisecond")) ||
                          normalized.contains(QLatin1String(" at ")) ||
                          normalized.contains(QLatin1String("inputs after ")) ||
                          normalized.startsWith(QLatin1String("restart ")) ||
                          normalized.startsWith(QLatin1String("ping me ")) ||
                          normalized.startsWith(QLatin1String("notify me ")) ||
                          normalized.contains(QLatin1String("inputs after ")) ||
                          normalized.startsWith(QLatin1String("change the ")) || normalized.startsWith(QLatin1String("set the steer")))
            ? SpokenArguments(normalized) : normalized;
    static const QRegularExpression passes(QStringLiteral(
            R"(^(disable|enable|turn off|turn on|list|show|which) (all )?(?:modifier )?passes (?:that |which )?(modify|write|write to|change|read) (?:the )?(brake|steering|acceleration|accelerate|gas) inputs?$)"));
    if (const auto match = passes.match(text); match.hasMatch()) {
        const auto verb = match.captured(1);
        const auto channel = match.captured(4);
        const A action = verb == QLatin1String("disable") || verb == QLatin1String("turn off") ? A::PassDisable
                : verb == QLatin1String("enable") || verb == QLatin1String("turn on") ? A::PassEnable : A::PassList;
        if (action != A::PassList && match.captured(2).isEmpty()) {
            problem = kAskAllPasses;
            return {};
        }
        LocalIntent intent{action, channel};
        intent.predicate.access = match.captured(3) == QLatin1String("read")
                ? ModifierAccess::Reads : ModifierAccess::Writes;
        intent.predicate.channel = channel == QLatin1String("brake") ? ModifierChannel::Brake
                : channel == QLatin1String("steering") ? ModifierChannel::Steering
                : channel == QLatin1String("gas") ? ModifierChannel::Gas : ModifierChannel::Accelerate;
        return intent;
    }
    // Option names are resolved against the live tab's own lists at dispatch.
    static const QRegularExpression option(QStringLiteral(
            R"(^(?:set|change|switch) (?:the )?(?:search )?(strategy|algorithm|target) to ([a-z0-9][a-z0-9 ()+/-]{1,59})$)"));
    if (const auto match = option.match(normalized); match.hasMatch())
    {
        if (EndsRetracted(match.captured(2))) { problem = kCancelled; return {}; }
        return LocalIntent{match.captured(1) == QLatin1String("target") ? A::SetTarget : A::SetStrategy,
                           match.captured(2).trimmed()};
    }
    // Passes by their number in the Passes list (1 = first). Numbers are
    // checked against the live list at dispatch.
    const auto ordinal = [](const QString &spoken) {
        const auto n = SpokenNumber(spoken);
        static const QRegularExpression small(QStringLiteral(R"(^[1-9][0-9]{0,2}$)"));
        return small.match(n).hasMatch() ? n.toInt() : 0;
    };
    // One registered option of the strategy, the target or pass N. The field
    // and its value kind are resolved against the live setup at dispatch.
    static const QRegularExpression setOption(QStringLiteral(
            R"(^set (?:the )?(strategy|target|pass ([a-z0-9 -]{1,24}?)) option (.{1,40}?) to (.{1,30})$)"));
    if (const auto match = setOption.match(normalized); match.hasMatch()) {
        int owner = match.captured(1) == QLatin1String("strategy") ? 0 : match.captured(1) == QLatin1String("target") ? -1 : 0;
        if (match.captured(1).startsWith(QLatin1String("pass"))) {
            owner = ordinal(match.captured(2));
            if (!owner) {
                problem = QStringLiteral("Name a pass by its number in Passes, from 1.");
                return {};
            }
        }
        auto value = match.captured(4).trimmed();
        static const QHash<QString, QString> words{{QStringLiteral("on"), QStringLiteral("true")},
            {QStringLiteral("off"), QStringLiteral("false")}, {QStringLiteral("true"), QStringLiteral("true")},
            {QStringLiteral("false"), QStringLiteral("false")}, {QStringLiteral("yes"), QStringLiteral("true")},
            {QStringLiteral("no"), QStringLiteral("false")}};
        static const QRegularExpression number(QStringLiteral(
                R"(^(minus |-)?([0-9]{1,9}(?:\.[0-9]{1,6})?) ?(ms|milliseconds?|s|seconds?)?$)"));
        if (words.contains(value)) {
            value = words.value(value);
        } else {
            const auto unitless = SpokenArguments(value);
            const auto m = number.match(unitless);
            if (!m.hasMatch()) {
                problem = QStringLiteral("Say on, off or a number for the option value.");
                return {};
            }
            const auto unit = m.captured(3);
            value = (m.captured(1).isEmpty() ? QString() : QStringLiteral("-")) + m.captured(2) +
                    (unit.isEmpty() ? QString() : unit.startsWith(u'm') ? QStringLiteral(" ms") : QStringLiteral(" s"));
        }
        LocalIntent intent{A::SetOption, match.captured(3).trimmed(), owner};
        intent.optionValue = value;
        return intent;
    }
    static const QRegularExpression onePass(QStringLiteral(
            R"(^(enable|disable|turn on|turn off) pass (?:number )?([a-z0-9 -]{1,24})$)"));
    if (const auto match = onePass.match(normalized); match.hasMatch()) {
        const auto verb = match.captured(1);
        const bool on = verb == QLatin1String("enable") || verb == QLatin1String("turn on");
        if (const int n = ordinal(match.captured(2)))
            return LocalIntent{A::PassSetOne, on ? QStringLiteral("on") : QStringLiteral("off"), n};
        problem = QStringLiteral("Name a pass by its number in Passes, from 1.");
        return {};
    }
    static const QRegularExpression openTas(QStringLiteral(R"(^open tas (?:number )?([a-z0-9 -]{1,24}?)( here| in this tab)?$)"));
    if (const auto match = openTas.match(normalized); match.hasMatch()) {
        if (const int n = ordinal(match.captured(1))) return LocalIntent{A::TasOpen, match.captured(2).isEmpty() ? QStringLiteral("new") : QStringLiteral("here"), n};
        problem = QStringLiteral("Say the TAS's number from ‘list every tas’.");
        return {};
    }
    static const QRegularExpression openHistoryGroup(QStringLiteral(
            R"(^(?:open|select) (?:the )?history search (?:number )?([a-z0-9 -]{1,24})$)"));
    if (const auto match = openHistoryGroup.match(normalized); match.hasMatch()) {
        if (const int n = ordinal(match.captured(1))) return LocalIntent{A::HistorySelect, QStringLiteral("search"), n};
        problem = QStringLiteral("Say the search's position in History, from 1.");
        return {};
    }
    static const QRegularExpression pickRow(QStringLiteral(R"(^(?:select|choose) history (?:result|row) (?:number )?([a-z0-9 -]{1,24})$)"));
    if (const auto match = pickRow.match(normalized); match.hasMatch()) {
        if (const int n = ordinal(match.captured(1))) return LocalIntent{A::HistorySelect, {}, n};
        problem = QStringLiteral("Say the row's number in History, from 1.");
        return {};
    }
    // integer = first pass, argument = "on|off:last"
    static const QRegularExpression passRange(QStringLiteral(
            R"(^(enable|disable|turn on|turn off) passes (?:from )?([a-z0-9 -]{1,24}?) (?:to|through) ([a-z0-9 -]{1,24})$)"));
    if (const auto match = passRange.match(normalized); match.hasMatch()) {
        const int first = ordinal(match.captured(2)), last = ordinal(match.captured(3));
        const bool on = match.captured(1) == QLatin1String("enable") || match.captured(1) == QLatin1String("turn on");
        if (first && last && first < last)
            return LocalIntent{A::PassRange, QStringLiteral("%1:%2").arg(on ? QStringLiteral("on") : QStringLiteral("off")).arg(last), first};
        problem = QStringLiteral("Say a range of pass numbers, the first lower.");
        return {};
    }
    static const QRegularExpression describePass(QStringLiteral(R"(^(?:describe|show) pass (?:number )?([a-z0-9 -]{1,24})$)"));
    if (const auto match = describePass.match(normalized); match.hasMatch()) {
        if (const int n = ordinal(match.captured(1))) return LocalIntent{A::PassDescribe, {}, n};
        problem = QStringLiteral("Name a pass by its number in Passes, from 1.");
        return {};
    }
    if (normalized == QLatin1String("where are results saved") || normalized == QLatin1String("where are the results saved") ||
        normalized == QLatin1String("which folder are results saved to") || normalized == QLatin1String("where do results go"))
        return LocalIntent{A::ResultsFolder, {}, 0};
    if (normalized == QLatin1String("choose the results folder") || normalized == QLatin1String("set the results folder") ||
        normalized == QLatin1String("change the results folder"))
        return LocalIntent{A::ResultsPicker, {}, 0};
    // argument: "<value>\x1f<column words>" (column words may be empty)
    static const QRegularExpression restartGoal(QStringLiteral(
        R"(^restart (?:the search )?when (?:the )?best reaches (-?[0-9]+(?:\.[0-9]+)?)(?: (?:in|on|for) (?:the )?([a-z0-9][a-z0-9 ()/-]{0,39}?)(?: column)?)?$)"));
    if (const auto match = restartGoal.match(normalized); match.hasMatch())
        return LocalIntent{A::RestartGoal, match.captured(1) + QChar(0x1f) + match.captured(2).trimmed(), 0};
    // integer: 1 next, -1 previous, 2 last, 0 first input event of the base
    static const QRegularExpression inputJump(QStringLiteral(R"(^(?:go to |jump to |skip to |take me to |move to )?(?:the )?(?:very )?(next|previous|last|first|final) input(?: event)?(?: (?:of|in) (?:the |my |this )?(?:run|race|replay|base|script))?$)"));
    if (const auto match = inputJump.match(normalized); match.hasMatch()) {
        const auto which = match.captured(1);
        return LocalIntent{A::InputJump, {}, which == QLatin1String("next") ? 1 : which == QLatin1String("previous") ? -1
                                              : which == QLatin1String("last") || which == QLatin1String("final") ? 2 : 0};
    }
    static const QRegularExpression dupPass(QStringLiteral(R"(^(duplicate|copy|reset) pass (?:number )?([a-z0-9 -]{1,24}?)(?: to (?:its )?defaults?)?$)"));
    if (const auto match = dupPass.match(normalized); match.hasMatch()) {
        const bool reset = match.captured(1) == QLatin1String("reset");
        if (!reset && normalized.contains(QLatin1String(" to "))) { problem = QStringLiteral("Duplicate one pass by its number."); return {}; }
        if (const int n = ordinal(match.captured(2))) return LocalIntent{reset ? A::PassReset : A::PassDuplicate, {}, n};
        problem = QStringLiteral("Name a pass by its number in Passes, from 1.");
        return {};
    }
    static const QRegularExpression tabName(QStringLiteral(R"(^(?:switch to|go to|show) (?:the )?([a-z0-9][a-z0-9 ()+/'-]{0,39}) tab$)"));
    if (const auto match = tabName.match(normalized); match.hasMatch() && !match.captured(1).startsWith(QLatin1String("next")) &&
        !match.captured(1).startsWith(QLatin1String("previous"))) {
        // A replay request scoped to another tab is not a request to
        // switch to a tab named "third checkpoint in the other".
        static const QRegularExpression nested(QStringLiteral(
            R"(\bcheck ?point\b.*\b(?:in|on|of|from|then|at)\b)"));
        if (nested.match(match.captured(1)).hasMatch()) {
            problem = kSwitchTabsFirst;
            return {};
        }
        return LocalIntent{A::TabByName, match.captured(1).trimmed()};
    }
    static const QRegularExpression removePass(QStringLiteral(R"(^(?:remove|delete) pass (?:number )?([a-z0-9 -]{1,24})$)"));
    if (const auto match = removePass.match(normalized); match.hasMatch()) {
        if (const int n = ordinal(match.captured(1))) return LocalIntent{A::PassRemove, {}, n};
        problem = QStringLiteral("Name a pass by its number in Passes, from 1.");
        return {};
    }
    static const QRegularExpression movePass(QStringLiteral(
            R"(^move pass (?:number )?([a-z0-9 -]{1,24}?) to (?:position |place )?([a-z0-9 -]{1,24})$)"));
    if (const auto match = movePass.match(normalized); match.hasMatch()) {
        const int from = ordinal(match.captured(1)), to = ordinal(match.captured(2));
        if (from && to) return LocalIntent{A::PassMove, QString::number(to), from};
        problem = QStringLiteral("Say which pass number moves to which position.");
        return {};
    }
    static const QRegularExpression addPass(QStringLiteral(R"(^add (?:a |an |one )?([a-z0-9][a-z0-9 ()+/-]{1,49}?) pass$)"));
    if (const auto match = addPass.match(normalized); match.hasMatch())
    {
        if (EndsRetracted(match.captured(1))) { problem = kCancelled; return {}; }
        return LocalIntent{A::PassAdd, match.captured(1).trimmed()};
    }
    static const QRegularExpression workers(QStringLiteral(
            R"(^(?:use|search with|set (?:the )?cpu workers to) ([a-z0-9 -]{1,24}?)(?: cpu workers?| workers?| threads?)?$)"));
    if (const auto match = workers.match(normalized); match.hasMatch() &&
        (normalized.endsWith(QLatin1String("workers")) || normalized.endsWith(QLatin1String("worker")) ||
         normalized.endsWith(QLatin1String("threads")) || normalized.startsWith(QLatin1String("set ")))) {
        if (const int n = ordinal(match.captured(1))) return LocalIntent{A::CpuWorkers, {}, n};
        problem = QStringLiteral("Say a whole number of CPU workers.");
        return {};
    }
    static const QRegularExpression renameTas(QStringLiteral(R"(^rename (?:this|the) tas (?:to|as) ([a-z0-9][a-z0-9 ()+/'-]{0,39})$)"));
    if (const auto match = renameTas.match(normalized); match.hasMatch()) {
        if (EndsRetracted(match.captured(1))) { problem = kCancelled; return {}; }
        return LocalIntent{A::TasRename, match.captured(1).trimmed()};
    }
    static const QRegularExpression renameTab(QStringLiteral(R"(^rename (?:this|the) tab (?:to|as) ([a-z0-9][a-z0-9 ()+/'-]{0,39})$)"));
    if (const auto match = renameTab.match(normalized); match.hasMatch()) {
        if (EndsRetracted(match.captured(1))) { problem = kCancelled; return {}; }
        return LocalIntent{A::TabRename, match.captured(1).trimmed()};
    }
    // Dock panels by a closed list of spoken names (ids are the window's own).
    static const QRegularExpression panel(QStringLiteral(
            R"(^(show|open|close|hide) (?:the )?([a-z ]{3,24}?) panel$)"));
    if (const auto match = panel.match(normalized); match.hasMatch()) {
        static const QHash<QString, QString> panels{
            {QStringLiteral("passes"), QStringLiteral("passes")}, {QStringLiteral("target"), QStringLiteral("target")},
            {QStringLiteral("search"), QStringLiteral("search")}, {QStringLiteral("results"), QStringLiteral("results")},
            {QStringLiteral("history"), QStringLiteral("history")}, {QStringLiteral("inputs"), QStringLiteral("inputs")},
            {QStringLiteral("base"), QStringLiteral("base")}, {QStringLiteral("base inputs"), QStringLiteral("base")},
            {QStringLiteral("playback"), QStringLiteral("playback")}, {QStringLiteral("telemetry"), QStringLiteral("telemetry")},
            {QStringLiteral("splits"), QStringLiteral("splits")}, {QStringLiteral("help"), QStringLiteral("help")},
            {QStringLiteral("camera"), QStringLiteral("camera")}, {QStringLiteral("drawings"), QStringLiteral("drawings")},
            {QStringLiteral("whiteboard"), QStringLiteral("whiteboard")}, {QStringLiteral("attempts"), QStringLiteral("attempts")},
            {QStringLiteral("triggers"), QStringLiteral("triggers")}, {QStringLiteral("code"), QStringLiteral("code")},
            {QStringLiteral("conditions"), QStringLiteral("conditions")},
            {QStringLiteral("graphics"), QStringLiteral("graphics")}, {QStringLiteral("tas"), QStringLiteral("tases")},
            {QStringLiteral("tas list"), QStringLiteral("tases")}, {QStringLiteral("race"), QStringLiteral("race")},
            {QStringLiteral("race view"), QStringLiteral("race")}, {QStringLiteral("manual drive"), QStringLiteral("manualDrive")},
            {QStringLiteral("driving"), QStringLiteral("manualDrive")}, {QStringLiteral("live tas"), QStringLiteral("liveTas")}};
        const auto id = panels.value(match.captured(2));
        if (id.isEmpty()) {
            problem = QStringLiteral("No panel named that.");
            return {};
        }
        const bool show = match.captured(1) == QLatin1String("show") || match.captured(1) == QLatin1String("open");
        return LocalIntent{show ? A::ShowPanel : A::HidePanel, id};
    }
    // Display preferences: a closed list; integer = on/off.
    static const QRegularExpression toggle(QStringLiteral(
            R"(^(turn on|turn off|show|hide) (?:the )?(eco mode|checkpoint numbers|other tabs' cars|other tab cars|ghost cars|targets through blocks|race view)$)"));
    if (const auto match = toggle.match(normalized); match.hasMatch()) {
        static const QHash<QString, QString> keys{
            {QStringLiteral("eco mode"), QStringLiteral("ecoMode")},
            {QStringLiteral("checkpoint numbers"), QStringLiteral("checkpointNumbers")},
            {QStringLiteral("other tabs' cars"), QStringLiteral("tabGhosts")}, {QStringLiteral("other tab cars"), QStringLiteral("tabGhosts")},
            {QStringLiteral("ghost cars"), QStringLiteral("tabGhosts")},
            {QStringLiteral("targets through blocks"), QStringLiteral("drawTargetsThroughBlocks")},
            {QStringLiteral("race view"), QStringLiteral("viewerVisible")}};
        const bool on = match.captured(1) == QLatin1String("turn on") || match.captured(1) == QLatin1String("show");
        return LocalIntent{A::TogglePreference, keys.value(match.captured(2)), on ? 1 : 0};
    }
    if (normalized == QLatin1String("show the trajectory") || normalized == QLatin1String("hide the trajectory"))
        return LocalIntent{A::Trajectory, {}, normalized.startsWith(QLatin1String("show")) ? 1 : 0};
    // Saved setups by their name in Edit > Setups.
    static const QRegularExpression useSetup(QStringLiteral(R"(^(?:use|apply|load) (?:the |my )?(.{1,40}?) setup$)"));
    if (const auto match = useSetup.match(normalized); match.hasMatch() && match.captured(1) != QLatin1String("this"))
    {
        if (EndsRetracted(match.captured(1))) { problem = kCancelled; return {}; }
        return LocalIntent{A::SetupUse, match.captured(1).trimmed()};
    }
    static const QRegularExpression saveSetup(QStringLiteral(R"(^save (?:this|the current) setup as ([a-z0-9][a-z0-9 ()+/'-]{0,39})$)"));
    if (const auto match = saveSetup.match(normalized); match.hasMatch())
    {
        if (EndsRetracted(match.captured(1))) { problem = kCancelled; return {}; }
        return LocalIntent{A::SetupSave, match.captured(1).trimmed()};
    }
    // A run by its name in the run list (base, preview, a result...).
    static const QRegularExpression run(QStringLiteral(
            R"(^(?:show|select|view) (?:the )?([a-z0-9][a-z0-9 #()+/-]{0,40}?) run$)"));
    if (const auto match = run.match(normalized); match.hasMatch())
    {
        if (EndsRetracted(match.captured(1))) { problem = kCancelled; return {}; }
        return LocalIntent{A::SelectRun, match.captured(1).trimmed()};
    }
    // Absolute attempts on the already-running search. "N more" and
    // combined alternatives are not interchangeable with that threshold.
    static const QRegularExpression notifyAttempts(QStringLiteral(
            R"(^(?:ping|notify) me (?:at|when (?:this|the) search reaches) ([1-9][0-9]{0,8}) (?:attempts|iterations)$)"));
    if (const auto match = notifyAttempts.match(text); match.hasMatch())
        return LocalIntent{A::AttemptAlert, {}, match.captured(1).toInt()};
    static const QRegularExpression afterAttempts(QStringLiteral(
            R"(^restart (?:the search )?(?:after|every) ([0-9]{2,9}) attempts$)"));
    if (const auto match = afterAttempts.match(text); match.hasMatch())
        return LocalIntent{A::RestartAfterAttempts, {}, match.captured(1).toInt()};
    static const QRegularExpression stall(QStringLiteral(
            R"(^restart (?:the search )?after ([0-9]{1,4}) ?(seconds?|minutes?|hours?) without (?:an )?improvement$)"));
    if (const auto match = stall.match(text); match.hasMatch()) {
        const auto unit = match.captured(2);
        const qint64 seconds = match.captured(1).toLongLong() * (unit.startsWith(u'h') ? 3600 : unit.startsWith(u'm') ? 60 : 1);
        if (seconds >= 10 && seconds < 100 * 3600) return LocalIntent{A::RestartOnStall, {}, static_cast<int>(seconds)};
        problem = QStringLiteral("Use 10 seconds to 99 hours.");
        return {};
    }
    static const QRegularExpression every(QStringLiteral(
            R"(^restart (?:the search )?every ([0-9]{1,4}) ?(seconds?|minutes?|hours?)$)"));
    if (const auto match = every.match(text); match.hasMatch()) {
        const auto unit = match.captured(2);
        const qint64 seconds = match.captured(1).toLongLong() *
                (unit.startsWith(u'h') ? 3600 : unit.startsWith(u'm') ? 60 : 1);
        if (seconds >= 10 && seconds < 100 * 3600) return LocalIntent{A::RestartEvery, {}, static_cast<int>(seconds)};
        problem = QStringLiteral("Restart every 10 seconds to 99 hours.");
        return {};
    }
    // A read of the base's lines in a range: integer = from ms, argument = to ms.
    static const QRegularExpression readRange(QStringLiteral(
            R"(^(?:show|read|list) (?:the )?inputs (?:between|from) (.{1,30}?) (?:and|to) (.{1,30}?) ?(?:s|seconds?)$)"));
    if (const auto match = readRange.match(normalized); match.hasMatch()) {
        static const QRegularExpression plain(QStringLiteral(R"(^[0-9]{1,6}(?:\.[0-9]{1,3})?$)"));
        const auto bound = [](QString side) -> std::optional<qint64> {
            side = SpokenArguments(side + QStringLiteral(" seconds"));
            side.chop(8);
            if (!plain.match(side).hasMatch()) return {};
            return std::llround(side.toDouble() * 1000.0);
        };
        const auto from = bound(match.captured(1)), to = bound(match.captured(2));
        if (from && to && *from <= *to && *to <= kMaximumSimulationHorizonMs)
            return LocalIntent{A::InputsBetween, QString::number(*to), static_cast<int>(*from)};
        problem = QStringLiteral("Say two times, the first not later.");
        return {};
    }
    // Each bound is read on its own: "one and two" is two numbers here.
    static const QRegularExpression between(QStringLiteral(
            R"(^(?:delete|remove) (?:all )?(?:the )?inputs (?:between|from) (.{1,30}?) (?:and|to) (.{1,30}?) ?(?:s|seconds?)$)"));
    if (const auto match = between.match(normalized); match.hasMatch()) {
        static const QRegularExpression plain(QStringLiteral(R"(^[0-9]{1,6}(?:\.[0-9]{1,3})?$)"));
        const auto bound = [](QString side) -> std::optional<qint64> {
            side = SpokenArguments(side + QStringLiteral(" seconds"));
            side.chop(8);
            if (!plain.match(side).hasMatch()) return {};
            return std::llround(side.toDouble() * 1000.0);
        };
        const auto from = bound(match.captured(1)), to = bound(match.captured(2));
        if (from && to && *from % 10 == 0 && *to % 10 == 0 && *from < *to && *to <= kMaximumSimulationHorizonMs)
            return LocalIntent{A::DeleteInputsBetween, QString::number(*to), static_cast<int>(*from)};
        problem = QStringLiteral("Use two 10 ms-aligned times, the first earlier.");
        return {};
    }
    // Shift every input after a time by a signed amount: integer = after ms,
    // argument = delta ms.
    static const QRegularExpression shift(QStringLiteral(
            R"(^(?:shift|move) (?:all )?(?:the )?inputs after ([0-9]{1,6}(?:\.[0-9]{1,3})?) ?(?:s|seconds?)? (?:by|later by|earlier by) (minus |-)?([0-9]{1,6}(?:\.[0-9]{1,3})?) ?(ms|milliseconds?|s|seconds?)$)"));
    if (const auto match = shift.match(text); match.hasMatch()) {
        const qint64 after = std::llround(match.captured(1).toDouble() * 1000.0);
        const bool ms = match.captured(4).startsWith(u'm');
        qint64 delta = std::llround(match.captured(3).toDouble() * (ms ? 1.0 : 1000.0));
        if (!match.captured(2).isEmpty() || normalized.contains(QLatin1String(" earlier by "))) delta = -delta;
        if (after % 10 == 0 && delta % 10 == 0 && delta != 0 && after <= kMaximumSimulationHorizonMs &&
            std::abs(delta) <= 60000)
            return LocalIntent{A::ShiftInputs, QString::number(delta), static_cast<int>(after)};
        problem = QStringLiteral("Use a 10 ms-aligned time and a nonzero 10 ms-aligned shift up to 60 s.");
        return {};
    }
    // Physics fidelity is independent of CPU/GPU selection. A bounded,
    // named mode is carried by the existing search.set_backend action.
    static const QRegularExpression physics(QStringLiteral(
        R"(^(?:(?:use|enable|choose|select|go to|switch to|turn on|set (?:the )?physics (?:mode )?to) (?:the )?)?(approximate|exact) physics(?: mode)?$)"));
    if (const auto m=physics.match(normalized);m.hasMatch())
        return LocalIntent{A::SetBackend,QStringLiteral("physics-")+m.captured(1)};
    static const QRegularExpression disableApprox(QStringLiteral(R"(^(?:turn off|disable) (?:the )?approximate physics(?: mode)?$)"));
    if(disableApprox.match(normalized).hasMatch()) return LocalIntent{A::SetBackend,QStringLiteral("physics-exact")};
    // A restart is a setting, not a request to start a search. Keep the
    // normal restore/off policy; explicit N requires its unit.
    static const QRegularExpression autoRule(QStringLiteral(
        R"(^(?:(?:enable|set|turn on) (?:the )?)?(?:auto|automatic) restarts? (?:every|after) ([1-9][0-9]{0,8}) (attempts|iterations|seconds|minutes|hours)$)"));
    if (const auto m=autoRule.match(normalized);m.hasMatch()) {
        auto n=m.captured(1).toLongLong(); const auto u=m.captured(2);
        if(u=="attempts" || u=="iterations") return LocalIntent{A::RestartAfterAttempts,{},int(n)};
        n*=u=="hours"?3600:u=="minutes"?60:1;
        if(n>=10 && n<100*3600) return LocalIntent{A::RestartEvery,{},int(n)};
        problem=QStringLiteral("Use 10 seconds to 99 hours.");return {};
    }
    static const QRegularExpression ruleOn(QStringLiteral(R"(^(?:turn on|enable|activate) (?:the )?(?:auto|automatic) restarts?$|^(?:auto|automatic) restarts? on$)"));
    if(ruleOn.match(normalized).hasMatch()) {problem=QStringLiteral("Restart after how many attempts, or after how much time?");return {};}
    // Explicit vendor or API, not an arbitrary mapping from "GPU" to one vendor.
    static const QRegularExpression gpuNamed(QStringLiteral(
        R"(^(?:use|enable|choose|select|switch to|search on|search using) (?:the )?(cuda|hip|nvidia|amd)(?: (?:gpu|search|backend|simulation|engine))?$)"));
    if(const auto m=gpuNamed.match(normalized);m.hasMatch())
        return LocalIntent{A::SetBackend,(m.captured(1)=="cuda" || m.captured(1)=="nvidia" ? QStringLiteral("cuda"):QStringLiteral("hip"))};
    // CPU simulation modes. A vendor-neutral GPU request needs host device information.
    static const QRegularExpression backend(QStringLiteral(
            R"(^use (?:the )?(reference|exact|optimized cpu|optimised cpu|multi threaded cpu|multithreaded cpu|multi-threaded cpu) (?:simulation|backend|engine)$)"));
    if (const auto match = backend.match(normalized); match.hasMatch()) {
        const auto name = match.captured(1);
        const auto id = name == QLatin1String("reference") || name == QLatin1String("exact") ? QStringLiteral("reference")
                      : name.startsWith(QLatin1String("optimi")) ? QStringLiteral("optimized-cpu")
                      : QStringLiteral("multi-threaded-cpu");
        return LocalIntent{A::SetBackend, id};
    }
    // integer = time ms
    static const QRegularExpression deleteAt(QStringLiteral(
            R"(^(?:delete|remove) (?:the |all )?inputs? at ([0-9]{1,6}(?:\.[0-9]{1,3})?) ?(?:s|seconds?)?$)"));
    if (const auto match = deleteAt.match(text); match.hasMatch()) {
        const qint64 at = std::llround(match.captured(1).toDouble() * 1000.0);
        if (at % 10 == 0 && at <= kMaximumSimulationHorizonMs) return LocalIntent{A::DeleteInputsAt, {}, static_cast<int>(at)};
        problem = QStringLiteral("Use a 10 ms-aligned time.");
        return {};
    }
    // integer = time ms, argument = "steer|gas:value"
    static const QRegularExpression change(QStringLiteral(
            R"(^(?:change|set) (?:the )?(steer|steering|gas)(?: input)? at ([0-9]{1,6}(?:\.[0-9]{1,3})?) ?(?:s|seconds?)? to (minus |-)?([0-9]{1,5})$)"));
    if (const auto match = change.match(text); match.hasMatch()) {
        const qint64 at = std::llround(match.captured(2).toDouble() * 1000.0);
        const int value = match.captured(4).toInt() * (match.captured(3).isEmpty() ? 1 : -1);
        if (at % 10 != 0 || std::abs(value) > 65536) {
            problem = QStringLiteral("Use a 10 ms-aligned time and a value from -65536 to 65536.");
            return {};
        }
        const auto verb = match.captured(1) == QLatin1String("gas") ? QStringLiteral("gas") : QStringLiteral("steer");
        return LocalIntent{A::ChangeInput, QStringLiteral("%1:%2").arg(verb).arg(value), static_cast<int>(at)};
    }
    static const QRegularExpression rewind(QStringLiteral(
            R"(^(?:rewind|go back|jump back)(?: by)? ([0-9]{1,3})(?:\.([0-9]{1,3}))? ?(ms|milliseconds?|s|seconds?)$)"));
    if (const auto match = rewind.match(text); match.hasMatch()) {
        const bool ms = match.captured(3).startsWith(u'm');
        if (ms && !match.captured(2).isEmpty()) {
            problem = QStringLiteral("Give milliseconds as a whole number.");
            return {};
        }
        const qint64 value = ms ? match.captured(1).toLongLong()
                                : match.captured(1).toLongLong() * 1000 + match.captured(2).leftJustified(3, u'0').toLongLong();
        if (value <= 0 || value % 10 != 0) {
            problem = QStringLiteral("Rewind by a 10 ms-aligned time.");
            return {};
        }
        return LocalIntent{A::Rewind, {}, static_cast<int>(value)};
    }
    static const QRegularExpression cut(QStringLiteral(
            R"(^(?:delete|remove) (?:all )?(?:the )?inputs after ([0-9]{1,6})(?:\.([0-9]{1,3}))? ?(ms|milliseconds?|s|seconds?)?$)"));
    if (const auto match = cut.match(text); match.hasMatch()) {
        const bool ms = match.captured(3).startsWith(u'm');
        if (ms && !match.captured(2).isEmpty()) {
            problem = QStringLiteral("Give milliseconds as a whole number.");
            return {};
        }
        const qint64 value = ms ? match.captured(1).toLongLong()
                                : match.captured(1).toLongLong() * 1000 + match.captured(2).leftJustified(3, u'0').toLongLong();
        if (value < 0 || value > kMaximumSimulationHorizonMs || value % 10 != 0) {
            problem = QStringLiteral("Use a 10 ms-aligned time inside the simulation clock.");
            return {};
        }
        return LocalIntent{A::DeleteInputsAfter, {}, static_cast<int>(value)};
    }
    static const QRegularExpression tab(QStringLiteral(R"(^(?:switch to |go to |select )?tab ([a-z0-9 -]{1,38})$)"));
    static const QRegularExpression count(QStringLiteral(R"(^[1-9][0-9]{0,4}$)"));
    if (const auto match = tab.match(text); match.hasMatch()) {
        const QString index = SpokenNumber(match.captured(1));
        if (count.match(index).hasMatch()) return LocalIntent{A::JumpTab, {}, index.toInt()};
        problem = QStringLiteral("Use a tab number starting at 1.");
        return {};
    }
    static const QRegularExpression step(QStringLiteral(R"(^(?:step|move) (?:(back|backward|backwards|forward|forwards) )?([a-z0-9 -]{1,38}?)(?: ticks?)?$)"));
    if (const auto match = step.match(text); match.hasMatch()) {
        const QString ticks = SpokenNumber(match.captured(2));
        if (!count.match(ticks).hasMatch()) {
            problem = QStringLiteral("Step by 1 to 99999 ticks.");
            return {};
        }
        const int sign = match.captured(1).startsWith(QLatin1String("back")) ? -1 : 1;
        LocalIntent intent{A::Step, {}, ticks.toInt() * sign};
        return intent;
    }
    static const QRegularExpression speed(QStringLiteral(
            R"(^(?:(?:set (?:the )?)?(?:playback )?speed (?:to )?|play at )([a-z -]{1,37}?|(?:[0-9]{1,4}(?:\.[0-9]{1,4})?|\.[0-9]{1,4}))(?:x| times| percent|%)?$)"));
    if (const auto match = speed.match(text); match.hasMatch()) {
        const QString word = match.captured(1);
        double value = word == QLatin1String("half") ? 0.5 : SpokenNumber(word).toDouble();
        if (text.endsWith(u'%') || text.endsWith(QLatin1String(" percent"))) value /= 100;
        if (std::isfinite(value) && value >= 0.01 && value <= 50.0)
            return LocalIntent{A::Speed, {}, 0, value};
        problem = QStringLiteral("Playback speed must be from 0.01x to 50x.");
        return {};
    }
    static const QRegularExpression seek(QStringLiteral(R"(^(?:go to |jump to |seek (?:to )?|skip to )(.+)$)"));
    static const QRegularExpression tooLong(QStringLiteral(R"([0-9]{10})"));
    const auto seekMatch = seek.match(text);
    if (seekMatch.hasMatch() || text == QLatin1String("next checkpoint") ||
        text == QLatin1String("previous checkpoint") || text.startsWith(QLatin1String("checkpoint "))) {
        QString target = seekMatch.hasMatch() ? seekMatch.captured(1) : text;
        if (target.startsWith(QLatin1String("take ")) || target.startsWith(QLatin1String("tech "))) {
            problem = QStringLiteral("Name a checkpoint, replay time, or tick.");
            return {};
        }
        if (target.endsWith(QLatin1String(" seconds"))) target.chop(8);
        else if (target.endsWith(QLatin1String(" second"))) target.chop(7);
        if (target == QLatin1String("the start")) target = QStringLiteral("start");
        if (target.startsWith(QLatin1String("checkpoint ")) || target.startsWith(QLatin1String("tick "))) {
            const qsizetype space = target.indexOf(u' ');
            target = target.left(space + 1) + SpokenNumber(target.mid(space + 1));
        }
        if (tooLong.match(target).hasMatch()) {
            problem = QStringLiteral("Use a shorter timeline value.");
            return {};
        }
        if (target == QLatin1String("the end") || target == QLatin1String("the beginning")) target.remove(0, 4);
        if (!IsWholeGoToTarget(target)) {
            problem = QStringLiteral("Say one place to go to: a time, tick, checkpoint, start or finish. "
                                     "Give other requests separately.");
            return {};
        }
        // The viewer resolves and clamps these with its actual marks, tick and duration.
        LocalIntent intent{A::Seek, target};
        return intent;
    }
    static const QRegularExpression end(QStringLiteral(
            R"(^(?:set )?(?:the )?(?:search end|horizon) (?:to )?([0-9]{1,10})(?:\.([0-9]{1,3}))?\s*(ms|s|seconds?|milliseconds?)$)"));
    if (const auto match = end.match(text); match.hasMatch()) {
        const bool ms = match.captured(3).startsWith(u'm');
        const qint64 fraction = match.captured(2).leftJustified(3, u'0').toLongLong();
        const qint64 value = match.captured(1).toLongLong() * (ms ? 1 : 1000) + (ms ? 0 : fraction);
        if ((!ms || fraction == 0) && value >= 10 && value <= kMaximumSimulationHorizonMs && value % 10 == 0)
            return LocalIntent{A::Horizon, {}, static_cast<int>(value)};
        problem = QStringLiteral("Search end needs a positive 10 ms-aligned time (e.g. 12.50s).");
        return {};
    }
    static const QRegularExpression input(QStringLiteral(R"(^(?:add input |append input )(.+)$)"));
    static const QRegularExpression at(QStringLiteral(R"(^((?:press|rel|release|gas|steer) [^ ]+) at ([0-9:.-]+)(?:s| seconds?)?$)"));
    const auto add = input.match(text);
    const auto timed = at.match(text);
    if (add.hasMatch() || timed.hasMatch()) {
        // A whole number in an input *script* means milliseconds. A
        // spoken time in "at N [seconds]" must mean N seconds instead.
        QString time = timed.captured(2);
        if (timed.hasMatch()) {
            auto ends = time.split(u'-');
            for (auto &point : ends)
                if (!point.isEmpty() && !point.contains(u'.') && !point.contains(u':')) point += QStringLiteral(".00");
            time = ends.join(u'-');
        }
        const QString line = add.hasMatch() ? add.captured(1) : time + u' ' + timed.captured(1);
        if (line.contains(u'#') || line.contains(u'/') || line.contains(u';')) {
            problem = kOneInputOnly;
            return {};
        }
        const auto parsed = ParseInputScript(line.toStdString());
        if (!parsed || parsed.commands.empty() || parsed.commands.size() > 2) {
            problem = parsed.error ? QString::fromStdString(*parsed.error) : QStringLiteral("Enter one input.");
            return {};
        }
        if (parsed.commands.back().userTimeMs > kMaximumSimulationHorizonMs) {
            problem = QStringLiteral("That input is outside the simulation clock.");
            return {};
        }
        return LocalIntent{A::AddInput, line};
    }
    problem = text == QLatin1String("stop") ? kAskPauseOrStop
                                           : kNoLocalMatch;
    return {};
}

// A second independent surface for the entire registered app. Each entry
// comes from the same authoritative catalog as the help and API. Collisions
// between commands, parameter roles or different relative verbs never dispatch.
static QString CatalogMatch(const QString &spoken) {
    struct Entry { const Spec *spec; QString phrase; QStringList numbers; };
    static const auto index=[]{
#ifdef FV_PARSE_MEMO
        const QtliteUncounted uncounted;
#endif
        QHash<QString,QList<Entry>> v;
        for(const auto &spec:kCommands) {
            auto aliases=QString::fromLatin1(spec.phrases).split(u'|',Qt::SkipEmptyParts);
            aliases.prepend(QString::fromLatin1(spec.example));
            for(auto phrase:aliases) {
                phrase=phrase.simplified().toLower();
                auto shape=language::ShapeOf(phrase);
                if(!shape.key.isEmpty())v[shape.key].append({&spec,phrase,shape.values});
            }
        }
        return v;
    }();
    const auto shape=language::ShapeOf(spoken);
    const auto it=index.constFind(shape.key);if(it==index.cend())return {};
    const Spec *resolved=nullptr;QString sample;QStringList previous;
    for(const auto &entry:*it) {
        if(entry.numbers.size()!=shape.values.size())continue;
        if(resolved && (entry.spec->action!=resolved->action || previous!=entry.numbers))return {};
        if(!resolved){resolved=entry.spec;sample=entry.phrase;previous=entry.numbers;}
    }
    if(!resolved || shape.values.isEmpty())return sample;
    // Keep typed quantities in their original order and spelling. Reparse
    // with the native command validator, so all bounds/units still apply.
    static const QRegularExpression numbers(R"((?<![a-z0-9])[-+]?[0-9]+(?:\.[0-9]+)?)");
    QString replaced;auto values=numbers.globalMatch(sample);qsizetype i=0,end=0;
    while(values.hasNext()){auto m=values.next();if(i>=shape.values.size())return {};
        replaced+=sample.mid(end,m.capturedStart()-end)+shape.values[i++];end=m.capturedEnd();}
    if(i!=shape.values.size())return {};
    return replaced+sample.mid(end);
}

// Strategy and target names (ids, names and earlier ids of the search
// registry, compared without case or punctuation) plus spoken forms. The
// registry itself pulls in the simulator, so the names are listed here and a
// test checks them against it (local_control_tests).
bool IsKnownSearchName(bool strategy, const QString &label) {
    const auto plain=[](QString t){
        t=t.toLower();
        for(auto &c:t) if(!c.isLetterOrNumber()) c=u' ';
        return t.simplified();
    };
    static const QStringList strategies{
        QString::fromLatin1(kBasicBruteForceSearchId),QString::fromLatin1(kTreeSearchId),QString::fromLatin1(kAdaptiveEscalationSearchId),
        QStringLiteral("Basic bruteforce"),QStringLiteral("Tree search"),QStringLiteral("Adaptive escalation"),
        QStringLiteral("serial-brute-force"),
        QStringLiteral("basic brute force"),QStringLiteral("brute force"),QStringLiteral("bruteforce")};
    static const QStringList targets{
        QString::fromLatin1(kVelocityEvaluationId),QString::fromLatin1(kPreciseFinishTimeEvaluationId),
        QString::fromLatin1(kStuntPointsEvaluationId),QString::fromLatin1(kCheckpointTimeEvaluationId),
        QString::fromLatin1(kDistanceTargetEvaluationId),QString::fromLatin1(kVolumeEntryEvaluationId),
        QString::fromLatin1(kCustomVolumeEntryEvaluationId),QString::fromLatin1(kGateEntryEvaluationId),
        QString::fromLatin1(kPointTargetEvaluationId),QString::fromLatin1(kPoseTargetEvaluationId),
        QString::fromLatin1(kScriptedTargetEvaluationId),QString::fromLatin1(kTimeEvaluationId),
        QStringLiteral("Speed"),QStringLiteral("Stunt points"),QStringLiteral("Finish time"),QStringLiteral("Box or shape"),
        QStringLiteral("Gates"),QStringLiteral("Point"),QStringLiteral("Car pose"),QStringLiteral("Custom"),
        QStringLiteral("Distance"),QStringLiteral("Checkpoint time"),QStringLiteral("Time"),
        QStringLiteral("maximum-speed"),QStringLiteral("finish-time")};
    auto wanted=plain(label);
    if(wanted.startsWith(QLatin1String("the ")))wanted=wanted.mid(4);
    // The whole name, or whole words of one ("pose" for "Car pose").
    if(wanted.isEmpty()) return false;
    for(const auto &n:strategy?strategies:targets)
        if((u' '+plain(n)+u' ').contains(u' '+wanted+u' ')) return true;
    return false;
}

// The action names the input-edit window, not search horizon or playback.
// Build the existing typed pass-window plan with an explicit kind for each
// endpoint. Do not equate numbered checkpoints with ordinal pickups.
static std::optional<LocalIntent> ConversationalPassWindow(const QString &text, QString &problem) {
    if ((!text.contains(QLatin1String("checkpoint")) && !text.contains(QLatin1String("pickup")) &&
         !text.contains(QLatin1String(" cp")) && !text.contains(QLatin1String("finish"))) ||
        (!text.contains(QLatin1String("input")) && !text.contains(QLatin1String("pass")) &&
         !text.contains(QLatin1String("modification window")))) return {};
    static const QRegularExpression direct(R"(^(?:only (?:change|modify) (?:the |my )?inputs|i only want (?:the |my )?input modifications|(?:set|change) (?:the |my )?(?:input )?modification window|have (?:the |my )?(?:input )?passes (?:work|modify inputs)|(?:the |my )?pass window\s*:?) (?:from |between )?(.{1,62}?) (?:up to|until|till|through|to|and) (.{1,60})$)");
    static const QRegularExpression rangeFirst(R"(^from (.{1,62}?) (?:up to|until|till|through|to) (.{1,60}?)\s*,? (?:allow (?:the |my )?(?:input )?passes to (?:change|modify) inputs|that(?:'?s| is) where (?:the |my )?passes may edit)$)");
    static const QRegularExpression endpoints(R"(^(?:begin (?:the |my )?input (?:changes|modifications) at (.{1,62}?) and (?:finish|end) them at|start (?:the |my )?(?:input )?passes at (.{1,62}?) and let them run (?:up to|until|to)) (.{1,60})$)");
    QString from,to;
    for (const auto *form : {&direct,&rangeFirst,&endpoints})
        if (const auto m=form->match(text);m.hasMatch()) {
            from=m.captured(1).isEmpty()?m.captured(2):m.captured(1);to=m.captured(form==&endpoints?3:2);
            break;
        }
    if (from.isEmpty() || to.isEmpty()) return {};
    static const QRegularExpression bareClock(R"(^(?:\d{1,7}(?:\.\d{1,3})?|\.\d{1,3})$)");
    static const QRegularExpression marker(R"(^(?:the )?(?:(?:((?:next|previous|last|first|1st|current)) )?(?:checkpoint|cp|pick ?up)(?: (?:number )?([1-9][0-9]{0,2}))?(?: (?:hit|pick ?up|(?:pick ?up )?time))?|((?:finish(?: line| time)?|i finish the run|we finish the run)))$)");
    const auto event=[&](const QString &field) -> QString {
        const auto m=marker.match(field.trimmed());
        if (!m.hasMatch()) return {};
        if (!m.captured(3).isEmpty()) return QStringLiteral("finish");
        const auto ordinal=m.captured(1),number=m.captured(2);
        if (!ordinal.isEmpty() && !number.isEmpty()) return {};
        if (!number.isEmpty()) return QStringLiteral("checkpoint ")+number;
        if (!ordinal.isEmpty()) return (ordinal=="1st"?QStringLiteral("first"):ordinal)+" checkpoint";
        return QStringLiteral("checkpoint");
    };
    if (bareClock.match(from).hasMatch()) from+=" seconds";
    static const QRegularExpression strictlyAfter(R"(^(?:(?:just|immediately) )?after (.{1,55})$)");
    if (const auto late=strictlyAfter.match(from);late.hasMatch()) {
        const auto bound=event(late.captured(1));
        if (bound.isEmpty() || bound==QLatin1String("finish")) return {};
        // "After the pickup" excludes that tick; "from the pickup"
        // includes it. Even in speech don't round one into the other.
        from=QStringLiteral("just after ")+bound;
    } else if (const auto bound=event(from);!bound.isEmpty()) from=bound;
    else if (!PassWindowStart(from)) return {};
    if (const auto bound=event(to);!bound.isEmpty()) to=bound;
    else return {};
    return PassWindowIntent(QStringLiteral("set the pass window from ")+from+" to "+to,problem);
}

// These are whole timeline requests, not partial matches. Keep the clock,
// input-event selector and replay marker distinct; the native viewer
// resolves them against the active run.
static std::optional<LocalIntent> ConversationalTimeline(const QString &text, QString &problem) {
    if (text.contains(QLatin1String("pause")) || text.contains(QLatin1String("replay clock"))) {
        static const QRegularExpression pause(R"(^(?:stop (?:the |my )?replay clock\s*,? not (?:the |my )?search|hang on\s*,? pause)$)");
        if (pause.match(text).hasMatch()) return LocalIntent{A::Pause};
    }
    if (text.contains(QLatin1String("tick"))) {
        // A signed tick step is not a seek to an absolute timestamp or a
        // jump to the nearest input. Both amount and direction must be stated.
        static const QRegularExpression tickStep(R"(^(?:(?:my |the )?(?:playhead|cursor|replay time) should be ([0-9]{1,5}) (?:game )?ticks? (earlier|later)(?: than right now)?|(?:go|step|move)(?: (?:my|the) (?:time|playhead|cursor))?(?: (back|forward))? ([0-9]{1,5})(?: more)? (?:game )?ticks?(?: (earlier|later|back|backward|backwards|forward|forwards))?(?: on (?:my|the) replay| again)?|i want (?:my|the) run (back|forward) by (?:only )?([0-9]{1,5}) (?:game )?ticks?)$)");
        if (const auto m=tickStep.match(text);m.hasMatch()) {
            const auto quantity=!m.captured(1).isEmpty()?m.captured(1):!m.captured(4).isEmpty()?m.captured(4):m.captured(7);
            const auto dir=!m.captured(2).isEmpty()?m.captured(2):!m.captured(3).isEmpty()?m.captured(3):!m.captured(5).isEmpty()?m.captured(5):m.captured(6);
            const auto sign=[](const QString &word){return word.isEmpty()?0:
                word==QLatin1String("earlier") || word.startsWith(QLatin1String("back"))?-1:1;};
            const auto other=sign(m.captured(5));
            if (!dir.isEmpty() && quantity.toInt()>0 && (!other || sign(dir)==other))
                return LocalIntent{A::Step,{},quantity.toInt()*sign(dir)};
        }
    }
    if (text.contains(QLatin1String("input"))) {
        static const QRegularExpression prevBeyond(R"(^(?:go|jump|seek|skip|move|take me|put me) (?:to|at) (?:the )?(?:last|previous) (?:recorded )?input(?: change| event)? (?:immediately )?before (?:the )?(?:playhead|time cursor|current time)$)");
        static const QRegularExpression oneBack(R"(^(?:back|go back|jump back|step back) 1 input(?: change| event)?$)");
        if (prevBeyond.match(text).hasMatch() || oneBack.match(text).hasMatch())
            return LocalIntent{A::InputJump, {}, -1};
        static const QRegularExpression event(R"(^(?:go (?:back )?to|go to where|jump (?:me )?(?:straight )?to|seek to|skip to|move to|find|take me (?:to|straight to)|put me (?:at|on)|put (?:the )?(?:playhead|time cursor) (?:at|on)|can i see|(?:my|the) (?:race|replay) should be at) (?:the )?(?:very )?(next|previous|last|final|first|1st) (?:(?:recorded )?input(?: change| event)?|event in (?:the |my )?input script)(?: on (?:the )?timeline| (?:of|in) (?:the |my |this )?(?:entire |whole )?(?:replay|race|run|script)| happens| again| overall(?:,? not the one before me)?)?$)");
        if (const auto m=event.match(text);m.hasMatch()) {
            const auto which=m.captured(1);
            return LocalIntent{A::InputJump, {}, which=="next"?1:which=="previous"?-1:
                                               which=="last"||which=="final"?2:0};
        }
    }
    if (text.contains(QLatin1String("checkpoint")) || text.contains(QLatin1String("pickup")) ||
        text.contains(QLatin1String("cp"))) {
        // Explicit timeline subject, or an imperative to move there.
        static const QRegularExpression toMark(R"(^(?:put (?:it|me|the replay|my replay) (?:at|on)|(?:(?:i want |i need )?(?:the |my )(?:race|replay) to be at|(?:the |my )?(?:race|replay) should be at)|change my time to where) (?:the )?(next|previous|last|current) (?:checkpoint|cp)(?: time| (?:pick ?up|is picked up)(?: time)?| my car will get| the car actually reaches)?$)");
        if (const auto m=toMark.match(text);m.hasMatch())
            return ReplayEventIntent(QStringLiteral("go to the ")+m.captured(1)+" checkpoint");
        static const QRegularExpression prior(R"(^(?:go|jump|seek|skip|move|take me) (?:to|at) (?:the )?last (?:checkpoint|cp) (?:i|we) passed before(?: now)?$)");
        if (prior.match(text).hasMatch()) return ReplayEventIntent(QStringLiteral("go to the previous checkpoint"));
        static const QRegularExpression numbered(R"(^(?:go|jump|seek|skip|move|take me) (?:to|at) the (?:time|moment|tick) (?:we|i|the car) (?:cross|crosses|reach|reaches|pick up|picks up) (?:the )?(?:checkpoint|cp) ?(?:number )?([1-9][0-9]{0,4})$)");
        static const QRegularExpression pickupFor(R"(^(?:put me at|take me to|go to|seek to) (?:the )?pick ?up for (?:the )?(?:checkpoint|cp) ?(?:number )?([1-9][0-9]{0,4})$)");
        for (const auto *form : {&numbered, &pickupFor})
            if (const auto m=form->match(text);m.hasMatch())
                return ReplayEventIntent(QStringLiteral("go to checkpoint ")+m.captured(1));
        static const QRegularExpression markDelta(R"(^(?:go to|jump to|seek to|take me to) (?:the )?(next|previous|last|first|1st) (?:checkpoint|pick ?up|cp)\s*,?\s*([+-])\s*(\d{1,5}(?:\.\d{1,3})?)\s*(s|secs?|seconds?|ms|milliseconds?|ticks?)$)");
        if (const auto m=markDelta.match(text);m.hasMatch())
            return ReplayEventIntent(QStringLiteral("go to ")+m.captured(3)+u' '+m.captured(4)+
                (m.captured(2)=="-"?" before ":" after ")+(m.captured(1)=="1st"?"first":m.captured(1))+" checkpoint");
        static const QRegularExpression stopAt(R"(^(?:stop|pause) (?:the |my )?(?:replay|playback) (\d{1,3}(?:\.\d{1,3})?)\s*(ticks?|seconds?|ms|milliseconds?) before (?:the )?(?:final|last) (?:pick ?up|checkpoint)$)");
        if (const auto m=stopAt.match(text);m.hasMatch())
            // The native event-seek action pauses before moving, and the
            // typed Last marker excludes the finish line.
            return ReplayEventIntent(QStringLiteral("go to ")+m.captured(1)+u' '+m.captured(2)+" before the last checkpoint");
        static const QRegularExpression fraction(R"(^(?:take me|put me|go) (?:a |1 )?(quarter|fifth|tenth|4th|5th|10th) of 1 second (before|after|past) (?:the )?(first|1st|last|next|previous) (?:checkpoint|pick ?up)$)");
        if (const auto m=fraction.match(text);m.hasMatch()) {
            const auto part=m.captured(1);
            const int ms=(part=="quarter" || part=="4th")?250:(part=="fifth" || part=="5th")?200:100;
            return ReplayEventIntent(QStringLiteral("go to ")+QString::number(ms)+" ms "+
                (m.captured(2)=="before"?"before ":"after ")+(m.captured(3)=="1st"?"first":m.captured(3))+" checkpoint");
        }
        static const QRegularExpression justBefore(R"(^(?:put|take) me just before (?:our|my|the) last checkpoint\s*,? not the finish$)");
        if (justBefore.match(text).hasMatch())
            return ReplayEventIntent(QStringLiteral("go to just before the last checkpoint"));
        static const QRegularExpression beforeNext(R"(^(?:see|show me) (\d{1,3}(?:\.\d{1,3})?) seconds? leading up to (?:the|my) next pick ?up$)");
        if (const auto m=beforeNext.match(text);m.hasMatch())
            return ReplayEventIntent(QStringLiteral("go to ")+m.captured(1)+" seconds before the next checkpoint");
    }
    if (text.contains(QLatin1String("clock")) || text.contains(QLatin1String("replay")) ||
        text.contains(QLatin1String("race")) || text.contains(QLatin1String("time")) || text.startsWith("at ")) {
        static const QRegularExpression clock(R"(^(?:(?:can i see it )?at |(?:jump|go|seek|skip|take me) to |put (?:me|it) (?:back )?at |(?:(?:i want |i need )?(?:the |my )(?:race|replay|playback time) to be at|(?:the |my )?(?:race|replay) should be at) (?:the time )?|(?:set|change) (?:the |my )?(?:replay|playback) time to (?:be )?)((?:\d{1,7}(?:\.\d{1,3})?|\.\d{1,3}))(?: ?(s|secs?|seconds?))?(?: (on (?:the )?race(?: clock)?|again))?$)");
        if (const auto m=clock.match(text);m.hasMatch() &&
            (!text.startsWith("at ") || !m.captured(2).isEmpty() || m.captured(3).startsWith("on ")))
            return ParseLegacyIntent(QStringLiteral("go to ")+m.captured(1)+" seconds",problem);
    }
    if (text.contains(QLatin1String("more")) || text.contains(QLatin1String("another")) ||
        text.contains(QLatin1String("earlier"))) {
        // A bare singular unit with "another" / "one more" is one unit,
        // not an omitted number to guess in unrelated requests.
        static const QRegularExpression oneMore(R"(^(?:(?:rewind|go back|jump back|put (?:the |my )?replay back) (?:(?:by|for) |in (?:the |my )?run )?(?:another|1 more) (millisecond|second)|(?:(?:put (?:the |my )?replay|have it) )?(?:another|1 more) (millisecond|second) (?:back(?:wards?)?|earlier)(?: than now)?)$)");
        if (const auto m=oneMore.match(text);m.hasMatch()) {
            const auto unit=m.captured(1).isEmpty()?m.captured(2):m.captured(1);
            return ParseLegacyIntent(QStringLiteral("rewind 1 ")+unit,problem);
        }
        static const QRegularExpression back(R"(^(?:(?:rewind|go back|jump back|put (?:the |my )?replay back) (?:(?:by|for) |in (?:the |my )?run )?(?:another |1 more )(\d{1,3}(?:\.\d{1,3})?)\s*(ms|milliseconds?|s|secs?|seconds?)|(?:(?:put (?:the |my )?replay|have it) )?(?:(?:another|1 more) )?(\d{1,3}(?:\.\d{1,3})?)\s*(ms|milliseconds?|s|secs?|seconds?) (?:back(?:wards?)?|earlier)(?: than now)?)$)");
        if (const auto m=back.match(text);m.hasMatch()) {
            const auto value=m.captured(1).isEmpty()?m.captured(3):m.captured(1);
            const auto unit=m.captured(2).isEmpty()?m.captured(4):m.captured(2);
            return ParseLegacyIntent(QStringLiteral("rewind ")+value+(unit.startsWith(u'm')?" ms":" seconds"),problem);
        }
    }
    return {};
}

static int SpokenPassIndex(QString word) {
    if (word=="top") return 1;
    static const QStringList ordinals{"first","second","third","fourth","fifth","sixth","seventh","eighth","ninth","tenth"};
    if (const auto i=ordinals.indexOf(word);i>=0) return static_cast<int>(i)+1;
    static const QRegularExpression suffix(R"(^([1-9][0-9]?)(?:st|nd|rd|th)$)");
    if (const auto m=suffix.match(word);m.hasMatch()) word=m.captured(1);
    bool ok=false;
    const auto value=SpokenNumber(word).toInt(&ok);
    return ok && value>=1 && value<=99?value:0;
}

// A counted group plus access, channel and state is a complete pass
// edit, even when the group comes first. Don't turn read-selectors into
// write-selectors or confuse the analog Gas channel with Accelerate.
static std::optional<LocalIntent> ScopedPassState(const QString &text, QString &problem) {
    if (text.size()>140 || !(text.contains("input") || text.contains("pass"))) return {};
    if (!(text.contains("brake") || text.contains("steering") ||
          text.contains("acceleration") || text.contains("gas"))) return {};
    static const QString state=QStringLiteral(R"((on|off|enabled|disabled|turned on|turned off))");
    static const QString channel=QStringLiteral(R"((brake|steering|acceleration|gas))");
    static const QString group=QStringLiteral(
        R"((?:everything|anything|every (?:modifier )?pass|all (?:of )?(?:(?:the|my) )?(?:modifier )?passes))");
    static const QString access=QStringLiteral(
        R"((?:that (read[s]?|writ(?:e|es)|edit[s]?|change[s]?|modif(?:y|ies))|((?:read|writ|edit|chang|modify)ing))(?: (?:to|on))?)");
    static const QString selector=group+u' '+access+QStringLiteral(" (?:(?:the|my) )?")+channel+
        QStringLiteral(R"((?: inputs?)?)");
    static const QRegularExpression desire(QStringLiteral("^(?:i (?:want|need) )")+selector+
        QStringLiteral(" (?:to be )?")+state+u'$');
    static const QRegularExpression directive(u'^'+selector+
        QStringLiteral(" (?:should|must) be ")+state+u'$');
    static const QRegularExpression fronted(u'^'+selector+
        QStringLiteral(R"(\s*,?\s+(?:turn|switch) (?:it|them) (on|off)$)"));
    static const QRegularExpression attributive(QStringLiteral(R"(^(?:all (?:the |my )?)?)")+channel+
        QStringLiteral(R"([ -](reading|writing|editing|changing|modifying) (?:modifier )?passes (?:should|must) be )")+state+u'$');
    const auto canonical=[&problem](const QString &scope,const QString &predicate,const QString &value) {
        const bool on=value=="on" || value=="enabled" || value=="turned on";
        return ParseLegacyIntent(QString(on?"enable":"disable")+
            " all passes that "+(predicate.startsWith("read")?"read ":"modify ")+scope+" inputs",problem);
    };
    for (const auto *form : {&desire,&directive,&fronted})
        if (const auto m=form->match(text);m.hasMatch())
            return canonical(m.captured(3),m.captured(1).isEmpty()?m.captured(2):m.captured(1),m.captured(4));
    if (const auto m=attributive.match(text);m.hasMatch())
        return canonical(m.captured(1),m.captured(2),m.captured(3));
    return {};
}

static std::optional<LocalIntent> ConversationalPassEdits(const QString &text, QString &problem) {
    if (const auto state=ScopedPassState(text,problem)) return state;
    if (!text.contains(QLatin1String("pass")) && !text.contains(QLatin1String("modifier")) &&
        !text.contains(QLatin1String("gas input"))) return {};
    // Numbered modifier edits only. "Swap the order" with no panel can't
    // refer to passes automatically, and gaps in a list are never filled in.
    static const QRegularExpression countPass(R"(^(?:i (?:need|want) (?:(?:one|1) more copy of |another of )(?:my |the )?(?:([a-z0-9 -]{1,18}) (?:input )?pass|(?:input )?pass (?:number )?([a-z0-9 -]{1,18}))|make (?:my |the )?pass (?:number )?([a-z0-9 -]{1,18}) be there twice with the same settings|duplicate (?:my |the )?([a-z0-9 -]{1,18}) input pass again)$)");
    if (const auto m=countPass.match(text);m.hasMatch())
        for (int i=1;i<=4;++i)
            if (const auto n=SpokenPassIndex(m.captured(i));n)
                return LocalIntent{A::PassDuplicate,{},n};
    static const QRegularExpression defaults(R"(^(?:(?:my |the )?([a-z0-9 -]{1,18}) pass should be at its default settings|i want (?:my |the )?pass (?:number )?([a-z0-9 -]{1,18}) as it was by default|set (?:my |the )?pass (?:number )?([a-z0-9 -]{1,18}) back to (?:stock|defaults?))$)");
    if (const auto m=defaults.match(text);m.hasMatch())
        for (int i=1;i<=3;++i)
            if (const auto n=SpokenPassIndex(m.captured(i));n)
                return LocalIntent{A::PassReset,{},n};
    static const QString passSlot=QStringLiteral(
        R"((?:(?:the |my )?(?:input |modifier )?pass (?:number )?([a-z0-9 -]{1,18}?)|(?:the |my )?([a-z0-9 -]{1,18}?) (?:input |modifier )?pass))");
    static const QRegularExpression adjacentMove(QStringLiteral(R"(^(?:move|put|place|reorder) )")
        +passSlot+QStringLiteral(R"( (?:so it runs |immediately |directly |right |just )?(before|after) )")+passSlot+u'$');
    if (const auto m=adjacentMove.match(text);m.hasMatch()) {
        const auto from=SpokenPassIndex(m.captured(1).isEmpty()?m.captured(2):m.captured(1));
        const auto anchor=SpokenPassIndex(m.captured(4).isEmpty()?m.captured(5):m.captured(4));
        const bool before=m.captured(3)==QLatin1String("before");
        // The current host verifies only the source and final position.
        // Moving forward "before N" would erase evidence that N existed.
        // Do not turn a missing anchor into a valid final position.
        if (from && anchor && from!=anchor && (!before || from>anchor)) {
            const int finalPosition=before || from<anchor?anchor:anchor+1;
            return LocalIntent{A::PassMove,QString::number(finalPosition),from};
        }
        problem=QStringLiteral("Use two existing pass numbers, or say the destination position.");
        return {};
    }
    static const QRegularExpression movePosition(R"(^(?:(?:my |the )?([a-z0-9 -]{1,18}) pass should be (?:the )?([a-z0-9 -]{1,18}?) (?:one|1)|i want (?:my |the )?([a-z0-9 -]{1,18}) input pass to run in position ([a-z0-9 -]{1,18})|swap the pass order so (?:pass )?(?:number )?([a-z0-9 -]{1,18}) runs before (?:pass )?(?:number )?([a-z0-9 -]{1,18}))$)");
    if (const auto m=movePosition.match(text);m.hasMatch())
        for (int i=1;i<=5;i+=2) {
            const auto from=SpokenPassIndex(m.captured(i)),to=SpokenPassIndex(m.captured(i+1));
            if (from && to && from!=to && (i!=5 || from==to+1))
                return LocalIntent{A::PassMove,QString::number(to),from};
        }
    static const QRegularExpression moveTop(R"(^(?:change (?:my |the )?pass order to have (?:pass )?(?:number )?([a-z0-9 -]{1,18}) in front|put (?:my |the )?pass (?:number )?([a-z0-9 -]{1,18}?) (?:back )?(?:on top of|at the top of) (?:the |my )?list)$)");
    if (const auto m=moveTop.match(text);m.hasMatch())
        if (const auto n=SpokenPassIndex(m.captured(1).isEmpty()?m.captured(2):m.captured(1));n>1)
            return LocalIntent{A::PassMove,QStringLiteral("1"),n};
    static const QRegularExpression rangedOff(R"(^(?:change (?:my |the )?pass(?:es)? (?:number )?([a-z0-9 -]{1,18}) (?:to|through) (?:pass )?(?:number )?([a-z0-9 -]{1,18}) to be disabled|set (?:my |the )?pass(?:es)? (?:back )?to disabled from (?:pass )?(?:number )?([a-z0-9 -]{1,18}) to (?:pass )?(?:number )?([a-z0-9 -]{1,18}))$)");
    if (const auto m=rangedOff.match(text);m.hasMatch())
        for (int i : {1,3}) {
            const auto a=SpokenPassIndex(m.captured(i)),b=SpokenPassIndex(m.captured(i+1));
            if (a && b>a) return LocalIntent{A::PassRange,QStringLiteral("off:")+QString::number(b),a};
        }
    static const QRegularExpression tripleOff(R"(^(?:my |the )?([a-z0-9]{1,16})\s*,?\s+([a-z0-9]{1,16})\s*,?\s+and ([a-z0-9]{1,16}) pass(?:es)? should all be off$)");
    if (const auto m=tripleOff.match(text);m.hasMatch()) {
        const auto a=SpokenPassIndex(m.captured(1)),b=SpokenPassIndex(m.captured(2)),c=SpokenPassIndex(m.captured(3));
        if (a && b==a+1 && c==b+1)
            return LocalIntent{A::PassRange,QStringLiteral("off:")+QString::number(c),a};
    }
    static const QRegularExpression singleState(R"(^(?:(?:change|set|put) (?:my |the )?pass (?:number )?([a-z0-9 -]{1,17}?) (?:back )?to (?:be )?(disabled|enabled|off|on)|i want (?:my |the )?([a-z0-9 -]{1,17}) input pass to (not )?run)$)");
    if (const auto m=singleState.match(text);m.hasMatch()) {
        const auto n=SpokenPassIndex(m.captured(1).isEmpty()?m.captured(3):m.captured(1));
        const auto state=m.captured(2);
        if (n) {
            const bool on=state.isEmpty()?m.captured(4).isEmpty():state=="enabled"||state=="on";
            return LocalIntent{A::PassSetOne,on?QStringLiteral("on"):QStringLiteral("off"),n};
        }
    }
    static const QRegularExpression writerState(R"(^(?:my |the )?pass(?:es)? that (?:modify|edit|write|change) (?:my |the )?(steering|brake|gas|acceleration)(?: inputs?)? should be (disabled|enabled|turned on|turned off)$)");
    if (const auto m=writerState.match(text);m.hasMatch()) {
        const bool on=m.captured(2)=="enabled" || m.captured(2)=="turned on";
        return ParseLegacyIntent((on?QStringLiteral("enable all passes that modify "):QStringLiteral("disable all passes that modify "))+m.captured(1)+" inputs",problem);
    }
    static const QRegularExpression drop(R"(^(?:drop|remove|delete) (?:my |the )?pass (?:number )?([a-z0-9 -]{1,17}) entirely\s*,?\s+not just disable it$)");
    if (const auto m=drop.match(text);m.hasMatch())
        if (const auto n=SpokenPassIndex(m.captured(1));n) return LocalIntent{A::PassRemove,{},n};
    static const QRegularExpression reset(R"(^(?:give (?:the |my )?([a-z0-9 -]{1,22}) (?:pass|modifier) its (?:stock|default) settings(?: again)?|restore (?:the )?default values on pass (?:number )?([a-z0-9 -]{1,22}?)(?: only)?|put pass (?:number )?([a-z0-9 -]{1,22}) back the way it comes)$)");
    static const QRegularExpression duplicate(R"(^(?:give me (?:the )?same ([a-z0-9 -]{1,22}) (?:pass|modifier) twice|clone (?:the |my )?([a-z0-9 -]{1,22}) (?:pass|modifier) with its current settings)$)");
    for (const auto *form : {&reset,&duplicate})
        if (const auto m=form->match(text);m.hasMatch())
            for (int i=1;i<=m.lastCapturedIndex();++i)
                if (const auto n=SpokenPassIndex(m.captured(i));n)
                    return LocalIntent{form==&reset?A::PassReset:A::PassDuplicate,{},n};
    static const QRegularExpression order(R"(^(?:make (?:the |my )?([a-z0-9 -]{1,22}) pass run ([a-z0-9 -]{1,22})|swap the order so (?:number )?([a-z0-9 -]{1,22}) runs before (?:number )?([a-z0-9 -]{1,22}))$)");
    if (const auto m=order.match(text);m.hasMatch()) {
        const bool swap=m.captured(1).isEmpty();
        const auto start=SpokenPassIndex(m.captured(swap?3:1)), end=SpokenPassIndex(m.captured(swap?4:2));
        if (start && end && start!=end && (!swap || start==end+1))
            return LocalIntent{A::PassMove,QString::number(end),start};
    }
    static const QRegularExpression uncheck(R"(^(?:untick pass (?:number )?([a-z0-9 -]{1,22}) through (?:pass )?(?:number )?([a-z0-9 -]{1,22}?)\s*,?(?: inclusive)?|both middle passes\s*,? numbers ([a-z0-9 -]{1,22}) and ([a-z0-9 -]{1,22})\s*,? should be off)$)");
    if (const auto m=uncheck.match(text);m.hasMatch()) {
        const bool pair=m.captured(1).isEmpty();
        const auto start=SpokenPassIndex(m.captured(pair?3:1)), end=SpokenPassIndex(m.captured(pair?4:2));
        if (start>0 && end>start && (!pair || end==start+1))
            return LocalIntent{A::PassRange,QStringLiteral("off:")+QString::number(end),start};
    }
    static const QRegularExpression enable(R"(^(?:bring back|turn on|enable) all passes (?:that|which) (?:change|modify|write) (?:the |my )?(acceleration|gas|brake|steering)(?: inputs?)?$)");
    static const QRegularExpression channelOff(R"(^(?:put|set|turn) (?:all (?:of )?)?(?:my |the )?passes that (?:modify|edit|change|write(?: to)?) (?:the |my )?(brake|steering|steer|acceleration|gas)(?: inputs?)? (?:back )?(?:to )?off$)");
    static const QRegularExpression channelOn(R"(^(?:put back on|turn back on|reenable|re-enable) (?:any|all) (?:of )?(?:my |the )?passes that (?:modify|edit|change|write(?: to)?) (?:the |my )?(brake|steering|steer|acceleration|gas)(?: inputs?)?$)");
    for (const auto *form : {&channelOff,&channelOn}) {
        if (const auto m=form->match(text);m.hasMatch()) {
            const auto channel=m.captured(1)==QLatin1String("steer")?QStringLiteral("steering"):m.captured(1);
            return ParseLegacyIntent(QString(form==&channelOn?"enable":"disable")+
                                     " all passes that modify "+channel+" inputs",problem);
        }
    }
    static const QRegularExpression gasFirst(R"(^anything that (?:edits|changes|writes) (?:the |my )?gas inputs?\s*,? turn it on$)");
    if (const auto m=enable.match(text);m.hasMatch())
        return ParseLegacyIntent(QStringLiteral("enable all passes that modify ")+m.captured(1)+" inputs",problem);
    if (gasFirst.match(text).hasMatch())
        return ParseLegacyIntent(QStringLiteral("enable all passes that modify gas inputs"),problem);
    static const QRegularExpression addSteer(R"(^(?:put (?:a |another )?random steer(?:ing)? (?:modifier|pass) in (?:my|the) pass list|i (?:need|want) another pass for random steering)$)");
    if (addSteer.match(text).hasMatch()) return LocalIntent{A::PassAdd,QStringLiteral("random steering")};
    static const QRegularExpression undo(R"(^(?:take back (?:the |my )?last change to (?:the |my )?passes|roll (?:the |my )?pass list back one edit)$)");
    if (undo.match(text).hasMatch()) return LocalIntent{A::PassUndo};
    return {};
}

static std::optional<LocalIntent> ConversationalTasEdits(const QString &text, QString &problem) {
    if (text.contains(QLatin1String("tas")) || text.contains(QLatin1String("base")) ||
        text.contains(QLatin1String("branch")) || text.contains(QLatin1String("fork"))) {
        static const QRegularExpression fresh(R"(^(?:give me (?:a )?fresh tas from (?:the )?(?:beginning|start) of (?:this|the) map|start over in (?:a )?new tas on (?:the )?same (?:track|map)|create another tas starting at (?:the )?(?:line|start line))$)");
        if (fresh.match(text).hasMatch()) return LocalIntent{A::TasFromStart};
        static const QRegularExpression branch(R"(^(?:make (?:a )?branch right here on (?:the )?timeline|fork (?:the |my )?run from (?:the )?tick i(?:'m| am) (?:looking at|viewing right now)|fork (?:the |my )?run (?:here|at (?:the |my )?current tick))$)");
        if (branch.match(text).hasMatch()) return LocalIntent{A::TasBranchHere};
        static const QRegularExpression restore(R"(^(?:bring back (?:the |my )?previous base inputs|put (?:the |my )?base script back (?:one|1) revision)$)");
        if (restore.match(text).hasMatch()) return LocalIntent{A::UndoBase};
        static const QRegularExpression keep(R"(^(?:make (?:this|the) setup (?:the |my )?tas default|keep (?:these|the) settings with (?:the |my )?current tas)$)");
        if (keep.match(text).hasMatch()) return LocalIntent{A::SetupToTas};
    }
    if (text.contains(QLatin1String("tas"))) {
        static const QRegularExpression indexedTas(R"(^(?:take me into (?:the |my )?([a-z0-9 -]{1,21}) tas on (?:this|the) map|load (?:tas )?(?:number )?([a-z0-9 -]{1,21}) from (?:my |the )?tas list)$)");
        if (const auto m=indexedTas.match(text);m.hasMatch())
            if (const auto n=SpokenPassIndex(m.captured(1).isEmpty()?m.captured(2):m.captured(1));n)
                return LocalIntent{A::TasOpen,{},n};
    }
    if (text.contains(QLatin1String("history")) || text.contains(QLatin1String("selected saved"))) {
        static const QRegularExpression openCopy(R"(^(?:give (?:this|the selected|my selected) history (?:result|row|run) (?:its )?own tab|take (?:the |my )?selected (?:saved history|saved|history) (?:run|result) and open it separately)$)");
        if (openCopy.match(text).hasMatch()) return LocalIntent{A::OpenHistoryCopy};
    }
    if (text.contains(QLatin1String("input")) || text.contains(QLatin1String("steer")) ||
        text.startsWith(QLatin1String("put a press")) || text.contains(QLatin1String("remove all actions"))) {
        static const QString seconds=QStringLiteral(R"((\d{1,6}(?:\.\d{1,3})?))");
        static const auto eraseBetween=QRegularExpression(QStringLiteral(R"(^(?:wipe just (?:the |that )?)?)")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)? (?:to|through) )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)? input interval$)"));
        static const auto eraseFromTime=QRegularExpression(QStringLiteral(R"(^between )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)? and )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)?\s*,? remove all actions$)"));
        for (const auto *form : {&eraseBetween,&eraseFromTime})
            if (const auto m=form->match(text);m.hasMatch() && (form!=&eraseBetween || text.startsWith("wipe just ")))
                return ParseLegacyIntent("delete inputs between "+m.captured(1)+" and "+m.captured(2)+" seconds",problem);
        // A complete, measured Base input interval, not a timed pass window.
        // The same native operation validates both end points and the tick grid.
        static const auto interval=QRegularExpression(QStringLiteral(R"(^(?:my inputs between|change (?:my |the )?input script to have no inputs between|make (?:my |the )?inputs empty between|i want (?:the inputs of (?:my |the |this )?run|(?:my |the )?base inputs) from) )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)? (?:and|to|through) )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)?(?: should be removed| deleted)?$)"));
        if (const auto m=interval.match(text);m.hasMatch()) {
            const bool bare=text.startsWith(QLatin1String("my inputs between"));
            const bool preamble=text.startsWith(QLatin1String("i want "));
            if ((!bare || text.endsWith(QLatin1String(" should be removed"))) &&
                (!preamble || text.endsWith(QLatin1String(" deleted"))))
                return ParseLegacyIntent("delete inputs between "+m.captured(1)+" and "+m.captured(2)+" seconds",problem);
        }
        static const auto keepThrough=QRegularExpression(QStringLiteral(R"(^(?:keep|retain) through )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)?\s*,?\s+(?:remove|delete) all later inputs$)"));
        if (const auto m=keepThrough.match(text);m.hasMatch())
            return ParseLegacyIntent("delete all inputs after "+m.captured(1)+" seconds",problem);
        static const auto moveAfter=QRegularExpression(QStringLiteral(R"(^(?:(?:my |the )?inputs after|change (?:my |the )?inputs after|i want (?:every|all) inputs? after) )")+seconds+
            QStringLiteral(R"( (?:s|seconds?) (?:should be|to be|to happen) (.+?) (later|earlier)(?: again)?$)"));
        if (const auto m=moveAfter.match(text);m.hasMatch()) {
            const auto quantity=m.captured(2);
            static const QRegularExpression numeric(R"(^([0-9]{1,4}(?:\.[0-9]{1,3})?) (ms|milliseconds?|s|seconds?)$)");
            static const QRegularExpression fifth(R"(^(?:a |one |1 )?(?:fifth|5th) of (?:a|one|1) second$)");
            const QString dir=m.captured(3)=="earlier"?QStringLiteral(" earlier by "):QStringLiteral(" later by ");
            if (numeric.match(quantity).hasMatch())
                return ParseLegacyIntent("shift inputs after "+m.captured(1)+" seconds"+dir+quantity,problem);
            if (fifth.match(quantity).hasMatch())
                return ParseLegacyIntent("shift inputs after "+m.captured(1)+" seconds"+dir+"0.2 seconds",problem);
        }
        static const auto eraseAt=QRegularExpression(QStringLiteral(R"(^(?:remove|delete) (?:the )?input events? exactly at )")+seconds+QStringLiteral(R"((?: ?(?:s|seconds?))?$)"));
        static const auto eraseAtLeading=QRegularExpression(QStringLiteral(R"(^at )")+seconds+QStringLiteral(R"((?: ?(?:s|seconds?))?\s*,? clear (?:the |my )?inputs on that tick$)"));
        for (const auto *form : {&eraseAt,&eraseAtLeading})
            if (const auto m=form->match(text);m.hasMatch())
                return ParseLegacyIntent("delete the inputs at "+m.captured(1)+" seconds",problem);
        static const auto inputPress=QRegularExpression(QStringLiteral(R"(^put (?:a )?press of (left|right|up|down) at )")+seconds+
            QStringLiteral(R"((?: ?(?:s|seconds?))?(?: on (?:the )?(?:race )?clock)?$)"));
        if (const auto m=inputPress.match(text);m.hasMatch())
            return ParseLegacyIntent("press "+m.captured(1)+" at "+m.captured(2)+" seconds",problem);
        static const auto startSteering=QRegularExpression(QStringLiteral(R"(^(?:i want to )?(?:start|begin) steering (left|right) at )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)$)"));
        if (const auto m=startSteering.match(text);m.hasMatch())
            return ParseLegacyIntent("press "+m.captured(1)+" at "+m.captured(2)+" seconds",problem);
        static const auto dialSteer=QRegularExpression(QStringLiteral(R"(^(?:put|set) (?:my |the )?steer (?:back )?to (-?(?:\d{1,2},\d{3}|\d{1,5})) at )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)$)"));
        if (const auto m=dialSteer.match(text);m.hasMatch()) {
            auto amount=m.captured(1);amount.remove(u',');
            return ParseLegacyIntent("change the steer at "+m.captured(2)+" seconds to "+amount,problem);
        }
        static const auto steer=QRegularExpression(QStringLiteral(R"(^(?:make (?:the |my )?steering input|(?:that |the |my )?steer) at )")+seconds+
            QStringLiteral(R"( ?(?:s|seconds?)? (?:equal to|should be) (-?(?:\d{1,2},\d{3}|\d{1,5}))(?: instead)?$)"));
        if (const auto m=steer.match(text);m.hasMatch()) {
            auto amount=m.captured(2);amount.remove(u',');
            return ParseLegacyIntent("change the steer at "+m.captured(1)+" seconds to "+amount,problem);
        }
    }
    return {};
}

static std::optional<LocalIntent> ConversationalReadback(const QString &text) {
    // Read the data the speaker named, rather than opening a pane or
    // changing the selected value. Saved runs and current inputs are not
    // the same thing as the current search winner.
    if (text.contains(QLatin1String("saved"))) {
        static const QRegularExpression saved(R"(^(?:show me|list|read back) (?:the )?(?:runs|results) (?:(?:we|i) (?:have )?saved|(?:we|i)'ve saved)$)");
        if (saved.match(text).hasMatch()) return LocalIntent{A::HistoryList};
    }
    if (text.contains(QLatin1String("search"))) {
        static const QRegularExpression setup(R"(^(?:(?:what have i configured|read back my setup) for (?:this|the current) search|what settings did i choose for this search)$)");
        static const QRegularExpression strategy(R"(^(?:how is the (?:current|active) search strategy set up|read back (?:my |the )?active strategy(?:'s)? settings)(?: right now)?$)");
        if (setup.match(text).hasMatch()) return LocalIntent{A::SetupSummary};
        // The native route reads the active strategy, not Tree specifically.
        // Leave named inactive-strategy requests unhandled.
        if (strategy.match(text).hasMatch()) return LocalIntent{A::StrategySettings};
    }
    if (text.contains(QLatin1String("condition"))) {
        static const QRegularExpression selected(R"(^(?:which|what) condition (?:script|expression) is (?:active|selected|in use)(?: right now)?$)");
        if (selected.match(text).hasMatch()) return LocalIntent{A::ConditionRead};
    }
    if (text.contains(QLatin1String("pass"))) {
        static const QRegularExpression passList(R"(^(?:read back|list|show me) (?:every|each|all) (?:input )?pass(?:es)? in (?:this|the current|my) setup$)");
        static const QRegularExpression passHelp(R"(^(?:how can i talk to you about (?:my |the )?pass list|show me (?:some )?voice examples for (?:the )?passes)$)");
        if (passList.match(text).hasMatch()) return LocalIntent{A::PassesAll};
        if (passHelp.match(text).hasMatch()) return LocalIntent{A::ExamplesAbout,QStringLiteral("passes")};
    }
    if (text.contains(QLatin1String("history"))) {
        static const QRegularExpression listedHistory(R"(^(?:what (?:runs|results) are saved in history|which (?:runs|results) are already in history|show me (?:the )?runs (?:we(?: have|'ve)|i(?: have|'ve)) saved in history)$)");
        if (listedHistory.match(text).hasMatch()) return LocalIntent{A::HistoryList};
    }
    if (text.contains(QLatin1String("telemetry")) || text.contains(QLatin1String("the car doing"))) {
        static const QRegularExpression telemetry(R"(^(?:read (?:me )?(?:the )?telemetry at (?:this|the current) (?:game )?tick|what(?: is|'s) (?:the |my )?car doing right (?:here|now))$)");
        if (telemetry.match(text).hasMatch()) return LocalIntent{A::Telemetry};
    }
    if(text.contains(QLatin1String("replay")) || text.contains(QLatin1String("the run"))) {
        static const QRegularExpression clock(R"(^(?:where(?: is|'s) (?:the |my )?cursor on (?:the |my )?replay timeline|read off (?:the |my )?(?:current )?replay time|what time am i looking at in (?:the |my )?run)$)");
        if (clock.match(text).hasMatch()) return LocalIntent{A::Clock};
    }
    if(text.contains(QLatin1String("strategy")) || text.contains(QLatin1String("algorithm"))) {
        static const QRegularExpression options(R"(^(?:what are (?:my |the )?choices for (?:a |the )?search strategy|list (?:the )?available search algorithms|tell me which strategy types i can pick)$)");
        if (options.match(text).hasMatch()) return LocalIntent{A::OptionsList,QStringLiteral("strategies")};
    }
    if(text.contains(QLatin1String("tas"))) {
        static const QRegularExpression list(R"(^(?:which tas runs do i have on (?:this|the) map|what tas projects are here)$)");
        if (list.match(text).hasMatch()) return LocalIntent{A::TasList};
    }
    if(text.contains(QLatin1String("input"))) {
        static const QRegularExpression base(R"(^what(?: is|'s) in (?:the |my )?base input script$)");
        if (base.match(text).hasMatch()) return LocalIntent{A::Inputs};
        static const QRegularExpression stretch(R"(^(?:read (?:me )?|show me )?(?:the |my )?inputs in (?:the )?(one|[0-9]{1,6}(?:\.[0-9]{1,3})?)[ -]to[ -](one|[0-9]{1,6}(?:\.[0-9]{1,3})?)[ -]second stretch$)");
        if (const auto m=stretch.match(text);m.hasMatch()) {
            QString problem;
            return ParseLegacyIntent("show inputs between "+SpokenNumber(m.captured(1))+" and "+SpokenNumber(m.captured(2))+" seconds",problem);
        }
        static const QString n=QStringLiteral(R"((\d{1,6}(?:\.\d{1,3})?))");
        static const auto read=QRegularExpression(QStringLiteral(R"(^(?:which inputs land from|read me (?:the )?inputs in (?:the )?|what changes between) )").trimmed()+
            QStringLiteral(" ?")+n+QStringLiteral(R"( ?(?:s|seconds?)? (?:to|through|and) )")+n+
            QStringLiteral(R"( ?(?:s|seconds?)?(?: stretch| in (?:the )?input script)?$)"));
        if (const auto m=read.match(text);m.hasMatch()) {
            QString problem;
            return ParseLegacyIntent("show inputs between "+m.captured(1)+" and "+m.captured(2)+" seconds",problem);
        }
    }
    if (text.contains(QLatin1String("result")) && (text.contains(QLatin1String("folder")) ||
        text.contains(QLatin1String("go")) || text.contains(QLatin1String("saved")))) {
        static const QRegularExpression folder(R"(^(?:which (?:folder|directory) (?:are (?:the |my )?(?:search )?results (?:going|saved) (?:into|in|to)|is (?:being )?used to save (?:the |my )?(?:search )?results)|(?:what|which) (?:search )?results? (?:folder|directory) is (?:currently )?selected|(?:tell me )?where (?:do (?:the |these |my )?(?:search )?results go(?: by default)?|(?:the |my )?(?:search )?results are going|would (?:this|the|my) run(?:'s)? results? be saved))$)");
        if (folder.match(text).hasMatch()) return LocalIntent{A::ResultsFolder};
    }
    if (text.contains(QLatin1String("pass")) || text.contains(QLatin1String("modifier")) ||
        (text.contains(QLatin1String("reads")) && text.contains(QLatin1String("channel")))) {
        static const QRegularExpression chosen(R"(^(?:(?:talk me through|describe(?: (?:the )?(?:effect|settings) of)?|read me (?:the )?settings on|give me (?:the )?details for) (?:the |my )?(?:pass (?:number )?([a-z0-9 -]{1,22})|([a-z0-9 -]{1,22}) pass)|(?:tell me what|what is|what does) (?:the |my )?([a-z0-9 -]{1,22}) pass (?:actually )?(?:doing|changes?|modifies|edits)|which inputs can pass (?:number )?([a-z0-9 -]{1,22}) (?:modify|change|write))$)");
        if (const auto m=chosen.match(text);m.hasMatch())
            for (int i=1;i<=4;++i)
                if (const int index=SpokenPassIndex(m.captured(i));index) return LocalIntent{A::PassDescribe,{},index};
        static const QRegularExpression all(R"(^(?:which passes are in (?:this|the|my) setup|read back (?:the |my )?(?:current )?passes|what modifiers (?:am i|are we) using)$)");
        if (all.match(text).hasMatch()) return LocalIntent{A::PassesAll};
        static const QRegularExpression reading(R"(^(?:which (?:passes|modifiers) (?:actually )?read|what in (?:this|the|my) setup reads) (?:the |my )?(steering|brake|gas|acceleration)(?: inputs?| channel)?$)");
        if (const auto m=reading.match(text);m.hasMatch()) {
            const auto channel=m.captured(1);
            LocalIntent intent{A::PassList,channel};
            intent.predicate.access=ModifierAccess::Reads;
            intent.predicate.channel=channel=="steering"?ModifierChannel::Steering:channel=="brake"?ModifierChannel::Brake:
                                     channel=="gas"?ModifierChannel::Gas:ModifierChannel::Accelerate;
            return intent;
        }
    }
    if (text.contains(QLatin1String("strategy"))) {
        static const QRegularExpression strategy(R"(^(?:how(?: is|'s) (?:my|the|this) (?:search )?strategy (?:configured|set up)(?: right now)?|read back (?:my|the) (?:selected |active )?strategy(?:'s)? settings|describe how (?:this|the|my) (?:search )?strategy is set up|what(?: is|'s) configured on (?:the |my )?strategy page)$)");
        if (strategy.match(text).hasMatch()) return LocalIntent{A::StrategySettings};
    }
    if (text.contains(QLatin1String("condition")) || text.contains(QLatin1String("rules"))) {
        static const QRegularExpression condition(R"(^(?:what rules are filtering (?:the|these|my) attempts|read back (?:the |my )?condition (?:i|we) already have|show me (?:the |my )?active condition(?: rule)?|can i see (?:the |my )?condition without editing it)$)");
        if (condition.match(text).hasMatch()) return LocalIntent{A::ConditionRead};
    }
    return {};
}

// A handful of phrases explicitly switch *off* one in-app function,
// rather than retract some action previously asked for. All other
// negation, conditional scoping and withdrawal still take the old guard.
static std::optional<LocalIntent> ScopedOffWording(const QString &raw, QString &problem) {
    if (raw.contains(QLatin1String("build on"),Qt::CaseInsensitive)) {
        static const QRegularExpression off(R"(^(?:i (?:don't|do not) want to build on (?:each|every) (?:new )?best)(?: this time)?$)");
        if (off.match(language::NormalizeSpoken(raw)).hasMatch())
            return ParseLegacyIntent(QStringLiteral("set strategy option build on each new best to off"),problem);
    }
    if (raw.contains(QLatin1String("attempt ping"),Qt::CaseInsensitive)) {
        static const QRegularExpression cancel(R"(^i (?:don't|do not) need (?:that |the |my )?attempt ping anymore$)");
        if (cancel.match(language::NormalizeSpoken(raw)).hasMatch()) return LocalIntent{A::RemoveAttemptAlert};
    }
    if (raw.contains(QLatin1String("evaluation"),Qt::CaseInsensitive)) {
        static const QRegularExpression cancelBase(R"(^(?:i (?:don't|do not) need (?:that |the |my )?base evaluation\s*,?\s+cancel it|call off (?:that |the )?base(?:-only| only)? evaluation)$)");
        if (cancelBase.match(language::NormalizeSpoken(raw)).hasMatch())
            return LocalIntent{A::CancelEvaluation};
    }
    if (raw.contains(QLatin1String("brake"),Qt::CaseInsensitive)) {
        const auto text=language::NormalizeSpoken(raw);
        static const QRegularExpression preserveAcceleration(R"(^leave acceleration alone\s*[,;]\s*(?:switch|turn) off (?:the )?(?:brake (?:changing|writing) passes|passes that (?:change|modify|write) brake(?: inputs?)?)$)");
        if (preserveAcceleration.match(text).hasMatch()) {
            problem=QStringLiteral("A pass can change both brake and acceleration. I can't preserve acceleration while disabling its brake changes. Nothing changed.");
            return {};
        }
        static const QRegularExpression brake(R"(^(?:turn off anything that can (?:write to|modify|change) (?:the |my )?brake inputs|i (?:don't|do not) want any active pass (?:editing|changing|writing|modifying) (?:the |my )?brakes?)$)");
        if (brake.match(text).hasMatch())
            return ParseLegacyIntent(QStringLiteral("disable all passes that modify brake inputs"),problem);
    }
    if (raw.contains(QLatin1String("preview"),Qt::CaseInsensitive)) {
        const auto text=language::NormalizeSpoken(raw);
        static const QRegularExpression off(R"(^(?:(?:don't|do not) (?:show|display) (?:the |my )?(?:live )?attempt previews?|(?:hide|stop displaying) (?:the |my )?(?:live )?(?:search )?attempt previews?|no more live (?:attempt )?previews\s*[,;]?\s+turn them off)$)");
        if (off.match(text).hasMatch()) return LocalIntent{A::PreviewAttempts,{},0};
    }
    return {};
}

static std::optional<LocalIntent> ConversationalSearch(const QString &text, QString &problem) {
    if (text.contains(QLatin1String("seeds")) || text.contains(QLatin1String("seed "))) {
        static const QRegularExpression seed(R"(^(?:give me fresh (?:pass )?seeds whenever (?:i|we) start(?: (?:the |my )?search)?|shuffle (?:the |my )?(?:pass )?seeds? each time (?:the |my )?search launches)$)");
        if (seed.match(text).hasMatch()) return LocalIntent{A::RandomizeSeeds,{},1};
    }
    if (text.contains(QLatin1String("cpu"))) {
        static const QRegularExpression contrast(R"(^keep (?:the |my )?gpu out of this (?:one|1|search)[,;]? (?:and )?cpu only$)");
        if (contrast.match(text).hasMatch()) return LocalIntent{A::UseCpu};
        static const QRegularExpression cpuOnly(R"(^(?:only (?:my |the )?cpu should be searching|search only on (?:my |the )?cpu)$)");
        if (cpuOnly.match(text).hasMatch()) return LocalIntent{A::UseCpu};
        static const QRegularExpression workers(R"(^(?:(?:my |the )?search should use ([0-9]{1,4}) cpu workers(?:\s*,?\s+not [0-9]{1,4})?|it should be ([0-9]{1,4}) cores that are used for (?:my |the )?cpu search)$)");
        if (const auto m=workers.match(text);m.hasMatch())
            if (const auto n=(m.captured(1).isEmpty()?m.captured(2):m.captured(1)).toInt();n>0)
                return LocalIntent{A::CpuWorkers,{},n};
    }
    if (text.contains(QLatin1String("best")) || text.contains(QLatin1String("latest improvement"))) {
        static const QRegularExpression build(R"(^(?:base each attempt on (?:the )?latest improvement|enable building on each new best|i want (?:the |my )?search to build on its best result)$)");
        if (build.match(text).hasMatch()) return LocalIntent{A::BuildOnBest,{},1};
    }
    if (text.contains(QLatin1String("restart")) || text.startsWith(QLatin1String("cycle the search")) ||
        text.contains(QLatin1String("start a new search cycle"))) {
        static const QRegularExpression restart(R"(^(?:cycle (?:the |my )?search every|make (?:the |my )?auto ?restart timer|do (?:a )?fresh restart after every) (\d{1,4}) (s|seconds?|min|minutes?|h|hours?)(?: of searching)?$)");
        if (const auto m=restart.match(text);m.hasMatch()) {
            const auto unit=m.captured(2);
            return ParseLegacyIntent("restart the search every "+m.captured(1)+
                (unit.startsWith("m")?" minutes":unit.startsWith("h")?" hours":" seconds"),problem);
        }
        static const QRegularExpression noRestarts(R"(^(?:let (?:the |my )?search keep running without restarting|disable (?:the |my )?restart rules(?: for me)?|no auto ?restarts?)$)");
        if (noRestarts.match(text).hasMatch()) return LocalIntent{A::RestartsOff};
        static const QRegularExpression disableRestarts(R"(^(?:my search should not restart by itself|change (?:my |the )?automatic restarts? to be off|i want (?:my |the )?auto ?restart back to disabled|it should just keep going without auto ?restarts?)$)");
        if (disableRestarts.match(text).hasMatch()) return LocalIntent{A::RestartsOff};
        static const QRegularExpression goalRule(R"(^(?:(?:my |the )?search should restart when (?:my |the )?best (?:gets to|reaches)|i want (?:my |the )?restart back at (?:a )?best score of|it should restart again if (?:my |the )?best reaches) (-?[0-9]{1,8}(?:\.[0-9]{1,6})?)$)");
        static const QRegularExpression goalThen(R"(^as soon as (?:the |my )?best reaches (-?[0-9]{1,8}(?:\.[0-9]{1,6})?)[,;]? start a new search cycle$)");
        for (const auto *form : {&goalRule,&goalThen})
            if (const auto m=form->match(text);m.hasMatch())
                return ParseLegacyIntent("restart when the best reaches "+m.captured(1),problem);

        static const QRegularExpression attemptRule(R"(^(?:(?:set (?:my |the )?restart limit to|each search restart should get|(?:my |the )?search should restart after|put (?:my |the )?restart back at|i want a fresh restart once (?:my |the )?search has done) ([a-z0-9 -]{1,30}) (?:attempts|iterations|tries))$)");
        if (const auto m=attemptRule.match(text);m.hasMatch()) {
            bool ok=false;
            const auto count=SpokenNumber(m.captured(1)).toInt(&ok);
            if (ok && count>=1 && count<=999999999) return LocalIntent{A::RestartAfterAttempts,{},count};
            problem=QStringLiteral("Use a positive whole number of attempts. Nothing changed.");
            return {};
        }
        // Only a named stall rule or an interval explicitly without progress.
        // Never reinterpret a periodic timer as a stall timer, or fire a
        // restart immediately when the user gives a future condition.
        static const QRegularExpression stallRule(R"(^(?:if (?:the |my )?best (?:has not|hasn't|did not) improved for ([a-z0-9. -]{1,36})\s*[,]?\s+restart|(?:my |the )?search should restart (?:if|when) there is no improvement for ([a-z0-9. -]{1,36})|(?:put|set|change) (?:my |the )?(?:no-improvement|no improvement|stall) restart (?:back at|to be|to|at) ([a-z0-9. -]{1,36})|i want it to restart after (?:my |the )?best (?:did not|has not|hasn't) improve for ([a-z0-9. -]{1,36}))$)");
        if (const auto m=stallRule.match(text);m.hasMatch()) {
            QString duration;
            for (int i=1;i<=4;++i)
                if (!m.captured(i).isEmpty()) duration=m.captured(i).trimmed();
            static const QRegularExpression units(R"(^([a-z0-9. -]{1,22}?) (seconds?|minutes?|hours?)( and a half)?$)");
            const auto unit=units.match(duration);
            if (unit.hasMatch()) {
                const auto amount=unit.captured(1);
                bool ok=true;
                const auto n=amount=="a" || amount=="an" ? 1.0 : SpokenNumber(amount).toDouble(&ok);
                const auto u=unit.captured(2);
                const int scale=u.startsWith(u'h')?3600:u.startsWith(u'm')?60:1;
                const double elapsed=(n + (unit.captured(3).isEmpty()?0.0:0.5))*scale;
                if (ok && std::isfinite(elapsed) && elapsed>=10 && elapsed<100*3600 &&
                    std::abs(std::round(elapsed)-elapsed)<1e-8)
                    return LocalIntent{A::RestartOnStall,{},int(std::round(elapsed))};
            }
            problem=QStringLiteral("Use a stall interval from 10 seconds to 99 hours. Nothing changed.");
            return {};
        }
    }
    if (text.contains(QLatin1String("simulate")) || text.contains(QLatin1String("search window"))) {
        static const QRegularExpression horizon(R"(^(?:only simulate out to|end (?:the |my )?search window at) (\d{1,6}(?:\.\d{1,3})?)\s*(?:s|seconds?)?(?: on (?:the )?race clock)?$)");
        if (const auto m=horizon.match(text);m.hasMatch())
            return ParseLegacyIntent("set search end to "+m.captured(1)+" seconds",problem);
    }
    if ((text.contains(QLatin1String("best")) || text.contains(QLatin1String("winn"))) &&
        (text.contains(QLatin1String("base")) || text.contains(QLatin1String("starting inputs")))) {
        static const QRegularExpression adopt(R"(^(?:(?:promote|make|use|take|keep) (?:the |this |my |those )?(?:(?:current |search )?winner|winning (?:run|attempt|inputs)|(?:current )?best(?: search)? (?:result|inputs)) (?:as |to |for |in )?(?:the |my )?(?:new )?(?:base(?: run| inputs)?|starting inputs)|replace (?:the |my )?base(?: inputs)? with (?:the |my )?(?:current )?best inputs)$)");
        if (adopt.match(text).hasMatch()) return LocalIntent{A::KeepBest};
    }
    if (text.contains(QLatin1String("condition"))) {
        static const QRegularExpression clear(R"(^(?:i want (?:the |my )?search to have no conditions|wipe (?:the |my )?(?:current )?condition rules|clear (?:every|all) conditions?|remove (?:the |my )?conditions altogether)$)");
        if (clear.match(text).hasMatch()) return LocalIntent{A::ConditionClear};
    }
    if (text.contains(QLatin1String("preview"))) {
        static const QRegularExpression live(R"(^(?:show|display|enable) (?:the |my )?live (?:search )?attempt previews?(?: while (?:it searches|the search runs))?$)");
        if (live.match(text).hasMatch()) return LocalIntent{A::PreviewAttempts,{},1};
    }
    if (text.contains(QLatin1String("pass"))) {
        static const QRegularExpression setOne(R"(^(?:uncheck (?:the |my )?([a-z0-9 -]{1,22}) pass|leave (?:the |my )?pass in (?:the |my )?list\s*,?\s*(?:but )?deactivate (?:pass )?(?:number )?([a-z0-9 -]{1,22})|(?:the |my )?([a-z0-9 -]{1,22}) pass should be disabled)$)");
        if (const auto m=setOne.match(text);m.hasMatch())
            for (int i=1;i<=3;++i)
                if(const auto index=SpokenPassIndex(m.captured(i));index) return LocalIntent{A::PassSetOne,QStringLiteral("off"),index};
    }
    if (text.contains(QLatin1String("jump")) || text.contains(QLatin1String("where i was"))) {
        static const QRegularExpression back(R"(^(?:take me back to (?:my previous jump|where i was)|back to (?:the )?time i was at before i jumped|undo my last jump)$)");
        if (back.match(text).hasMatch()) return LocalIntent{A::JumpBack};
    }
    if (text.contains(QLatin1String("cpu")) && text.contains(QLatin1String("workers"))) {
        static const QRegularExpression workers(R"(^(?:(?:my |the )?(?:optimized )?cpu should use (.{1,24}?) workers|put (?:my |the )?cpu back to (.{1,24}?) workers|(?:i want |i need )?(?:my |the )?(?:optimized )?cpu search to use (.{1,24}?) workers|i said [a-z0-9 -]{1,24} workers but i mean (.{1,24}?) cpu workers)$)");
        if (const auto m=workers.match(text);m.hasMatch()) {
            for(int i=1;i<=4;++i) {
                if(m.captured(i).isEmpty())continue;
                bool okay=false;
                const auto n=SpokenNumber(m.captured(i)).toInt(&okay);
                if (okay && n>=1 && n<=256) return LocalIntent{A::CpuWorkers,{},n};
            }
        }
    }
    if (text.startsWith(QLatin1String("put ")) && text.contains(QLatin1String("target on "))) {
        static const QRegularExpression target(R"(^(?:put) (?:my |the )?(?:search )?target (?:back )?on (velocity|speed)(?: instead| again)?$)");
        if (target.match(text).hasMatch()) return LocalIntent{A::SetTarget,QStringLiteral("velocity")};
    }
    if (text.contains(QLatin1String("base")) || text.contains(QLatin1String("unchanged")) ||
        text.contains(QLatin1String("unmodified"))) {
        static const QRegularExpression evaluate(R"(^(?:(?:evaluate|rescore|score) (?:just )?(?:the |my |our |this )?(?:base(?: run| inputs)?|unchanged (?:run|input script|inputs)|unmodified (?:run|input script|inputs))(?: again)?|measure (?:the )?(?:current )?base inputs|run (?:a )?base evaluation before we search|do another base only evaluation|test (?:the |my |our )?base against (?:the )?current target)$)");
        if (evaluate.match(text).hasMatch()) return LocalIntent{A::EvaluateBase};
    }
    if (text.contains(QLatin1String("cpu"))) {
        static const QRegularExpression backend(R"(^(?:switch (?:the |my )?(?:sim(?:ulation)? |search )?backend to (?:the )?optimi[sz]ed cpu|use (?:the )?fast cpu engine rather than (?:the )?reference cpu(?: engine)?|give me (?:the )?optimi[sz]ed cpu (?:backend|engine)|(?:my|the) (?:search )?backend should be optimi[sz]ed cpu(?: again)?|put (?:the |my )?search back on optimi[sz]ed cpu(?:,? not (?:the )?reference(?: cpu)?)?)$)");
        if (backend.match(text).hasMatch())
            return ParseLegacyIntent(QStringLiteral("use the optimized cpu simulation"),problem);
    }
    return {};
}

// Distinguish the caller's object as well as the verb: clipboard vs
// export, the selected result vs its Base, and a panel vs the whole app.
// The anchored forms intentionally don't discard a second instruction.
static std::optional<LocalIntent> ConversationalWorkflow(const QString &text, QString &problem) {
    if (text.contains(QLatin1String("history"))) {
        static const QRegularExpression adopt(R"(^(?:take|use) (?:the )?inputs (?:from|of) (?:this|the selected) history (?:row|result|run) as (?:my|the) base(?: inputs)?$)");
        if (adopt.match(text).hasMatch()) return LocalIntent{A::HistoryKeep};
        static const QRegularExpression restore(R"(^(?:make (?:my|the) setup match (?:the )?highlighted history result|use (?:my|the) selected history result(?:'s)? settings again)$)");
        if (restore.match(text).hasMatch()) return LocalIntent{A::UseHistorySetup};
        static const QRegularExpression hide(R"(^hide (?:the )?history(?: pane| panel)?[,;]? (?:and )?leave (?:the )?rest open$)");
        if (hide.match(text).hasMatch()) return LocalIntent{A::HidePanel,QStringLiteral("history")};
    }
    if (text.contains(QLatin1String("panel"))) {
        static const QRegularExpression raceOnly(R"(^(?:give me|show me|show) (?:the )?race view without (?:any |the )?panels$)");
        if (raceOnly.match(text).hasMatch()) return LocalIntent{A::HideAllPanels,{},1};
        static const QRegularExpression reset(R"(^(?:put (?:all |all of )?(?:the |my )?panels back where they started|restore (?:the |my )?default panel layout)$)");
        if (reset.match(text).hasMatch()) return LocalIntent{A::ResetLayout};
    }
    if (text.contains(QLatin1String("clipboard"))) {
        static const QRegularExpression settings(R"(^(?:put|copy) (?:this|the current|my) setup(?:'s)? settings code (?:on|to|onto) (?:the |my )?clipboard$)");
        static const QRegularExpression winner(R"(^(?:give me|put|copy) (?:the |my )?(?:winning|best) inputs (?:on|to|onto) (?:the |my )?clipboard$)");
        if (settings.match(text).hasMatch()) return LocalIntent{A::CopySettingsCode};
        if (winner.match(text).hasMatch()) return LocalIntent{A::CopyBest};
    }
    if (text.contains(QLatin1String("setup"))) {
        static const QRegularExpression load(R"(^(?:use|load|apply) (?:my |the )?saved setup (?:called|named) ([a-z0-9][a-z0-9 ()+/'-]{0,39})$)");
        if (const auto m=load.match(text);m.hasMatch()) {
            static const QRegularExpression target(R"(\b(?:in|into|on|for) (?:another|a different|(?:the |my )?(?:next|previous|last|current|other|new)) tab\b)");
            if (!target.match(m.captured(1)).hasMatch())
                return LocalIntent{A::SetupUse,m.captured(1)};
        }
    }
    if (text.contains(QLatin1String("run")) || text.contains(QLatin1String("tab"))) {
        static const QRegularExpression cloneTab(R"(^(?:clone|duplicate) (?:the )?tab i(?:'m| am) (?:working in|using right now)$)");
        if (cloneTab.match(text).hasMatch()) return LocalIntent{A::TabDuplicate};
        static const QRegularExpression nameRun(R"(^(?:give (?:my|this|the current) run the name|name (?:my|this|the current) tas) ([a-z0-9][a-z0-9 ()+/'-]{0,39})$)");
        if (const auto m=nameRun.match(text);m.hasMatch())
            return LocalIntent{A::TasRename,m.captured(1)};
        static const QRegularExpression guided(R"(^(?:take me (?:into|to)|open) (?:the )?a12 guided (?:first|1st) run$)");
        if (guided.match(text).hasMatch()) return LocalIntent{A::OpenFirstRun};
    }
    if (text.contains(QLatin1String("camera"))) {
        static const QRegularExpression far(R"(^(?:go back|switch back|return) to (?:the |my )?far camera (?:for my race|in (?:the |my )?replay|preset)$)");
        if (far.match(text).hasMatch()) return LocalIntent{A::Camera,{},1};
    }
    if (text.contains(QLatin1String("eco mode"))) {
        static const QRegularExpression eco(R"(^(enable|disable) (?:the )?low[ -]power eco mode$)");
        if (const auto m=eco.match(text);m.hasMatch())
            return ParseLegacyIntent(m.captured(1)==QLatin1String("enable")?"turn on eco mode":"turn off eco mode",problem);
    }
    if (text.contains(QLatin1String("seconds"))) {
        static const QRegularExpression asSeconds(R"(^(?:display|show) (?:the )?time(?: values| labels)? (?:as|in) seconds[,;]? (?:and )?not ticks$)");
        if (asSeconds.match(text).hasMatch()) return LocalIntent{A::TimeUnit,QStringLiteral("seconds")};
    }
    if (text.contains(QLatin1String("manual control"))) {
        static const QRegularExpression stop(R"(^let go of manual control and return to (?:the |my )?replay$)");
        if (stop.match(text).hasMatch()) return LocalIntent{A::DriveStop};
    }
    if (text.contains(QLatin1String("take over"))) {
        static const QRegularExpression drive(R"(^(?:let me |i want to )take over and drive (?:the |my )?car$)");
        if (drive.match(text).hasMatch()) return LocalIntent{A::DriveStart};
    }
    if (text.contains(QLatin1String("line"))) {
        static const QRegularExpression trajectory(R"(^(?:draw|show) (?:me )?the line (?:this|the current) run took$)");
        if (trajectory.match(text).hasMatch()) return LocalIntent{A::Trajectory,{},1};
    }
    if (text.contains(QLatin1String("video export"))) {
        static const QRegularExpression video(R"(^(?:bring up|open|show) (?:the )?video export (?:dialog|window)$)");
        if (video.match(text).hasMatch()) return LocalIntent{A::VideoExport};
    }
    if (text.contains(QLatin1String("voice command help"))) {
        static const QRegularExpression help(R"(^(?:show me|open|read) (?:the )?voice command help$)");
        if (help.match(text).hasMatch()) return LocalIntent{A::Help};
    }
    if (text.contains(QLatin1String("ping"))) {
        static const QRegularExpression onBest(R"(^ping (?:me )?(?:whenever|every time) (?:the|my|this) search finds (?:a better run|an improvement|a new best)$)");
        if (onBest.match(text).hasMatch()) return LocalIntent{A::ImprovementSound,QStringLiteral("every")};
    }
    if (text.contains(QLatin1String("voice edit")) || text.contains(QLatin1String("edit i")) ||
        text.contains(QLatin1String("voice change"))) {
        static const QRegularExpression redo(R"(^(?:put back|redo) (?:the |my )?(?:voice )?(?:edit|change) i (?:just )?undid$)");
        if (redo.match(text).hasMatch() && text.contains(QLatin1String("voice")))
            return LocalIntent{A::RedoVoiceEdit};
    }
    if (text.contains(QLatin1String("pass list"))) {
        static const QRegularExpression undo(R"(^(?:roll|take|put) (?:the |my )?pass list back (?:one|1) edit$)");
        if (undo.match(text).hasMatch()) return LocalIntent{A::PassUndo};
    }
    return {};
}

// "passes 2 and 5", "passes 2, 5" and "passes 2 5" name two passes; only a range word makes a range ("2 to 5",
// "between 2 and 5", "2-5", "2..5"). The range frame reads all of them, so a list that leaves passes out between its
// two numbers must not reach it. `canonical` is the frame's own reading, "disable passes 2 to 5".
static bool SkipsListedPasses(const QString &raw, const QString &canonical) {
    static const QRegularExpression bounds(R"(passes (\d+) to (\d+)$)");
    const auto read=bounds.match(canonical);
    if(!read.hasMatch() || read.captured(2).toInt()<=read.captured(1).toInt()+1) return false;
    static const QRegularExpression signs(QStringLiteral("\\d\\s*(?:-|\u2013|\u2014|\\.{2,}|\u2026)\\s*\\d"));
    static const QRegularExpression words(R"(\d(?:st|nd|rd|th)?\b[^0-9]*\b(?:to|through|thru|until|till)\b[^0-9]*\d|\bbetween\b[^0-9]*\d)");
    return !signs.match(raw).hasMatch() && !words.match(language::PrepareSpoken(raw).toLower()).hasMatch();
}

static std::optional<LocalIntent> ParseLocalIntentOnce(const QString &raw, QString &problem) {
    if(raw.size()>256||raw.contains(u'\n')||raw.contains(u'\r')||raw.contains(QChar::Null)||
       raw.contains(QChar::LineSeparator)||raw.contains(QChar::ParagraphSeparator))
        return ParseLegacyIntent(raw,problem);
    QString offProblem;
    if(auto off=ScopedOffWording(raw,offProblem)) return off;
    if(!offProblem.isEmpty()) { problem=offProblem; return {}; }
    // Fully specified strategy contrast is a setting only; don't treat
    // arbitrary "instead of" speech as permission to discard a clause.
    if (raw.contains(QLatin1String("instead of"),Qt::CaseInsensitive)) {
        static const QRegularExpression tree(R"(^(?:i want|use|switch to) tree search instead of basic(?: brute ?force)?$)");
        if (tree.match(language::NormalizeSpoken(raw)).hasMatch())
            return ParseLegacyIntent(QStringLiteral("set strategy to tree search"),problem);
    }
    // Explicitly choosing a displayed car instead of the winner is not
    // withdrawing the request. Bind this complete contrast, not "instead of"
    // as a general license to discard its second half.
    if (raw.contains(QLatin1String("instead of"),Qt::CaseInsensitive)) {
        static const QRegularExpression showPreferred(R"(^(?:please )?(?:select|show|view) (?:the |my )?(base|comparison) (?:car|run) instead of (?:the )?winner[.!]?$)",QRegularExpression::CaseInsensitiveOption);
        if (const auto m=showPreferred.match(raw.trimmed());m.hasMatch())
            return LocalIntent{A::SelectRun,m.captured(1).toLower()};
    }
    static const QRegularExpression retract(R"(\b(?:do not|don't|never mind|forget (?:it|that)|cancel that|instead of|what if|suppose|what would happen if|do not actually)\b)",QRegularExpression::CaseInsensitiveOption);
    if(retract.match(raw).hasMatch()) {problem=QStringLiteral("Nothing changed.");return {};}
    // These are only read paths. Resolve an actual question about what
    // would be displayed before rejecting hypothetical change requests.
    if(raw.startsWith(QLatin1String("where would "),Qt::CaseInsensitive) &&
       raw.contains(QLatin1String("result"),Qt::CaseInsensitive))
        if(auto read=ConversationalReadback(language::NormalizeSpoken(raw))) return read;
    // "leave automatic restarts on", "keep it as it is", "hold on": nothing to change.
    static const QRegularExpression keep(R"(^\W*(?:(?:just\s+)?(?:leave|keep)\b.*\b(?:on|enabled|running|as (?:it|they) (?:is|are)|as is|alone|the same|like (?:that|this|it is))|hold on|hang on|one (?:sec|second|moment))\W*$)",QRegularExpression::CaseInsensitiveOption);
    if(keep.match(raw).hasMatch()) {problem=QStringLiteral("Nothing changed.");return {};}
    // Talking about a command is not asking for it: what it would do, what
    // might happen, what the user was about to do.
    if (raw.startsWith(QLatin1String("from "),Qt::CaseInsensitive) &&
        raw.contains(QLatin1String("passes may edit"),Qt::CaseInsensitive)) {
        const auto text=language::NormalizeSpoken(raw);
        if (auto window=ConversationalPassWindow(text,problem)) return window;
        if (!problem.isEmpty()) return {};
    }
    static const QRegularExpression hypothetical(R"(\b(?:would|will|could|might) (?:it|that|this|they|disabling|enabling|removing|adding|deleting|changing|switching|turning|stopping|starting)\b(?! be possible| be ok| be okay| be alright)|\bi(?: was| am|'m| m) (?:about|going|planning|meaning) to\b|\bi (?:almost|nearly|wanted to|thought about|was thinking)\b|\b(?:might|maybe|perhaps)\b|\bmay\b(?! i\b| we\b))",QRegularExpression::CaseInsensitiveOption);
    if(hypothetical.match(raw).hasMatch()) {problem=QStringLiteral("That sounds like a question about the command, not a request. Nothing changed.");return {};}
    // A command word asking which one ("Undo which pass edit?") is a question back.
    static const QRegularExpression askWhich(R"(^(?:undo|delete|remove|disable|enable|rename|open|close|move|copy|duplicate|reset|set|change|switch|use|start|stop) .*\b(?:which|what)\b.*\?\s*$)",QRegularExpression::CaseInsensitiveOption);
    if(askWhich.match(raw.trimmed()).hasMatch()) {problem=QStringLiteral("Which one? Say it with its number or name.");return {};}
    // A question back about the argument ("compare with which replay?", "list the passes for, uh, what control?").
    static const QRegularExpression askBack(R"(\S\s.*\b(?:which|what)\s+\w+(?:\s+number)?\s*\?\s*$)",QRegularExpression::CaseInsensitiveOption);
    if(askBack.match(raw.trimmed()).hasMatch()) {problem=QStringLiteral("Which one? Say it with its number or name.");return {};}
    // Trailing off ("Go to checkpoint...") is still thinking.
    if(raw.contains(QLatin1String("...")) || raw.contains(QChar(0x2026))) {problem=QStringLiteral("It sounds unfinished. Say the whole request.");return {};}
    // A request that stops on a connector is unfinished ("enable passes 2 to").
    static const QRegularExpression dangling(R"((?:^|\s)(?:to|from|until|till|at|by|as|called|named|into|onto|between|and|through|of|with|the|a|an|for|be|about|my|your|our|its|than|number|which|whose|new|current|so i can|so that|that i|that s|that is|where i)\s*[.,!]*$)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression question(R"(^(?:what|where|which|how|who|when)\b|\?\s*$)",QRegularExpression::CaseInsensitiveOption);
    if(dangling.match(raw.trimmed()).hasMatch() && !question.match(raw.trimmed()).hasMatch()) {problem=QStringLiteral("It sounds unfinished. Say the whole request.");return {};}
    // "undo the last", "go to the previous", "where are": the thing itself is missing.
    static const QRegularExpression noObject(R"(\b(?:undo|redo|delete|remove|reset|restore|go to|jump to|skip to|open|show|select|use|copy|export|close)\s+(?:the\s+|my\s+)?(?:very\s+)?(?:last|previous|first)\W*$|^\W*(?:where|what|which|how)\s+(?:are|is|am)\W*$)",QRegularExpression::CaseInsensitiveOption);
    if(noObject.match(raw.trimmed()).hasMatch()) {problem=QStringLiteral("It sounds unfinished. Say the whole request.");return {};}
    // The value itself is missing: "go to checkpoint", "remove pass", "switch to tab", "the map named?", "the tab that's",
    // "the one in", "tell me what pass".
    static const QRegularExpression noValue(R"(\b(?:go to|jump to|skip to|seek to|switch to|select|remove|delete|describe|reset|enable|disable|move)\s+(?:the\s+)?(?:checkpoint|cp|tab|pass|result|history result|input)\W*$|\b(?:number|named|called|titled)\s*\?\s*$|\b(?:that'?s|thats|the one (?:in|on|at|from|with))\W*$|\b(?:tell me|show me|let me know)\s+(?:what|which)\s+\w+\W*$)",QRegularExpression::CaseInsensitiveOption);
    if(noValue.match(raw.trimmed()).hasMatch()) {problem=QStringLiteral("Which one? Say it with its number or name.");return {};}
    // Two commands, or nothing to point at: ask back.
    static const QRegularExpression stepNoCount(R"(^\W*(?:(?:uh|um|ok|okay|so)\W+)?step (?:back|backward|backwards|forward|ahead)\W*$)",QRegularExpression::CaseInsensitiveOption);
    if(stepNoCount.match(raw).hasMatch()) {problem=QStringLiteral("How many ticks? Nothing changed.");return {};}
    // "do it again": redo the last change, or repeat the last command? "where was I": the clock, or go back there?
    static const QRegularExpression twoWays(R"(^\W*(?:(?:please|ok|okay|now)\W+)?(?:do (?:it|that|this) again|again)(?:\W+please)?\W*$|^\W*(?:so\s+)?where was i(?:\s+at)?\W*$)",QRegularExpression::CaseInsensitiveOption);
    if(twoWays.match(raw).hasMatch()) {
        problem=raw.contains(QLatin1String("where"),Qt::CaseInsensitive)
            ? QStringLiteral("Show where you are, or go back there? Say the command. Nothing changed.")
            : QStringLiteral("Redo the last change, or something else? Say the command. Nothing changed.");
        return {};}
    static const QRegularExpression startRun(R"(\bstart (?:the|my|this) run\b)",QRegularExpression::CaseInsensitiveOption);
    if(startRun.match(raw).hasMatch()) {problem=QStringLiteral("Start the search, or play the run? Nothing changed.");return {};}
    static const QRegularExpression pointer(R"(\b(?:to|in|from|with|for) (?:that|this) one\b|\bwhat is it doing\b|\bwhat's it doing\b)",QRegularExpression::CaseInsensitiveOption);
    if(pointer.match(raw).hasMatch()) {problem=QStringLiteral("Which one? Say it with its number or name.");return {};}
    static const QRegularExpression politeStart(R"(^(?:would you|could you|can you|please |(?:okay|ok|well|um|uh)[, ]|i(?:'d| would) like (?:you )?to |i (?:need|want) (?:you )?to |let's ))",QRegularExpression::CaseInsensitiveOption);
    const auto spoken=language::NormalizeSpoken(raw);
    // Set the *selection* to a named run, not the contents of Base. Keep
    // "make the selected history result the base" in the explicit adopt frame.
    if (spoken.contains(QLatin1String("selected run"))) {
        static const QRegularExpression selection(R"(^(?:change|set|switch) (?:my |the )?(?:currently )?selected run (?:to|over to) (?:be )?(?:the )?(base|comparison|preview) run$)");
        if (const auto m=selection.match(spoken);m.hasMatch())
            return LocalIntent{A::SelectRun,m.captured(1)};
    }
    if (spoken.contains(QLatin1String("base")) || spoken.contains(QLatin1String("comparison"))) {
        // Replay presentation only; leave adopting/copying inputs to the
        // separate explicit searches/History actions.
        static const QRegularExpression shownRun(R"(^(?:switch (?:the |my )?displayed (?:run|car) back to|(?:my |the )?displayed (?:run|car) should be|go back to showing|i want (?:the |my )?car i see to be|select) (?:the |my )?(base|comparison)(?: (?:run|car|ghost))?(?: in the viewer| again| instead of the winner)?$)");
        if (const auto m=shownRun.match(spoken);m.hasMatch())
            return LocalIntent{A::SelectRun,m.captured(1)};
    }
    if (spoken.contains(QLatin1String("history"))) {
        static const QRegularExpression historySetup(R"(^(?:restore (?:the )?settings from (?:this|the|my) selected history (?:row|result|run)|my setup should be the one (?:of|from) (?:this|the) selected history (?:row|result|run)|change (?:my |the )?(?:search )?setup back to the one saved on (?:this|the selected) history (?:row|result|run)|i want the setup from (?:this|the|my) selected history (?:row|result|run) to be the current (?:one|1))$)");
        if (historySetup.match(spoken).hasMatch()) return LocalIntent{A::UseHistorySetup};
        // Every pattern binds one numbered row in History, never a search
        // group or the best result of the current search.
        static const QRegularExpression historyRow(R"(^(?:pick the ([a-z0-9 -]{1,20}) row in history|(?:my |the )?selected history result should be (?:number )?([a-z0-9 -]{1,20})|change (?:my |the )?history selection to (?:be )?(?:the )?([a-z0-9 -]{1,20}) result|go back to (?:my |the )?([a-z0-9 -]{1,20}) saved history row|i want (?:my |the )?history result ([a-z0-9 -]{1,20}) to be selected again)$)");
        if (const auto m=historyRow.match(spoken);m.hasMatch()) {
            for (int i=1;i<=5;++i)
                if (const int n=SpokenPassIndex(m.captured(i));n)
                    return LocalIntent{A::HistorySelect,{},n};
        }
    }
    if (spoken.contains(QLatin1String(" tab"))) {
        // "the one called X" identifies an existing tab. An actual name
        // change says "tab name"; "to be" is the copula, not name text.
        static const QRegularExpression tabSelection(R"(^(?:change|set|switch) (?:my |the )?(?:current |active |selected )?tab (?:to|over to) (?:be )?(?:the )?(?:one|tab) (?:called|named|titled) ([a-z0-9][a-z0-9 ()+/'-]{0,39})$)");
        static const QRegularExpression tabLabel(R"(^(?:change|set|update) (?:my |the )?(?:current |active |selected |this )?tab(?:'s)? name (?:to|as) (?:be )?([a-z0-9][a-z0-9 ()+/'-]{0,39})$)");
        static const QRegularExpression ambiguousTab(R"(^(?:change|set) (?:my |the )?(?:current |active |selected )?tab to (?:be )?(?:the )?[a-z0-9][a-z0-9 ()+/'-]{0,39}$)");
        if (const auto m=tabSelection.match(spoken);m.hasMatch())
            return LocalIntent{A::TabByName,m.captured(1).trimmed()};
        if (const auto m=tabLabel.match(spoken);m.hasMatch())
            return LocalIntent{A::TabRename,m.captured(1).trimmed()};
        static const QRegularExpression explicitLabel(R"(^(?:i want ([a-z0-9][a-z0-9 ()+/'-]{0,39}) on this tab(?:'s)? label|(?:my|this) tab should be (?:called|named) ([a-z0-9][a-z0-9 ()+/'-]{0,39})|put (?:my|the|this) tab name back to ([a-z0-9][a-z0-9 ()+/'-]{0,39})|i want the name of this tab to be ([a-z0-9][a-z0-9 ()+/'-]{0,39}))$)");
        if (const auto m=explicitLabel.match(spoken);m.hasMatch())
            for (int i=1;i<=4;++i)
                if (!m.captured(i).isEmpty()) return LocalIntent{A::TabRename,m.captured(i).trimmed()};
        static const QRegularExpression namedFocus(R"(^(?:(?:put me on|go back to) (?:my |the )?tab (?:named|called) ([a-z0-9][a-z0-9 ()+/'-]{0,39}?)(?: again)?|find (?:my |the )?tab (?:called|named) ([a-z0-9][a-z0-9 ()+/'-]{0,39}?) and focus it|i want (?:my |the )?([a-z0-9][a-z0-9 ()+/'-]{0,39}?) tab to be active|go back to (?:my |the )?([a-z0-9][a-z0-9 ()+/'-]{0,39}?) tab)$)");
        if (const auto m=namedFocus.match(spoken);m.hasMatch()) {
            // "Go back to the previous/last tab" identifies an ordering,
            // not a tab name. Leave it to the existing tab navigation.
            static const QRegularExpression ordering(R"(^(?:first|last|next|previous|prior|preceding|other|current|active|following|this|that|[0-9]+(?:st|nd|rd|th)?)$)");
            for (int i=1;i<=4;++i) {
                const auto name=m.captured(i).trimmed();
                if (!name.isEmpty() && (i!=4 || !ordering.match(name).hasMatch()))
                    return LocalIntent{A::TabByName,name};
            }
        }
        if (ambiguousTab.match(spoken).hasMatch()) {
            problem=QStringLiteral("Switch to a tab, or rename the current one? Nothing changed.");
            return {};
        }
    }
    if (spoken.contains(QLatin1String("times normal"))) {
        static const QRegularExpression relativeToNormal(R"(^(?:set (?:my |the )?(?:playback|replay) (?:speed )?to|play(?: (?:it|the replay))? at) ([0-9]{1,2}(?:\.[0-9]{1,4})?|\.[0-9]{1,4}) times normal(?: speed)?$)");
        if (const auto m=relativeToNormal.match(spoken);m.hasMatch())
            return ParseLegacyIntent(QStringLiteral("speed ")+m.captured(1)+"x",problem);
    }
    if (spoken.contains(QLatin1String("manual driving"))) {
        static const QRegularExpression stopDrive(R"(^(?:end|finish|stop) (?:my |the |this )?manual driving session$)");
        if (stopDrive.match(spoken).hasMatch()) return LocalIntent{A::DriveStop};
    }
    if (spoken.contains(QLatin1String("drawings")) || spoken.contains(QLatin1String("whiteboard"))) {
        static const QRegularExpression hideDrawings(R"(^(?:take (?:my |the )?whiteboard marks out of view|(?:my |the )?drawings should not be visible on (?:the |my )?map|put (?:my |the )?whiteboard marks back to hidden|i want to not see (?:my |the )?drawings for now)$)");
        if (hideDrawings.match(spoken).hasMatch()) return LocalIntent{A::DrawingsVisible,{},0};
    }
    if ((spoken.contains(QLatin1String("half")) || spoken.contains(QLatin1String("quarter"))) &&
        spoken.contains(QLatin1String("speed"))) {
        // Normal is the reference rate here, not a competing request for 1x.
        // Qualify the entire viewer action before reading its factor.
        static const QRegularExpression speedFraction(R"(^(?:(?:i want |i would like )?(?:(?:it|the replay|playback) to )?play(?: (?:it|the replay|this run|the run|back))?(?: again| back)? at|(?:set|change) (?:the )?(?:playback |replay )?speed to) (?:a |one )?(half|quarter)(?: of)?(?: the)?(?: normal| regular| full)? speed$)");
        if (const auto m=speedFraction.match(spoken);m.hasMatch())
            return LocalIntent{A::Speed,{},0,m.captured(1)==QLatin1String("half")?0.5:0.25};
    }
    // Explicit, polarity-bearing domain frames must precede unrestricted
    // option/locator slots. Match the whole observation, not a bag of words:
    // "where are results stored?" is not permission to change the folder.
    static const QRegularExpression onBest(R"(^(?:build on (?:each|every) (?:new )?best)(?: (?:from now on|from here on))?$)");
    static const QRegularExpression pickFolder(R"(^(?:let me (?:choose|pick)|choose|pick) where (?:my |the )?results (?:are|should be|will be) (?:stored|saved)$)");
    static const QRegularExpression saveUnder(R"(^save (?:this|the|my) setup under (?:the name )?([a-z0-9][a-z0-9 -]{0,40})$)");
    if(onBest.match(spoken).hasMatch()) return ParseLegacyIntent(QStringLiteral("turn on build on best"),problem);
    if(pickFolder.match(spoken).hasMatch()) return ParseLegacyIntent(QStringLiteral("choose the results folder"),problem);
    if(const auto m=saveUnder.match(raw.trimmed().toLower());m.hasMatch() && !m.captured(1).contains(QRegularExpression(QStringLiteral(R"(\b(?:if|unless|but|and|then|except|instead)\b)"))))
        return ParseLegacyIntent(QStringLiteral("save this setup as ")+m.captured(1),problem);
    if (spoken.contains(QLatin1String("history"))) {
        static const QRegularExpression historyPane(R"(^(?:get (?:my |the )?history (?:pane|panel) back|(?:my |the )?history (?:panel|pane) should be visible|change (?:my |the )?history (?:panel|pane) to be open|have (?:my |the )?history open again)$)");
        if (historyPane.match(spoken).hasMatch()) return LocalIntent{A::ShowPanel,QStringLiteral("history")};
    }
    if (spoken.contains(QLatin1String("far")) && spoken.contains(QLatin1String("camera"))) {
        static const QRegularExpression farPreset(R"(^(?:pull back to (?:the |my )?far camera preset|(?:my |the )?camera should be (?:the )?far (?:one|1|preset))$)");
        if (farPreset.match(spoken).hasMatch()) return LocalIntent{A::Camera,{},1};
    }
    if (spoken.contains(QLatin1String("comparison")) || spoken.contains(QLatin1String("comparing against"))) {
        static const QRegularExpression removeGhost(R"(^(?:get (?:the |my )?comparison ghost off (?:the |my )?track|take out (?:the |my )?replay i was comparing against)$)");
        if (removeGhost.match(spoken).hasMatch()) return LocalIntent{A::RemoveComparison};
    }
    if (spoken.contains(QLatin1String("packs"))) {
        static const QRegularExpression packs(R"(^(?:let me choose (?:the )?(?:game |trackmania )?packs (?:directory|folder)|open (?:the )?folder picker for (?:the )?(?:game |trackmania )?packs)$)");
        if (packs.match(spoken).hasMatch()) return LocalIntent{A::PacksPicker};
    }
    if (spoken.contains(QLatin1String("highlight"))) {
        static const QRegularExpression still(R"(^switch to still highlights for (?:the |my )?action cue$)");
        if (still.match(spoken).hasMatch()) return LocalIntent{A::CueMode,{},1};
    }
    if (spoken.contains(QLatin1String("input")) &&
        (spoken.startsWith(QLatin1String("save ")) || spoken.startsWith(QLatin1String("export ")))) {
        static const QRegularExpression exportNamed(R"(^(?:save (?:the |my )?winning inputs with (?:the )?label|export (?:my |the )?top input script under (?:the )?name) ([a-z0-9][a-z0-9 ()+/'-]{0,39})$)");
        if (const auto m=exportNamed.match(spoken);m.hasMatch()) return LocalIntent{A::ExportBest,m.captured(1).trimmed()};
    }
    if (spoken.contains(QLatin1String("adaptive escalation"))) {
        static const QRegularExpression explainAdaptive(R"(^(?:what does adaptive escalation actually do|tell me what adaptive escalation means here)$)");
        if (explainAdaptive.match(spoken).hasMatch()) return LocalIntent{A::Explain,QStringLiteral("adaptive escalation")};
    }
    if (spoken==QLatin1String("describe how this track is laid out") || spoken==QLatin1String("give me an overview of the course"))
        return LocalIntent{A::InspectLayout};
    if (spoken==QLatin1String("see it run")) return LocalIntent{A::Play};
    if (spoken==QLatin1String("call off the search")) return LocalIntent{A::Stop};
    if (spoken==QLatin1String("are we still searching or not")) return LocalIntent{A::Search};
    if (spoken==QLatin1String("what else is open in this session")) return LocalIntent{A::Tabs};
    if (spoken==QLatin1String("can i get a fresh tab")) return LocalIntent{A::TabNew};
    if (spoken==QLatin1String("undo the change you just made")) return LocalIntent{A::UndoVoiceEdit};
    if (spoken.contains(QLatin1String("undid"))) {
        // The native action checks the top redo entry is a voice edit in
        // this tab. It never substitutes a human edit or a different tab.
        static const QRegularExpression redoClosed(R"(^(?:(?:put|bring) back (?:(?:the |my )?(?:voice )?(?:edit|change) (?:that )?|what )i just undid|(?:restore|redo) (?:the |my )?(?:voice )?(?:edit|change) (?:that )?i just undid)$)");
        if (redoClosed.match(spoken).hasMatch()) return LocalIntent{A::RedoVoiceEdit};
    }
    if (spoken==QLatin1String("tell me about this track's checkpoints")) return LocalIntent{A::Checkpoints};
    if (spoken==QLatin1String("all set start looking for improvements") ||
        spoken==QLatin1String("all set, start looking for improvements")) return LocalIntent{A::Start};
    if (auto read=ConversationalReadback(spoken)) return read;
    if (auto surface=ConversationalWorkflow(spoken,problem)) return surface;
    if (auto edits=ConversationalPassEdits(spoken,problem)) return edits;
    if (auto tas=ConversationalTasEdits(spoken,problem)) return tas;
    if (auto window=ConversationalPassWindow(spoken,problem)) return window;
    if (auto timeline=ConversationalTimeline(spoken,problem)) return timeline;
    if (auto search=ConversationalSearch(spoken,problem)) return search;
    auto existing = ParseLegacyIntent(politeStart.match(raw.trimmed()).hasMatch()?spoken:raw,problem);
#ifdef FV_PARSE_MEMO
    if (fvoice::OutOfWork()) { problem = QString::fromLatin1(fvoice::kTooMuchWork); return {}; }
#endif
    // Recognizers punctuate pauses ("the completed history, result"): when
    // the raw words match nothing, the same words without a comma between two
    // words get the same grammar before the guards below judge the sentence.
    // (Commas inside numbers stay.)
    if(!existing && problem==kNoLocalMatch) {
        static const QRegularExpression pauseComma(QStringLiteral(R"((?<=[A-Za-z]),(?= [A-Za-z]))"));
        QString plain=raw;plain.remove(pauseComma);
        QString again;
        if(plain!=raw) if(auto repaired=ParseLegacyIntent(plain,again)){existing=repaired;problem.clear();}
    }
    // A name/explanation is an open text slot, not a way to swallow
    // unexecuted second commands or speculative conditions. Legitimate
    // registered ordered actions are already represented structurally.
    // A deliberate question or refusal from the authoritative grammar stands
    // when the normalized words get it too: the rewrite layers below repair
    // wording and values, they never answer a question the grammar asked the
    // user ("all passes?", "pause or stop?").
    if(!existing && DecisiveProblem(problem)) {
        QString again;
        if(auto normalized=ParseLegacyIntent(spoken,again)){problem.clear();return normalized;}
        if(DecisiveProblem(again)){problem=again;return {};}
    }
    const bool isBroad=existing && (existing->action==A::Explain || existing->action==A::ExamplesAbout ||
                       existing->action==A::SetTarget || existing->action==A::SetStrategy);
    // Only these intents can use frames to settle arguments when the
    // authoritative grammar already produced a narrow command.
    const bool convention=existing && (existing->action==A::PassDisable || existing->action==A::PassEnable ||
                                      existing->action==A::PassList || existing->action==A::PassAdd);
    const auto frames=(!existing || isBroad || convention) ? language::MatchFrames(raw) : language::FrameMatch{};
    if(!existing && frames.id==QLatin1String("passes.set_range") && SkipsListedPasses(raw,frames.canonical)) {
        problem=QStringLiteral("Say one pass at a time, or a range such as “passes 2 to 5”. Nothing changed.");
        return {};
    }
    if(!existing && !frames.canonical.isEmpty()){
        QString detail;
        if(auto match=ParseLegacyIntent(frames.canonical,detail)){problem.clear();return match;}
    }
    static const QRegularExpression unboundOp(R"(\b(?:assuming|unless|maybe|perhaps|or (?:something|maybe|rather)|actually don.t|no wait|wait no|hold on|then|and (?:erase|delete|remove|disable|enable|launch|stop|start|select|open|close|move|reset|switch|change|set|save|export|copy))\b)");
    if(unboundOp.match(spoken).hasMatch() && !(existing && (existing->openedReplaySeek ||
       existing->passWindow || existing->replayFollowup!=LocalReplayFollowup::None))) {
        problem=existing && (existing->action==A::SetTarget||existing->action==A::SetStrategy||existing->action==A::SetOption)
            ?QStringLiteral("Give each setting change separately."):QStringLiteral("Give one unambiguous command. Nothing changed.");
        return {};
    }
    static const QRegularExpression leftover(R"(\b(?:then|instead|unless|except|or|and (?:remove|delete|start|stop|open|go|change|set|save|export))\b)");
    if(existing && (existing->action==A::SetTarget || existing->action==A::SetStrategy ||
                    existing->action==A::SetOption) && leftover.match(existing->argument).hasMatch()){
        problem=QStringLiteral("Give each setting change separately.");return {};
    }
    // A recognized native option-edit schema that failed value or pass
    // validation must not degrade into changing the *entire* strategy.
    static const QRegularExpression optionEdit(R"(^(?:set|change|switch) (?:the )?(?:strategy|target|pass [^ ]+) (?:option|parameter|setting) )");
    if(!existing && optionEdit.match(spoken).hasMatch()) {
        QString detail;
        auto typed=ParseLegacyIntent(spoken,detail);
        if(typed && typed->action==A::SetOption){problem.clear();return typed;}
        return {};
    }
    // Free phrasing: one frame can settle the arguments below; competing
    // frames ask rather than run an unmatched command.
    if(existing && !isBroad){
        if(convention && !frames.canonical.isEmpty()){
            QString detail;
            if(auto match=ParseLegacyIntent(frames.canonical,detail);match && match->action==existing->action){problem.clear();return match;}
        }
        return existing;
    }
    {
        if(!frames.canonical.isEmpty()){
            QString detail;
            if(auto match=ParseLegacyIntent(frames.canonical,detail)){problem.clear();return match;}
        }
        if(frames.competing.size()>1){
            problem=QStringLiteral("Did you mean ‘%1’ or ‘%2’? Nothing changed.").arg(frames.competing.at(0),frames.competing.at(1));
            return {};
        }
    }
    // A strategy or target name is matched against the live names later. A
    // rewrite may tidy the sentence around it, never change the name's words
    // ("basic brute force" must not become "basic search").
    const auto keepsName=[&](const std::optional<LocalIntent> &rewritten){
        if(!existing || !rewritten || rewritten->action!=existing->action ||
           (existing->action!=A::SetTarget && existing->action!=A::SetStrategy)) return true;
        const auto words=[](const QString &t){return t.toLower().split(QRegularExpression(QStringLiteral("[^a-z0-9.]+")),Qt::SkipEmptyParts).join(u' ');};
        return (u' '+words(spoken)+u' ').contains(u' '+words(rewritten->argument)+u' ');
    };
    const auto canonical=language::CanonicalCommand(spoken);
    if(canonical.isEmpty())return existing;
    // Strongest grounding: the unchanged authoritative command or a whole
    // slot grammar, before lexical catalog expansion. No arbitrary edits.
    if(canonical!=spoken || !existing){
        QString detail;if(auto match=ParseLegacyIntent(canonical,detail)){
            if(match->action!=A::Explain){if(!keepsName(match))return existing;problem.clear();return match;}
        }
    }
    const auto catalog=CatalogMatch(canonical);
    if(!catalog.isEmpty()) {QString detail;
        if(auto match=ParseLegacyIntent(catalog,detail)) {if(!keepsName(match))return existing;problem.clear();return match;}
    }
    const auto structured=language::CompileSemanticGoal(spoken);
    if(!structured.isEmpty()){
        QString detail;if(auto ir=ParseLegacyIntent(structured,detail)){if(!keepsName(ir))return existing;problem.clear();return ir;}
    }
    return existing;
}

// Spoken padding at either end ("okay so ...", "..., then", "..., cheers").
static QString TrimSpokenPadding(QString text) {
    static const QRegularExpression lead(R"(^\s*(?:ok(?:ay)?|right|alright|all right|so|um+|uh+|er+m?|hmm+|well|hey|now)\b[,\s]+)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tail(R"([,\s]+(?:then|cheers|mate|thanks|thank you|ta|please|now|ok|okay|yeah|right)\s*([.!?]*)\s*$)",QRegularExpression::CaseInsensitiveOption);
    for(int i=0;i<4;++i){
        const auto before=text;
        text.remove(lead);
        text.replace(tail,QStringLiteral("\\1"));
        if(text==before)break;
    }
    return text.trimmed();
}

// Another app or service ("open this map in my browser", "ping me on Discord"): ForeverTAS cannot do it there.
bool OtherAppRequest(const QString &spoken) {
    static const QRegularExpression otherApp(R"(\b(?:in|on|to|with|via|through|using|into|by)\s+(?:my\s+|the\s+|a\s+)?(?:web\s+)?(?:browser|discord|e-?mail|mail|phone|text message|sms|whatsapp|slack|teams|chrome|firefox|edge|youtube|google|twitter|spotify|steam|file explorer|windows explorer|finder|printer|calendar|notepad|excel|word)\b)",QRegularExpression::CaseInsensitiveOption);
    return otherApp.match(spoken).hasMatch();
}

// "yes, undo", "yeah, continue", "sure, go": a reply to a question that is not open (a card's answers come with
// their card). An affirmative and at most one more word is not a request; "yeah, enable build on best" is.
bool AffirmativeReply(const QString &spoken) {
    // An affirmation followed by at most one more word, or by nothing but a pronoun-object verb ("okay, undo that",
    // "yes, do it again", "sure, keep it", "fine, the second one"): a reply to a question that is not open.
    static const QRegularExpression reply(R"(^\W*(?:yes|yeah|yep|yup|sure|confirm(?:ed)?|correct|exactly|affirmative|fine|perfect|great|cool|sounds good|go ahead|go for it)\b[\s,.!-]*(\S+)?[\s.!?]*$|^\W*(?:yes|yeah|yep|yup|sure|ok|okay|alright|all right|fine|perfect|great|cool)\b[\s,.!-]+(?:the\s+)?\w+\s+one\W*$)",
                                          QRegularExpression::CaseInsensitiveOption);
    // An affirmation followed only by a generic pro-verb and pointers ("yes, do it again", "ok, go ahead", "sure, keep
    // that one", "fine, use it"): a reply. A specific command verb ("yep, redo it", "okay, undo that") is a request.
    static const QRegularExpression pronounReply(R"(^\W*(?:yes|yeah|yep|yup|sure|ok|okay|alright|all right|fine|perfect|great|cool|good|sounds good|go ahead|go for it|confirm(?:ed)?|correct|exactly)\b[\s,.!-]+(?:(?:then|please|now|again|just|and|it|that|this|them|those|one|the|first|second|third|last|other|earlier|same|do|keep|apply|run|use|go|ahead|for|works?|is|fine|good|ok|okay|with)\b[\s,.!-]*)+[?.!]*$)",
                                                 QRegularExpression::CaseInsensitiveOption);
    const QString t = spoken.trimmed();
    return reply.match(t).hasMatch() || pronounReply.match(t).hasMatch();
}

QString LocalSpokenStallRule(const QString &source) {
    if (source.size()>145 || source.contains(u'?') || source.contains(u'\n') || source.contains(u'\r') ||
        !(source.contains("without",Qt::CaseInsensitive) || source.contains("with no",Qt::CaseInsensitive)))
        return {};
    const auto text=language::NormalizeSpoken(source);
    // A named or elliptical search, a measured absence of progress,
    // and an explicit later restart. Not a periodic timer or a stop.
    static const QRegularExpression rule(R"(^(?:give (?:it|(?:the |my |this )?search)|if (?:it|(?:the |my |this )?search) goes|let (?:it|(?:the |my |this )?search) (?:go|run)(?: for)?) ([a-z0-9. -]{1,40}) (?:without (?:making )?(?:an? )?|with no )(?:improvement|gain|new best|progress)\s*[,;]?\s*(?:and )?(?:then )?(?:start over|restart(?: it| the search)?|start a new search cycle)$)");
    const auto m=rule.match(text);
    if (!m.hasMatch()) return {};
    const auto duration=m.captured(1);
    static const QRegularExpression quantity(R"(^([a-z0-9. -]{1,22}?)( and a half)? (seconds?|minutes?|hours?)( and a half)?$)");
    static const QRegularExpression half(R"(^half (?:a|an) (second|minute|hour)$)");
    const auto unit=quantity.match(duration);
    double amount=0.;
    QString scale;
    if (unit.hasMatch()) {
        auto n=unit.captured(1);
        bool ok=true;
        amount=n=="a" || n=="an" ? 1. : SpokenNumber(n).toDouble(&ok);
        if (!ok || (!unit.captured(2).isEmpty() && !unit.captured(4).isEmpty())) return {};
        if (!unit.captured(2).isEmpty() || !unit.captured(4).isEmpty()) amount+=.5;
        scale=unit.captured(3);
    } else if (const auto m=half.match(duration);m.hasMatch()) {
        amount=.5;
        scale=m.captured(1);
    } else return {};
    const double seconds=amount*(scale.startsWith(u'h')?3600:scale.startsWith(u'm')?60:1);
    if (!std::isfinite(seconds) || seconds<10. || seconds>=360000. ||
        std::abs(std::round(seconds)-seconds)>1e-8) return {};
    const auto time=QString::number(int(std::round(seconds)))+" seconds";
    return seconds<=9999. ? QStringLiteral("restart the search after ")+time+" without improvement"
                          : QStringLiteral("set stall restart to ")+time;
}

std::optional<LocalIntent> ParseLocalIntent(const QString &spokenRaw, QString &problem) {
    if(AffirmativeReply(spokenRaw)){problem=QStringLiteral("There is nothing to confirm. Say the command on its own.");return {};}
    if(OtherAppRequest(spokenRaw)){problem=QStringLiteral("ForeverTAS cannot do that in another app. Nothing changed.");return {};}
    // "turn pass 1 off just for the current run", "temporarily": a scope ForeverTAS cannot keep.
    static const QRegularExpression scoped(R"(\b(?:just|only)\s+for\s+(?:the\s+)?(?:current|this|next|one|a)\s+(?:run|attempt|attempts|search|tab|time|minute|while)\b|\btemporarily\b|\bfor\s+(?:the\s+)?next\s+\d+\s+(?:runs?|attempts?|minutes?|seconds?)\b)",QRegularExpression::CaseInsensitiveOption);
    if(scoped.match(spokenRaw).hasMatch()){problem=QStringLiteral("ForeverTAS cannot limit that to a time or a run. Nothing changed.");return {};}
    QString raw=TrimSpokenPadding(language::StripDiscourse(spokenRaw));
    if (const auto stall=LocalSpokenStallRule(raw);!stall.isEmpty()) raw=stall;
    // Explicit absolute input navigation wins over the broad "last" frame
    // (also used for "previous"). The shared normalizer grounds the whole
    // noun phrase, including "very last input change" and "latest input event".
    if(raw.contains(QLatin1String("input"),Qt::CaseInsensitive) &&
       language::NormalizeSpoken(raw)==QLatin1String("go to the last input"))return LocalIntent{A::InputJump,{},2};
    // Going to the history ("open / pull up / bring up / go to / switch to the history") is its panel; "show me / list
    // the history" lists the saved results.
    static const QRegularExpression toHistory(R"(^\W*(?:please\s+)?(?:open|open up|pull up|bring up|go to|go back to|switch to|take me to|jump to|head to)\s+(?:the\s+|my\s+|our\s+)?(?:search\s+)?history(?:\s+(?:tab|view|page|screen|section))?(?:\s+please)?[.!]?\s*$)",QRegularExpression::CaseInsensitiveOption);
    // An explicitly configured time-based restart is periodic (unlike the
    // ambiguous "restart after five minutes", which might mean on a stall).
    static const QRegularExpression configuredRestart(R"(^(?:(?:enable|set|turn on) (?:the )?)?(?:auto|automatic) restarts? after ([a-z0-9 -]+ (?:seconds?|minutes?|hours?))$)",QRegularExpression::CaseInsensitiveOption);
    if(const auto m=configuredRestart.match(raw.trimmed());m.hasMatch())
        raw=QStringLiteral("auto restart every ")+m.captured(1);
    if(toHistory.match(raw).hasMatch()) raw=QStringLiteral("show the history panel");  // not when trailing off ("...")
    // Listing passes by what they do: "which enabled passes read steering" (listing passes means the enabled ones),
    // "the steering-reading passes" = "the passes that read steering".
    static const QRegularExpression enabledPasses(R"(^(\W*(?:which|what|list|show(?:\s+me)?|display)\s+(?:the\s+|all\s+the\s+)?)(?:enabled|active|current|switched\s+on|turned\s+on)\s+(passes\b))",QRegularExpression::CaseInsensitiveOption);
    raw.replace(enabledPasses,QStringLiteral("\\1\\2"));
    static const QRegularExpression channelPasses(R"(\b(steering|brake|gas|acceleration)[\s-]+(read|writ|modify|chang)(?:ing|e|y)?\s+passes\b)",QRegularExpression::CaseInsensitiveOption);
    if(const auto m=channelPasses.match(raw);m.hasMatch()){
        const QString verb=m.captured(2).toLower()==QLatin1String("writ")?QStringLiteral("write"):m.captured(2).toLower()==QLatin1String("modify")?QStringLiteral("modify"):m.captured(2).toLower()==QLatin1String("chang")?QStringLiteral("change"):QStringLiteral("read");
        raw.replace(m.capturedStart(),m.capturedLength(),QStringLiteral("passes that %1 %2").arg(verb,m.captured(1).toLower()));
    }
    // A request that is only a time range of inputs ("inputs between 3 and 4 seconds", "and now inputs 8 to 10 s",
    // "the inputs from one point two to two seconds, uh") is the read "show inputs between".
    static const QRegularExpression inputsRange(R"(^\W*(?:(?:and|so|then|now|ok|okay|also|please)\s+)*(?:the\s+)?inputs?\s+(?:between\s+|from\s+)?([0-9]+(?:\.[0-9]+)?|\.[0-9]+)\s*(?:seconds?|secs?|s)?\s*(?:and|to|until|till|through|-)\s*([0-9]+(?:\.[0-9]+)?|\.[0-9]+)\s*(?:seconds?|secs?|s)?(?:[\s,]+(?:please|uh+|um+|thanks|thank you))*[\s.!]*$)",QRegularExpression::CaseInsensitiveOption);
    if(raw.contains(QLatin1String("input"),Qt::CaseInsensitive))
        if(const auto m=inputsRange.match(language::NormalizeSpoken(raw)); m.hasMatch()) raw=QStringLiteral("show inputs between %1 and %2 seconds").arg(QString::number(m.captured(1).toDouble()),QString::number(m.captured(2).toDouble()));
    // Self-corrections inside one command: "rename this tab to practice, no,
    // speed test" -> the repaired words (the later value wins); a retraction
    // ("..., no wait, forget it") repairs to nothing and is refused below.
    if (raw.contains(QLatin1String("sorry"),Qt::CaseInsensitive) && raw.contains(QLatin1String("pass"),Qt::CaseInsensitive)) {
        static const QRegularExpression correctedPass(R"(^(?:the |my )?([a-z0-9 -]{1,22}) pass\s*,?\s+sorry\s*,?\s+(?:the |my )?([a-z0-9 -]{1,22}) pass should be disabled$)");
        if (const auto m=correctedPass.match(language::NormalizeSpoken(raw));m.hasMatch() && SpokenPassIndex(m.captured(1)))
            if (const auto index=SpokenPassIndex(m.captured(2));index) return LocalIntent{A::PassSetOne,QStringLiteral("off"),index};
    }
    if (raw.contains(QLatin1String("but i mean"),Qt::CaseInsensitive) && raw.contains(QLatin1String("cpu"),Qt::CaseInsensitive))
        if (const auto fixed=ConversationalSearch(language::NormalizeSpoken(raw),problem);
            fixed && fixed->action==A::CpuWorkers) return fixed;
    static const QRegularExpression correction(R"((?:^|[,;.]\s*|\s)(?:no|i mean|sorry|actually|make that|or rather|rather|wait)\s*[,;]?\s+\S)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression openChoice(R"(\bor\b|\?)",QRegularExpression::CaseInsensitiveOption);
    if(correction.match(raw).hasMatch() && !openChoice.match(raw).hasMatch()){
        const auto repaired=RepairSpoken(raw);
        if(repaired.isEmpty()){problem=QStringLiteral("Cancelled. Nothing changed.");return {};}
        raw=repaired;
        raw.remove(QRegularExpression(QStringLiteral(R"(\s+([,.;!?]))")));
    }
    // The list of strategies asked in other words: "what are the strategy options", "what are the different ways it
    // can look for a result".
    static const QRegularExpression strategies(R"(^\W*(?:so\s+|ok\s+|okay\s+)?(?:what|which)\s+are\s+the\s+(?:(?:different\s+)?strategy\s+options|different\s+(?:ways|methods|strategies)\s+(?:it|the search|ForeverTAS)\s+can\s+(?:look|search)\s+for\s+a\s+result)(?:\s+then)?\W*$)",QRegularExpression::CaseInsensitiveOption);
    if(strategies.match(raw).hasMatch()) raw=QStringLiteral("which strategies are there");
    auto intent=ParseLocalIntentOnce(raw,problem);
    // One request, one argument: a seek target and an input time are written one way ("12.5s" = 12.5, "cp 3" =
    // checkpoint 3, "the end" = the finish; "0.80" = 0.8), so the same request always gives the same command.
    if(intent && intent->action==LocalAction::Seek) {
        QString a=intent->argument.trimmed();
        static const QRegularExpression seconds(R"(^(-?\d+(?:\.\d+)?)\s*(?:s|sec|secs|seconds?)$)");
        static const QRegularExpression cp(R"(^cp\s*(\d+)$)");
        static const QRegularExpression end(R"(^(?:the\s+)?end\s+of\s+the\s+(?:race|run)$)");
        if(const auto m=seconds.match(a);m.hasMatch())a=m.captured(1);
        else if(const auto m2=cp.match(a);m2.hasMatch())a=QStringLiteral("checkpoint ")+m2.captured(1);
        else if(end.match(a).hasMatch())a=QStringLiteral("finish");
        static const QRegularExpression endOfRace(R"(\bend\s+of\s+the\s+(?:race|run)\b)",QRegularExpression::CaseInsensitiveOption);
        if(a==QLatin1String("end") && endOfRace.match(raw).hasMatch()) a=QStringLiteral("finish");
        intent->argument=a;
    }
    if(intent && intent->action==LocalAction::SelectRun && intent->argument.trimmed().toLower()==QLatin1String("comparison car"))
        intent->argument=QStringLiteral("comparison");
    // An input time is written as the app's own frames write it: seconds with two decimals ("1.2" -> "1.20").
    if(intent && intent->action==LocalAction::AddInput) {
        static const QRegularExpression time(R"(^(\d+)(?:\.(\d{1,3}))?(?=\s))");
        QString a=intent->argument;
        if(const auto m=time.match(a);m.hasMatch()) {
            // A whole number is milliseconds in an input script (TMInterface: "1200 press up" is 1.2 s).
            const bool milliseconds=m.captured(2).isEmpty();
            const qint64 whole=m.captured(1).toLongLong();
            const QString frac=milliseconds ? QString::number(whole%1000).rightJustified(3,u'0')
                                            : m.captured(2).leftJustified(3,u'0');
            const QString shown=frac.endsWith(u'0')?frac.left(2):frac;
            a=(milliseconds ? QString::number(whole/1000) : m.captured(1))+QStringLiteral(".")+shown+a.mid(m.capturedEnd());
        }
        intent->argument=a;
    }
    // A run is named by its name: "the car state of the base run" names a view of a run, not a run.
    if(intent && intent->action==LocalAction::SelectRun) {
        static const QRegularExpression described(R"(\b(?:of|for|with|and|state|stats|trajectory|speed|camera|inputs?|ghost)\b)",QRegularExpression::CaseInsensitiveOption);
        if(described.match(intent->argument).hasMatch()){problem=QStringLiteral("Which run? Say base, current or comparison. Nothing changed.");return {};}
    }
    // A free-text value keeps only what names it: a topic loses leading filler ("about, wait, tabs") and a trailing
    // "for me, slowly"; a name said twice is one name ("rename this tab to final run, yeah, final run"). Names keep
    // their own words ("like a boss").
    if(intent && (intent->action==LocalAction::Explain||intent->action==LocalAction::ExamplesAbout||
                  intent->action==LocalAction::TabRename||intent->action==LocalAction::SetupSave)) {
        QString a=intent->argument.simplified();
        const bool topic=intent->action==LocalAction::Explain||intent->action==LocalAction::ExamplesAbout;
        if(topic) {
            static const QRegularExpression leading(R"(^(?:(?:wait|uh+|um+|er+|hmm+|so|i mean|sorry|well)\s+)+)",QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression trailing(R"((?:[\s,]+(?:for me|please|slowly|quickly|now|thanks|thank you|again))+[\s,.]*$)",QRegularExpression::CaseInsensitiveOption);
            a.remove(leading);
            a.remove(trailing);
        }
        static const QRegularExpression twice(R"(^(.{2,}?)\s+(?:(?:yeah|yes|i mean|uh+|um+|sorry|no)\s+)?\1$)",QRegularExpression::CaseInsensitiveOption);
        if(const auto m=twice.match(a);m.hasMatch())a=m.captured(1);
        a=a.simplified();
        if(!a.isEmpty())intent->argument=a;
    }
    // Help is about ForeverTAS: every word of the topic is a word of the help
    // ("how do I repair a car engine" is not a help request).
    // "help me choose that folder" asks for the action, not for help about it.
    if(intent && intent->action==LocalAction::Explain && intent->argument.trimmed().toLower().startsWith(QLatin1String("me "))) {
        problem=QStringLiteral("Say the command itself. Nothing changed.");
        return {};
    }
    // Help is about ForeverTAS only, and talking about a command is not asking for it.
    if(intent && (intent->action==LocalAction::Explain||intent->action==LocalAction::ExamplesAbout||intent->action==LocalAction::Help||
                  intent->action==LocalAction::Available)) {
        static const QRegularExpression elsewhere(R"(\b(?:source code|code behind|the code of|real car|real life|in real|manual car|google|youtube|another app|other app|other apps|another program|windows help|the word|driver'?s licen[cs]e)\b)");
        static const QRegularExpression meta(R"(\b(?:talking about|referring to|was saying|i meant)\b)");
        const auto said = raw.toLower();
        if(elsewhere.match(said).hasMatch()) {problem=QStringLiteral("That is not about ForeverTAS. Nothing changed.");return {};}
        if(meta.match(said).hasMatch()) {problem=QStringLiteral("Say the command itself. Nothing changed.");return {};}
    }
    // Help answers one feature at a time: not everything, the whole manual, or a subject in general.
    if(intent && (intent->action==LocalAction::Explain||intent->action==LocalAction::ExamplesAbout||intent->action==LocalAction::Help)) {
        static const QRegularExpression openEnded(R"(\b(?:everything|anything|all about|all there is|every(?:thing)? (?:in|of) the|in general|the whole|the entire|the full|all of the|all the (?:help|docs|documentation|manual|pages|topics)|whole manual|entire manual|full manual|every page|every topic|cover to cover|read (?:me )?(?:out )?(?:the )?(?:manual|docs|documentation))\b)",QRegularExpression::CaseInsensitiveOption);
        if(openEnded.match(raw).hasMatch()) {problem=QStringLiteral("Ask about one feature at a time. Nothing changed.");return {};}
    }
    // "help the car accelerate": help to do something is not a help topic.
    if(intent && intent->action==LocalAction::Explain) {
        static const QRegularExpression helpDo(R"(^\s*help\s+(?:the|a|an|my|our|this|that|it|him|her|them|us)\b)");
        if(helpDo.match(raw.toLower()).hasMatch()) {problem=QStringLiteral("Say the command itself. Nothing changed.");return {};}
    }
    if(intent && intent->action==LocalAction::Explain) {
        // A feature question is one question: "explain how to rename a tas and
        // also beat this map" adds a request; "how do I improve / win / get
        // faster" asks for advice, which is not a ForeverTAS feature.
        static const QRegularExpression second(R"(\b(?:and also|and then|as well as|and after that)\b|\band\s+(?:also\s+)?(?:beat|win|drive|make|do|start|run|play|set|save|open|close|delete|remove|add|fix|finish)\b)");
        static const QRegularExpression advice(R"(^(?:i\s+|we\s+)?(?:improve|get better|get faster|be faster|go faster|win|beat|master|learn to|practi[sc]e|train|drive better|become)\b)");
        if(second.match(intent->argument.toLower()).hasMatch()) {problem=kAskOneThing;return {};}
        // An extra the answer cannot honour ("in 9000 words", "after 9000 seconds")
        // or a condition: not a plain feature question.
        static const QRegularExpression extra(R"(\d|\b(?:after|before|until|unless|when|whenever|if|seconds?|minutes?|words?|later|tomorrow)\b)");
        if(extra.match(intent->argument.toLower()).hasMatch()) {problem=QStringLiteral("Ask the question on its own. Nothing changed.");return {};}
        // "all those little input rules I have set up": the user's own state,
        // not a feature question; the matching list command answers that.
        static const QRegularExpression own(R"(\b(?:i have|i've|i had|i set|i made|i added|i saved|i've got|i got|my)\b)");
        if(own.match(intent->argument.toLower()).hasMatch()) {
            problem=QStringLiteral("Ask for the list itself (for example: list the passes). Nothing changed.");return {};}
        // "why I am slower", "whether this line is better": an analysis of the user's run, not a feature.
        static const QRegularExpression analysis(R"(^(?:why|whether|if)\b|\b(?:i am|i m|i'm|am i|i was|i lose|i lost|my driving|my line|my time|slower|faster than|better than|worse than)\b)");
        if(analysis.match(intent->argument.toLower()).hasMatch()) {
            problem=QStringLiteral("I can explain ForeverTAS features, not analyse a run. Nothing changed.");return {};}
        if(advice.match(intent->argument.toLower()).hasMatch()) {
            problem=QStringLiteral("I can explain ForeverTAS features, not give advice. Nothing changed.");return {};}
    }
    if(intent && (intent->action==LocalAction::Explain||intent->action==LocalAction::ExamplesAbout)) {
        static const QSet<QString> help=[]{
#ifdef FV_PARSE_MEMO
        const QtliteUncounted uncounted;
#endif
            QSet<QString> out;
            for(const auto &w:QString::fromLatin1(kHelpWords).split(u' ',Qt::SkipEmptyParts)) out.insert(w);
            for(const char *w:{"how","to","do","does","i","you","the","a","an","work","works","working","use","using","what","is","are",
                               "about","of","in","on","for","my","this","that","it","with","and","can","mean","means","me","its","there","here"})
                out.insert(QString::fromLatin1(w));
            return out;
        }();
        static const QSet<QString> filler{QStringLiteral("how"),QStringLiteral("to"),QStringLiteral("do"),QStringLiteral("does"),QStringLiteral("i"),
            QStringLiteral("you"),QStringLiteral("the"),QStringLiteral("a"),QStringLiteral("an"),QStringLiteral("it"),QStringLiteral("this"),QStringLiteral("that"),
            QStringLiteral("what"),QStringLiteral("is"),QStringLiteral("are"),QStringLiteral("me"),QStringLiteral("my"),QStringLiteral("work"),QStringLiteral("works")};
        static const QRegularExpression word(R"([a-z][a-z0-9]*)");
        bool topic=false;
        for(auto it=word.globalMatch(intent->argument.toLower());it.hasNext();) {
            auto w=it.next().captured(0);
            topic=topic||!filler.contains(w);
            if(!help.contains(w) && !(w.endsWith(u's') && help.contains(w.chopped(1)))) {
                problem=QStringLiteral("That is not something ForeverTAS has help for. Nothing changed.");
                return {};
            }
        }
        if(!topic){problem=QStringLiteral("Name what you want explained.");return {};}
    }
    // A spoken name is words, not a second request or a question ("speed test
    // and upload the replay", "me the search status for which").
    if(intent && (intent->action==LocalAction::TasRename||intent->action==LocalAction::TabRename||
                  intent->action==LocalAction::TabByName||intent->action==LocalAction::SetupSave||
                  intent->action==LocalAction::SetupUse||intent->action==LocalAction::SelectRun||
                  intent->action==LocalAction::ExportBest)) {
        if(intent->action==LocalAction::SetupUse||intent->action==LocalAction::SelectRun||intent->action==LocalAction::TabByName) {
            static const QRegularExpression pointer(R"(^(?:that|this|those|these)\s+)",QRegularExpression::CaseInsensitiveOption);
            intent->argument.remove(pointer);
        }
        static const QRegularExpression notName(R"(\b(?:in bold|in italics?|in caps|in capitals|in capital letters|underlined|in upper ?case|in lower ?case|tomorrow|tonight|today|yesterday|later|soon|every|daily|weekly|and|then|also|plus|but|or|which|what|who|where|me|um+|uh+|er|wait|sorry|forgot|forget|think|whatever|something|at|seconds?|minutes?|ms|before|after|for|i|you|it|cheers|please|thanks|mate|is|are|was|no|not|while|when|whenever|if|during|until|unless|because|selected|history|run's)\b|^(?:\d+(?:st|nd|rd|th)|first|second|third|fourth|fifth|last|next|previous|prior|preceding|other|this|that|this one|that one|the other one)$|\b\d+(?:st|nd|rd|th)\b|^tabs? \d+\b|[\\/:*<>|])",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression pathSpoken(R"([\\/:*<>|]|\?(?=\S))");
        if(notName.match(intent->argument).hasMatch() || pathSpoken.match(raw).hasMatch()) {problem=QStringLiteral("Say just the name. Nothing changed.");return {};}
        static const QRegularExpression placeholder(R"(^(?:(?:a|an|some|any|the|my|our|your|this|that)\s+)?(?:name|empty name|blank name|blank|empty|nothing|no name|setup|tab|run|one|thing)$|^(?:the|a|an|my|this|that|it|those|these)$)",QRegularExpression::CaseInsensitiveOption);
        if(intent->argument.trimmed().isEmpty() || placeholder.match(intent->argument.trimmed()).hasMatch()) {
            problem=QStringLiteral("Which name? Nothing changed.");return {};}
    }
    // "set the improvement sound to a sound": a placeholder is not one of its values (first, every, off).
    if(intent && intent->action==LocalAction::ImprovementSound) {
        static const QRegularExpression vague(R"(\b(?:to|as)\s+(?:a|an|some|any|that|this|the)\s+(?:sound|one|thing|value|setting|option)s?\b)",QRegularExpression::CaseInsensitiveOption);
        if(vague.match(raw).hasMatch()) {problem=QStringLiteral("Which sound: on the first improvement, on every improvement, or off?");return {};}
    }
    // "rewind 2": seconds or ticks? "restart the search after 2 minutes": every 2 minutes, or after 2 minutes without
    // improvement? A value without the word that says which is not taken.
    if(intent && (intent->action==LocalAction::Step || intent->action==LocalAction::Rewind)) {
        static const QRegularExpression bare(R"(^\W*(?:rewind|go back|jump back|skip back|fast forward)\s+[0-9.]+\W*$)",QRegularExpression::CaseInsensitiveOption);
        if(bare.match(raw.trimmed()).hasMatch()) {problem=QStringLiteral("How far: seconds or ticks? Nothing changed.");return {};}
    }
    if(intent && intent->action==LocalAction::RestartEvery) {
        static const QRegularExpression every(R"(\b(?:every|each|periodically|regularly|interval)\b)",QRegularExpression::CaseInsensitiveOption);
        if(!every.match(raw).hasMatch()) {problem=QStringLiteral("Restart every so often, or after some time without improvement? Nothing changed.");return {};}
    }
    // Voice commands run now: a request to do something later ("in five minutes delete ...", "... in an hour",
    // "once the search finishes, ...") is refused, never run at once.
    if(intent) {
        static const QRegularExpression later(R"(^\W*(?:in|within)\s+(?:a|an|\d+(?:\.\d+)?|a few|few|a couple of|couple of)\s+(?:seconds?|secs?|minutes?|mins?|hours?)\b\W*\S|\b(?:in|within)\s+(?:a|an|\d+(?:\.\d+)?|a few|a couple of)\s+(?:minutes?|mins?|hours?)\W*$|\b(?:once|when|after)\s+(?:it|the search|the run|that|this)\s+(?:finishes|is finished|is done|s done|ends|has ended|stops)\b)",QRegularExpression::CaseInsensitiveOption);
        if(later.match(language::NormalizeSpoken(raw)).hasMatch()){problem=QStringLiteral("Voice commands run now; say it when you want it done. Nothing changed.");return {};}
    }
    // A name that starts with "a" / "an" describes a kind of thing ("save this setup as a cloud preset"), it is no name.
    if(intent && (intent->action==LocalAction::SetupSave || intent->action==LocalAction::TasRename || intent->action==LocalAction::TabRename)) {
        static const QRegularExpression described(R"(^\s*(?:a|an)\s+\S)",QRegularExpression::CaseInsensitiveOption);
        if(described.match(intent->argument).hasMatch()){problem=QStringLiteral("Say just the name. Nothing changed.");return {};}
    }
    // Drawings are shown or hidden all together: "hide that drawing" names one, which the app cannot do alone ("the drawing" stays: speech drops the plural).
    if(intent && intent->action==LocalAction::DrawingsVisible) {
        static const QRegularExpression one(R"(\b(?:that|this|one|a single)\s+drawing\b(?!s|\s+mode))",QRegularExpression::CaseInsensitiveOption);
        if(one.match(raw).hasMatch()){problem=QStringLiteral("Drawings are shown or hidden all together. Say \u201chide the drawings\u201d. Nothing changed.");return {};}
    }
    // A setup is a search setup: a camera, view, theme or sound "preset" is another kind of thing.
    if(intent && (intent->action==LocalAction::SetupUse || intent->action==LocalAction::SetupSave)) {
        static const QRegularExpression otherKind(R"(\b(?:camera|view|skin|theme|layout|graphics|sound|audio|keyboard|controller|key bindings?|colou?rs?)\b)",QRegularExpression::CaseInsensitiveOption);
        if(otherKind.match(intent->argument).hasMatch()){problem=QStringLiteral("Setups are search setups; that is another kind of preset. Nothing changed.");return {};}
    }
    // The time-unit setting is said with a format word ("show times as a clock", "time unit in seconds"); "read the
    // clock" asks for the time.
    if(intent && intent->action==LocalAction::TimeUnit) {
        static const QRegularExpression format(R"(\b(?:as|in|format|unit|units|display|displayed|shown|show|use|using|switch|change|set)\b)",QRegularExpression::CaseInsensitiveOption);
        if(!format.match(raw).hasMatch()) {QString why; if(auto clock=ParseTextAgain(QStringLiteral("where am i"),why)) return clock; problem=QStringLiteral("I did not understand. Nothing changed."); return {};}
    }
    // Values no run or machine can have: refuse rather than pass them on.
    if(intent) {
        static const QRegularExpression negativeTime(R"(^\s*-\s*[0-9])");
        if(intent->action==LocalAction::Seek && !intent->replayEvent && negativeTime.match(intent->argument).hasMatch()){problem=QStringLiteral("A run starts at 0. Nothing changed.");return {};}
        static const QRegularExpression plainSeconds(R"(^\s*([0-9]+(?:\.[0-9]+)?)\s*$)");
        const auto secs=plainSeconds.match(intent->argument);
        const bool tooFar=(intent->action==LocalAction::Seek && !intent->replayEvent && secs.hasMatch() && secs.captured(1).toDouble()>7200.) ||
                          (intent->action==LocalAction::Rewind && intent->integer>7200000) ||
                          (intent->action==LocalAction::Horizon && intent->integer>7200000);  // a search end is a time in the run
        if(tooFar){problem=QStringLiteral("A run is not that long. Nothing changed.");return {};}
        if(intent->action==LocalAction::CpuWorkers && intent->integer>256){problem=QStringLiteral("That many CPU workers is not possible. Nothing changed.");return {};}
        if(intent->action==LocalAction::AttemptAlert && intent->integer>1000000000){problem=QStringLiteral("That attempt count is out of range. Nothing changed.");return {};}
    }
    // References that point at nothing the request names: "that checkpoint" with no number, "checkpoint number" with no
    // number, "the other replay" when nothing pairs it (the other car or ghost is the comparison car). Ask which one.
    if(intent) {
        static const QRegularExpression thatCheckpoint(R"(\b(?:that|this|those|these)\s+(?:checkpoint|cp|split)s?\b(?!\s*(?:number\s*)?\d))",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression numberWithout(R"(\b(?:checkpoint|cp)\s+number\b(?!\s*\d))",QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression otherThing(R"(\bthe other (?:replay|map|result|setup|checkpoint|split|attempt)s?\b)",QRegularExpression::CaseInsensitiveOption);
        const bool aboutCheckpoint=intent->replayEvent || intent->action==LocalAction::Checkpoints || intent->action==LocalAction::NearestCheckpoint;
        const bool boundNumber=intent->replayEvent && intent->replayEvent->kind==ReplayEventKind::Number &&
                               intent->replayEvent->number>0;
        if(aboutCheckpoint && (thatCheckpoint.match(raw).hasMatch() || (!boundNumber && numberWithout.match(raw).hasMatch()))) {problem=QStringLiteral("Which checkpoint? Say its number, or first, next or last. Nothing changed.");return {};}
        if(otherThing.match(raw).hasMatch()) {problem=QStringLiteral("Which one? Say it with its number or name. Nothing changed.");return {};}
    }
    // A checkpoint number no map has, or a run named by a number ("show split number zero from the run").
    if(intent && intent->replayEvent && intent->replayEvent->number>999) {problem=QStringLiteral("There is no such checkpoint. Nothing changed.");return {};}
    if(intent && intent->action==LocalAction::SelectRun) {
        // "use it as the base": "it" points at nothing here (and making a run the base is another command).
        static const QRegularExpression asBase(R"(\b(?:use|make|set|take)\s+(?:it|this|that|this one|that one)\s+as\b)",QRegularExpression::CaseInsensitiveOption);
        if(asBase.match(raw).hasMatch()) {problem=QStringLiteral("Which run? Nothing changed.");return {};}
        static const QRegularExpression numbered(R"(\d|\b(?:zero|one|two|three|four|five|six|seven|eight|nine|ten|number|split|splits)\b)",QRegularExpression::CaseInsensitiveOption);
        if(numbered.match(intent->argument).hasMatch()) {problem=QStringLiteral("Which run? Say base, current or comparison. Nothing changed.");return {};}
    }
    // An attempt alert fires once: "every 500 attempts" is a repetition it cannot do.
    if(intent && intent->action==LocalAction::AttemptAlert) {
        static const QRegularExpression every(R"(\b(?:every|each|per)\b)",QRegularExpression::CaseInsensitiveOption);
        if(every.match(raw).hasMatch()) {problem=QStringLiteral("An attempt alert rings once, at one attempt count. Nothing changed.");return {};}
    }
    // A pass type is one of the pass types (search registry names).
    if(intent && intent->action==LocalAction::PassAdd) {
        static const QStringList types{QStringLiteral("random steering"),QStringLiteral("input changes"),QStringLiteral("smooth steering"),
                                       QStringLiteral("added inputs"),QStringLiteral("removed inputs"),
                                       QString::fromLatin1(kRandomSteeringModifierId),QString::fromLatin1(kExistingEventPerturbationModifierId),
                                       QString::fromLatin1(kSmoothSteeringModifierId),QString::fromLatin1(kInputInsertionModifierId),
                                       QString::fromLatin1(kInputDeletionModifierId)};
        auto wanted=intent->argument.toLower();wanted.replace(u'-',u' ');
        bool known=false;
        for(auto t:types){t.replace(u'-',u' ');known=known||(u' '+t+u' ').contains(u' '+wanted.simplified()+u' ');}
        if(!known){problem=QStringLiteral("There is no pass of that type. Nothing changed.");return {};}
    }
    // A pass number or position above 99, a time before 0 or beyond a day: no such thing.
    if(intent) {
        const QString id=QString::fromLatin1(LocalActionId(intent->action));
        static const QRegularExpression bigNumber(R"((?<![\d.])(?:[1-9]\d{2,})(?![\d.]))");
        if(id.startsWith(QLatin1String("passes.")) && (intent->integer>99 || bigNumber.match(intent->argument).hasMatch()))
            {problem=QStringLiteral("There is no such pass. Nothing changed.");return {};}
        static const QRegularExpression negative(R"((?:^|\s)(?:-|minus\s+|negative\s+)\d)");
        if(((intent->action==LocalAction::Seek && !intent->replayEvent)||intent->action==LocalAction::Horizon) &&
           negative.match(raw.toLower()).hasMatch())
            {problem=QStringLiteral("Times start at 0. Nothing changed.");return {};}
        static const QRegularExpression hugeTime(R"((?<![\d.])(\d{6,})(?:\.\d+)?\s*(?:s|sec|secs|seconds?)?\b)");
        if(intent->action==LocalAction::Horizon && hugeTime.match(raw).hasMatch())
            {problem=QStringLiteral("That time is longer than a day. Nothing changed.");return {};}
    }
    // A lone question word ("uh, where?") does not say what is asked.
    {
        static const QRegularExpression lone(R"(^\W*(?:where|what|which|how|when|who|why|huh)\W*$)",QRegularExpression::CaseInsensitiveOption);
        if(intent && lone.match(raw).hasMatch()) {problem=QStringLiteral("Say the whole question. Nothing changed.");return {};}
    }
    // Tab, pass and TAS numbers people can have.
    if(intent && (intent->action==LocalAction::JumpTab||intent->action==LocalAction::TasOpen||
                  intent->action==LocalAction::HistorySelect||intent->action==LocalAction::PassSetOne) &&
       intent->integer>99) {problem=QStringLiteral("There is no such number. Nothing changed.");return {};}
    // A strategy or target name the registry does not know is not a command
    // ("set the target to velocity squared divided by lap time"), whichever
    // layer produced it.
    if(intent && (intent->action==LocalAction::SetTarget||intent->action==LocalAction::SetStrategy) &&
       !IsKnownSearchName(intent->action==LocalAction::SetStrategy,intent->argument)) {
        problem=intent->action==LocalAction::SetStrategy
                ?QStringLiteral("No strategy has that name. Say Basic bruteforce, Tree search or Adaptive escalation.")
                :QStringLiteral("No target has that name. Say Speed, Finish time, Checkpoint time, Distance, Stunt points, Box or shape, Gates, Point, Car pose, Time or Custom.");
        return {};
    }
    return intent;
}

}  // namespace forevertas::app
