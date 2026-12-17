// Voice module shim: the registry ids the grammar names (same values as the app).
#pragma once
namespace forevertas {
inline constexpr char kBasicBruteForceSearchId[] = "basic-brute-force";
inline constexpr char kTreeSearchId[] = "tree-search";
inline constexpr char kAdaptiveEscalationSearchId[] = "adaptive-escalation";
inline constexpr char kRandomSteeringModifierId[] = "random-steering";
inline constexpr char kExistingEventPerturbationModifierId[] =
        "existing-event-perturbation";
inline constexpr char kSmoothSteeringModifierId[] = "smooth-steering";
inline constexpr char kInputInsertionModifierId[] = "input-insertion";
inline constexpr char kInputDeletionModifierId[] = "input-deletion";
inline constexpr char kVelocityEvaluationId[] = "velocity";
inline constexpr char kPreciseFinishTimeEvaluationId[] =
        "precise-finish-time";
inline constexpr char kStuntPointsEvaluationId[] = "stunt-points";
inline constexpr char kCheckpointTimeEvaluationId[] = "checkpoint-time";
inline constexpr char kDistanceTargetEvaluationId[] = "distance-target";
inline constexpr char kVolumeEntryEvaluationId[] = "volume-entry-time";
inline constexpr char kCustomVolumeEntryEvaluationId[] =
        "custom-volume-entry-time";
inline constexpr char kGateEntryEvaluationId[] = "gate-entry";
inline constexpr char kPointTargetEvaluationId[] = "point-target";
inline constexpr char kPoseTargetEvaluationId[] = "pose-target";
inline constexpr char kScriptedTargetEvaluationId[] = "scripted-target";
inline constexpr char kTimeEvaluationId[] = "time";
}  // namespace forevertas
