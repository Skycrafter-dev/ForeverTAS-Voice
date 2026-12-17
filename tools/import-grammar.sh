#!/bin/bash
# import-grammar.sh COMMIT : copy the understanding sources from the ForeverTAS app repository at COMMIT into
# grammar/ (unchanged), and record the commit in grammar/IMPORTED_FROM. The app repository is read over ssh
# (APP_HOST, APP_REPO). Run tools/build-native-qt.sh + tools/compare-builds.py afterwards: the module must answer
# exactly like a Qt build of the same sources.
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd)
COMMIT=${1:?app commit}
APP_HOST=${APP_HOST:?host with the ForeverTAS repository (ssh)}
APP_REPO=${APP_REPO:?path of the ForeverTAS repository on APP_HOST}
FILES="src/app/local_catalog_language.h src/app/local_catalog_language.cpp src/app/local_clarification.h src/app/local_clarification.cpp
src/app/local_voice_decision.h src/app/local_voice_decision.cpp src/app/local_voice_codec.h src/app/local_voice_codec.cpp
src/app/local_beam_choices.h src/app/local_beam_choices.cpp src/app/local_nbest.h src/app/local_nbest.cpp
src/app/local_frames.cpp src/app/local_frames.h src/app/local_help_words.inc src/app/local_intent.cpp src/app/local_intent.h
src/app/local_language.cpp src/app/local_language.h src/app/local_language_frames.inc src/app/local_number_normalizer.cpp
src/app/local_number_normalizer.h src/app/local_pass_subset.h src/app/local_pass_subset_intent.cpp src/app/local_pass_subset_intent.h
src/app/local_pass_window.h src/app/local_program.cpp src/app/local_program.h src/app/local_search_plan.cpp src/app/local_search_plan.h
src/app/local_semantic_program.cpp src/app/local_semantic_program.h src/app/replay_event_reference.h src/app/voice_frames
src/conditions/condition_program.h src/evaluators/iteration_evaluator.h src/input_timeline_time.h
src/mutations/input_event_formatter.cpp src/mutations/input_event_formatter.h src/mutations/input_event_utils.h src/mutations/input_mutator.h
src/physics_backend.h src/searches/algorithm_registry.h src/searches/modifier_access.h src/searches/option_configuration.h
src/searches/option_settings_utils.h src/searches/search_algorithm.h src/searches/search_runner.h src/viewer/go_to.cpp src/viewer/go_to.h"
tmp=$(mktemp -d "$R/build/import.XXXX")
trap 'rm -rf "$tmp"' EXIT
ssh "$APP_HOST" "cd $APP_REPO && git archive $COMMIT $(echo $FILES | tr '\n' ' ')" | tar x -C "$tmp"
rm -rf "$R/grammar/src"
mv "$tmp/src" "$R/grammar/src"
full=$(ssh "$APP_HOST" "cd $APP_REPO && git rev-parse $COMMIT")
echo "$full" > "$R/grammar/IMPORTED_FROM"
echo "grammar/ = app $full"
