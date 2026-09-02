cmake_minimum_required(VERSION 3.22.1)
project(chesscoach_android)
add_library(chesscoach SHARED
    native_bridge.cpp
    ../../../../../core/src/chess_core.cpp
    ../../../../../core/src/game.cpp
    ../../../../../core/src/api.cpp
    ../../../../../core/src/engine/analysis.cpp
    ../../../../../core/src/engine/uci.cpp
    ../../../../../core/src/engine/process_transport_posix.cpp
    ../../../../../core/src/engine/mock_engine.cpp
    ../../../../../core/src/engine/stockfish_engine.cpp
    ../../../../../core/src/analysis/move_analysis.cpp
    ../../../../../core/src/analysis/analysis_cache.cpp
    ../../../../../core/src/analysis/game_analyzer.cpp
    ../../../../../core/src/diagnosis/diagnosis.cpp
    ../../../../../core/src/diagnosis/tactical_evidence.cpp
    ../../../../../core/src/diagnosis/positional_evidence.cpp
    ../../../../../core/src/diagnosis/mistake_classifier.cpp
    ../../../../../core/src/player_evidence/evidence.cpp
    ../../../../../core/src/player_evidence/adapter.cpp
    ../../../../../core/src/player_evidence/serialization.cpp
    ../../../../../core/src/player_evidence/store.cpp
    ../../../../../core/src/player/skill.cpp
    ../../../../../core/src/player/skill_graph.cpp
    ../../../../../core/src/player/evidence_mapping.cpp
    ../../../../../core/src/player/player_model.cpp
    ../../../../../core/src/player/model_snapshot.cpp
    ../../../../../core/src/player/training_evidence_policy.cpp
    ../../../../../core/src/coaching/coaching_candidate.cpp
    ../../../../../core/src/coaching/coaching_decision.cpp
    ../../../../../core/src/coaching/coaching_policy.cpp
    ../../../../../core/src/training/training_content.cpp
    ../../../../../core/src/training/training_catalog.cpp
    ../../../../../core/src/training/training_exercise.cpp
    ../../../../../core/src/training/training_session.cpp
    ../../../../../core/src/training/training_engine.cpp
    ../../../../../core/src/training_result/training_attempt.cpp
    ../../../../../core/src/training_result/training_evaluator.cpp
    ../../../../../core/src/training_result/training_result.cpp
    ../../../../../core/src/training_result/training_result_store.cpp
    ../../../../../core/src/training_result/learning_evidence.cpp
    ../../../../../core/src/training_result/learning_evidence_store.cpp
)
target_include_directories(chesscoach PRIVATE ../../../../../core/include)
target_compile_features(chesscoach PRIVATE cxx_std_20)
target_compile_options(chesscoach PRIVATE -Wall -Wextra -Wpedantic)
