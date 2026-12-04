cmake_minimum_required(VERSION 3.22)
project(chess_coach_core VERSION 0.10.0 LANGUAGES CXX)
find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(chess_coach_core STATIC
    src/chess_core.cpp
    src/game.cpp
    src/api.cpp
    src/engine/analysis.cpp
    src/engine/uci.cpp
    src/engine/process_transport_posix.cpp
    src/engine/mock_engine.cpp
    src/engine/stockfish_engine.cpp
    src/analysis/move_analysis.cpp
    src/analysis/analysis_cache.cpp
    src/analysis/game_analyzer.cpp
    src/diagnosis/diagnosis.cpp
    src/diagnosis/tactical_evidence.cpp
    src/diagnosis/positional_evidence.cpp
    src/diagnosis/mistake_classifier.cpp
    src/player_evidence/evidence.cpp
    src/player_evidence/adapter.cpp
    src/player_evidence/serialization.cpp
    src/player_evidence/store.cpp
    src/player/skill.cpp
    src/player/skill_graph.cpp
    src/player/evidence_mapping.cpp
    src/player/player_model.cpp
    src/player/model_snapshot.cpp
    src/player/training_evidence_policy.cpp
    src/coaching/coaching_candidate.cpp
    src/coaching/coaching_decision.cpp
    src/coaching/coaching_policy.cpp
    src/training/training_content.cpp
    src/training/training_catalog.cpp
    src/training/training_exercise.cpp
    src/training/training_session.cpp
    src/training/training_engine.cpp
    src/training_result/training_attempt.cpp
    src/training_result/training_evaluator.cpp
    src/training_result/training_result.cpp
    src/training_result/training_result_store.cpp
    src/training_result/learning_evidence.cpp
    src/training_result/learning_evidence_store.cpp
)
target_include_directories(chess_coach_core PUBLIC include)
target_compile_options(chess_coach_core PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(chess_coach_core PUBLIC Threads::Threads)

add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE chess_coach_core)
target_compile_definitions(core_tests PRIVATE
    FOUNDATION_CORE_CATALOG_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../content/training/foundation-core.tc1")
add_executable(uci_tests tests/uci_tests.cpp)
target_link_libraries(uci_tests PRIVATE chess_coach_core)
add_executable(engine_tests tests/engine_tests.cpp)
target_link_libraries(engine_tests PRIVATE chess_coach_core)
add_executable(fake_uci_engine tests/fake_uci_engine.cpp)
add_dependencies(engine_tests fake_uci_engine)
target_compile_definitions(engine_tests PRIVATE FAKE_UCI_ENGINE_PATH="$<TARGET_FILE:fake_uci_engine>")
add_executable(analysis_tests tests/analysis_tests.cpp)
target_link_libraries(analysis_tests PRIVATE chess_coach_core)
add_executable(game_analysis_tests tests/game_analysis_tests.cpp)
target_link_libraries(game_analysis_tests PRIVATE chess_coach_core)
add_executable(diagnosis_tests tests/diagnosis_tests.cpp)
target_link_libraries(diagnosis_tests PRIVATE chess_coach_core)
add_executable(player_evidence_tests tests/player_evidence_tests.cpp)
target_link_libraries(player_evidence_tests PRIVATE chess_coach_core)
add_executable(player_model_tests tests/player_model_tests.cpp)
target_link_libraries(player_model_tests PRIVATE chess_coach_core)
add_executable(coaching_decision_tests tests/coaching_decision_tests.cpp)
target_link_libraries(coaching_decision_tests PRIVATE chess_coach_core)
add_executable(training_engine_tests tests/training_engine_tests.cpp)
target_link_libraries(training_engine_tests PRIVATE chess_coach_core)
target_compile_definitions(training_engine_tests PRIVATE
    BUNDLED_TRAINING_CATALOG_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../content/training/foundation-starter.tc1")
add_executable(training_results_tests tests/training_results_tests.cpp)
target_link_libraries(training_results_tests PRIVATE chess_coach_core)
add_executable(player_model_validation ../tools/player_model_validation/main.cpp)
target_link_libraries(player_model_validation PRIVATE chess_coach_core)
add_executable(player_model_source_investigation
    ../tools/player_model_validation/source_separation_investigation.cpp)
target_link_libraries(player_model_source_investigation PRIVATE chess_coach_core)
add_library(player_model_calibration_support STATIC
    ../tools/player_model_calibration/calibration.cpp
    ../tools/player_model_calibration/preparation.cpp)
target_include_directories(player_model_calibration_support PUBLIC
    ../tools/player_model_calibration)
target_compile_options(player_model_calibration_support PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(player_model_calibration_support PUBLIC chess_coach_core)
add_executable(player_model_calibration
    ../tools/player_model_calibration/main.cpp)
target_link_libraries(player_model_calibration PRIVATE player_model_calibration_support)
add_executable(player_model_calibration_prepare
    ../tools/player_model_calibration/prepare_main.cpp)
target_link_libraries(player_model_calibration_prepare PRIVATE player_model_calibration_support)
add_executable(training_content_build
    ../tools/training_content/build_catalog.cpp)
target_compile_options(training_content_build PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(training_content_build PRIVATE chess_coach_core)
add_executable(player_model_calibration_tests
    tests/player_model_calibration_tests.cpp)
target_link_libraries(player_model_calibration_tests PRIVATE player_model_calibration_support)
add_executable(player_model_calibration_preparation_tests
    tests/player_model_calibration_preparation_tests.cpp)
target_link_libraries(player_model_calibration_preparation_tests PRIVATE player_model_calibration_support)

# The test suites use assert() as their test oracle. Release defines NDEBUG by
# default, which would otherwise remove the checks (and any setup accidentally
# nested in them), making CI results meaningless and potentially unsafe.
set(CHESS_COACH_TEST_TARGETS
    core_tests
    uci_tests
    engine_tests
    analysis_tests
    game_analysis_tests
    diagnosis_tests
    player_evidence_tests
    player_model_tests
    coaching_decision_tests
    training_engine_tests
    training_results_tests
    player_model_validation
    player_model_source_investigation
    player_model_calibration_tests
    player_model_calibration_preparation_tests
)
foreach(test_target IN LISTS CHESS_COACH_TEST_TARGETS)
    if(MSVC)
        target_compile_options(${test_target} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${test_target} PRIVATE -UNDEBUG)
    endif()
endforeach()
enable_testing()
add_test(NAME core_tests COMMAND core_tests)
add_test(NAME uci_tests COMMAND uci_tests)
add_test(NAME engine_tests COMMAND engine_tests)
add_test(NAME analysis_tests COMMAND analysis_tests)
add_test(NAME game_analysis_tests COMMAND game_analysis_tests)
add_test(NAME diagnosis_tests COMMAND diagnosis_tests)
add_test(NAME player_evidence_tests COMMAND player_evidence_tests)
add_test(NAME player_model_tests COMMAND player_model_tests)
add_test(NAME coaching_decision_tests COMMAND coaching_decision_tests)
add_test(NAME training_engine_tests COMMAND training_engine_tests)
add_test(NAME training_results_tests COMMAND training_results_tests)
add_test(NAME player_model_source_investigation COMMAND player_model_source_investigation)
add_test(NAME foundation_core_catalog_current
    COMMAND training_content_build --check
        ${CMAKE_CURRENT_SOURCE_DIR}/../content/training/foundation-core.authoring.txt
        ${CMAKE_CURRENT_SOURCE_DIR}/../content/training/foundation-core.tc1)
add_test(NAME player_model_calibration_tests COMMAND player_model_calibration_tests)
add_test(NAME player_model_calibration_preparation_tests COMMAND player_model_calibration_preparation_tests)
