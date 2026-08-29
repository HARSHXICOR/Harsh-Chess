#pragma once

#include "chess_coach/chess_core.h"
#include "chess_coach/engine/analysis.h"

#include <optional>
#include <string>

namespace chess_coach::analysis {

enum class MoveQuality { Best, Excellent, Good, Inaccuracy, Mistake, Blunder, Forced, Unknown };

struct MoveAnalysisPolicy {
    int excellent_max_loss{15};
    int good_max_loss{50};
    int inaccuracy_max_loss{100};
    int mistake_max_loss{200};
};

// Engine evidence only. This is deliberately not a chess interpretation or coaching diagnosis.
struct MoveAnalysis {
    Move played_move;
    std::string played_uci;
    std::string played_san;
    std::string best_move;
    std::optional<int> evaluation_before_white_cp;
    std::optional<int> evaluation_after_white_cp;
    std::optional<int> centipawn_loss;
    MoveQuality quality{MoveQuality::Unknown};
    int depth_before{0};
    int depth_after{0};
};

std::optional<int> centipawns_for_white(const engine::EngineScore& score, Color side_to_move);
MoveAnalysis build_move_analysis(const Position& before,
                                 const Move& played_move,
                                 const engine::AnalysisResult& before_analysis,
                                 const engine::AnalysisResult& after_analysis,
                                 const MoveAnalysisPolicy& policy = {},
                                 std::string* error = nullptr);
std::string move_quality_name(MoveQuality quality);

} // namespace chess_coach::analysis
