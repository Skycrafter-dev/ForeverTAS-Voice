#pragma once

// What ForeverTAS 0.5.0 understands from a request's text, as a voice-module answer (interface 1).
// This is the text half of LocalControl's typed and spoken paths (it used to be inline there): the
// preview voice module compiles this file, and the app executes the answer it gets back through
// one path (LocalControl::executeVoiceAnswer) with today's functions. The app keeps everything that
// depends on the live state (validation, binding to the shown run, review, the undo step).

#include "app/local_intent.h"
#include "app/local_program.h"
#include "app/local_search_plan.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <limits>
#include <optional>

namespace forevertas::app {

struct LocalVoiceInput {
    QString text;
    bool speech = false;  // false: typed in the command field
    // Speech: a calibrated probability of the transcript (NaN when the engine has none).
    double confidence = std::numeric_limits<double>::quiet_NaN();
    bool nativeFinal = false;    // the engine's final transcript (not a staged/proposed text)
    bool stable = false;         // the final repeated the last partials
    bool previewStaged = false;  // a provisional search-plan view is shown for this request
};

// Request fields of interface 1 (besides interface/id/context_revision/context).
QJsonObject LocalVoiceRequestFields(const LocalVoiceInput &input);
LocalVoiceInput LocalVoiceInputFromRequest(const QJsonObject &request);

// The answer body for a final transcript: kind (program, clarify, refuse, none) and its fields, plus
//   "status_hint": "blocked" | "invalid" | "proposal"  (the result today's path returned)
//   "uncertain": true, "numbers": [...]   a program to offer as a one-option card ("Apply what I
//                                          heard?") when it binds to the current run, else a proposal
//   "restore_preview": true               the staged preview view goes back
QJsonObject DecideLocalVoice(const LocalVoiceInput &input);
// A live partial transcript: {"kind": "none", "prefix": <LocalSearchPrefix> | null}.
QJsonObject DecideLocalVoicePrefix(const QString &partial);

// The whole answer to a request (interface, id, context_revision, question_id): what the preview
// module's fv_understand returns, and the reference the app's tests compare modules with.
QJsonObject AnswerLocalVoiceRequest(const QJsonObject &request);

// The answer, decoded for execution.
struct LocalVoiceDecision {
    enum class Branch { Intent, Plan, Program, Clarify, Blocked, Invalid, Proposal, Uncertain, None };
    Branch branch = Branch::None;
    std::optional<LocalIntent> intent;     // Intent, Uncertain
    std::optional<LocalSearchPlan> plan;   // Plan
    std::optional<LocalProgram> program;   // Program
    QString message;                       // Clarify (question), Blocked, Invalid, Proposal, None, Uncertain (if unbound)
    QStringList numbers;                   // Uncertain
    bool restorePreview = false;           // Blocked
};
std::optional<LocalVoiceDecision> DecodeLocalVoiceDecision(const QJsonObject &answer, QString *error);
std::optional<LocalSearchPrefix> DecodeLocalVoicePrefix(const QJsonObject &answer, QString *error);

}  // namespace forevertas::app
