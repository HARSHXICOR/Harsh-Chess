#include "chess_coach/analysis/move_analysis.h"

#include <cassert>
#include <iostream>

using namespace chess_coach;
using namespace chess_coach::analysis;
using namespace chess_coach::engine;

namespace {

AnalysisResult completed(int cp, int depth, std::string best = {}) {
    AnalysisResult result;
    result.status = AnalysisStatus::Completed;
    result.score = EngineScore{ScoreType::Centipawns, cp, ScoreBound::Exact};
    result.depth = depth;
    result.best_move = std::move(best);
    return result;
}

void test_white_centipawn_loss() {
    Position before = Position::initial();
    std::string error;
    MoveAnalysis result = build_move_analysis(before, *Position::move_from_uci("f2f3"),
        completed(30, 18, "e2e4"), completed(200, 18), {}, &error);
    assert(error.empty());
    assert(result.evaluation_before_white_cp == 30);
    assert(result.evaluation_after_white_cp == -200);
    assert(result.centipawn_loss == 230);
    assert(result.quality == MoveQuality::Blunder);
}

void test_black_perspective_and_best_move() {
    Position before = Position::initial();
    assert(before.apply(*Position::move_from_uci("e2e4")));
    std::string error;
    MoveAnalysis loss = build_move_analysis(before, *Position::move_from_uci("f7f6"),
        completed(20, 16, "e7e5"), completed(250, 16), {}, &error);
    assert(error.empty());
    assert(loss.evaluation_before_white_cp == -20);
    assert(loss.evaluation_after_white_cp == 250);
    assert(loss.centipawn_loss == 270 && loss.quality == MoveQuality::Blunder);

    MoveAnalysis best = build_move_analysis(before, *Position::move_from_uci("e7e5"),
        completed(20, 16, "e7e5"), completed(-18, 16), {}, &error);
    assert(best.quality == MoveQuality::Best);
}

void test_mate_score_is_not_flattened_to_centipawns() {
    Position before = Position::initial();
    AnalysisResult mate = completed(0, 20);
    mate.score = EngineScore{ScoreType::Mate, 3, ScoreBound::Exact};
    std::string error;
    MoveAnalysis result = build_move_analysis(before, *Position::move_from_uci("e2e4"), mate, completed(0, 20), {}, &error);
    assert(result.quality == MoveQuality::Unknown);
    assert(!error.empty());
}

} // namespace

int main() {
    test_white_centipawn_loss();
    test_black_perspective_and_best_move();
    test_mate_score_is_not_flattened_to_centipawns();
    std::cout << "all move analysis tests passed\n";
}
