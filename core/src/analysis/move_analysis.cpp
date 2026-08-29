#include "chess_coach/analysis/move_analysis.h"

#include <algorithm>

namespace chess_coach::analysis {

std::optional<int> centipawns_for_white(const engine::EngineScore& score, Color side_to_move) {
    if (score.type != engine::ScoreType::Centipawns || score.bound != engine::ScoreBound::Exact) return std::nullopt;
    return side_to_move == Color::White ? score.value : -score.value;
}

MoveAnalysis build_move_analysis(const Position& before, const Move& played_move,
                                 const engine::AnalysisResult& before_analysis,
                                 const engine::AnalysisResult& after_analysis,
                                 const MoveAnalysisPolicy& policy, std::string* error) {
    if (error) error->clear();
    MoveAnalysis result;
    result.played_move = played_move;
    result.played_uci = before.move_to_uci(played_move);
    result.played_san = before.san_for(played_move);
    result.best_move = before_analysis.best_move.empty() && !before_analysis.principal_variation.empty()
        ? before_analysis.principal_variation.front() : before_analysis.best_move;
    result.depth_before = before_analysis.depth;
    result.depth_after = after_analysis.depth;
    if (result.played_san.empty()) {
        if (error) *error = "played move is illegal in the supplied position";
        return result;
    }
    Position after = before;
    std::string apply_error;
    if (!after.apply(played_move, &apply_error)) {
        if (error) *error = apply_error;
        return result;
    }
    if ((!before_analysis.position_fen.empty() && before_analysis.position_fen != before.to_fen()) ||
        (!after_analysis.position_fen.empty() && after_analysis.position_fen != after.to_fen())) {
        if (error) *error = "analysis position does not match the move positions";
        return result;
    }
    if (before_analysis.status != engine::AnalysisStatus::Completed ||
        after_analysis.status != engine::AnalysisStatus::Completed ||
        !before_analysis.score || !after_analysis.score) {
        if (error) *error = "completed exact engine scores are required";
        return result;
    }
    result.evaluation_before_white_cp = centipawns_for_white(*before_analysis.score, before.side_to_move());
    result.evaluation_after_white_cp = centipawns_for_white(*after_analysis.score, after.side_to_move());
    if (!result.evaluation_before_white_cp || !result.evaluation_after_white_cp) {
        if (error) *error = "centipawn move analysis does not classify mate or bounded scores";
        return result;
    }
    const int mover_loss = before.side_to_move() == Color::White
        ? *result.evaluation_before_white_cp - *result.evaluation_after_white_cp
        : *result.evaluation_after_white_cp - *result.evaluation_before_white_cp;
    result.centipawn_loss = std::max(0, mover_loss);
    if (result.best_move == result.played_uci) result.quality = MoveQuality::Best;
    else if (*result.centipawn_loss <= policy.excellent_max_loss) result.quality = MoveQuality::Excellent;
    else if (*result.centipawn_loss <= policy.good_max_loss) result.quality = MoveQuality::Good;
    else if (*result.centipawn_loss <= policy.inaccuracy_max_loss) result.quality = MoveQuality::Inaccuracy;
    else if (*result.centipawn_loss <= policy.mistake_max_loss) result.quality = MoveQuality::Mistake;
    else result.quality = MoveQuality::Blunder;
    return result;
}

std::string move_quality_name(MoveQuality quality) {
    switch (quality) {
        case MoveQuality::Best: return "best";
        case MoveQuality::Excellent: return "excellent";
        case MoveQuality::Good: return "good";
        case MoveQuality::Inaccuracy: return "inaccuracy";
        case MoveQuality::Mistake: return "mistake";
        case MoveQuality::Blunder: return "blunder";
        case MoveQuality::Forced: return "forced";
        case MoveQuality::Unknown: return "unknown";
    }
    return "unknown";
}

} // namespace chess_coach::analysis
