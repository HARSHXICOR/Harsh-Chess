#include "chess_coach/diagnosis/mistake_classifier.h"
#include "chess_coach/diagnosis/positional_evidence.h"
#include "chess_coach/diagnosis/tactical_evidence.h"

#include <algorithm>
#include <cassert>
#include <iostream>

using namespace chess_coach;
using namespace chess_coach::analysis;
using namespace chess_coach::diagnosis;
using namespace chess_coach::engine;

namespace {

Position position(std::string_view fen) {
    auto parsed = Position::from_fen(std::string(fen));
    assert(parsed);
    return *parsed;
}

EngineScore cp(int value) { return {ScoreType::Centipawns, value, ScoreBound::Exact}; }
EngineScore mate(int value) { return {ScoreType::Mate, value, ScoreBound::Exact}; }

AnalyzedMove analyzed(const Position& before, std::string_view played,
                      EngineScore before_score, EngineScore after_score,
                      std::string best_before, std::string best_after,
                      std::vector<std::string> after_pv, int depth = 18) {
    auto move = Position::move_from_uci(std::string(played));
    assert(move && !before.san_for(*move).empty());
    Position after = before;
    assert(after.apply(*move));
    AnalyzedMove result;
    result.move = {*move, before.san_for(*move), std::nullopt};
    result.before.status = AnalysisStatus::Completed;
    result.before.position_fen = before.to_fen();
    result.before.depth = depth;
    result.before.score = before_score;
    result.before.best_move = std::move(best_before);
    if (!result.before.best_move.empty()) result.before.principal_variation = {result.before.best_move};
    result.after.status = AnalysisStatus::Completed;
    result.after.position_fen = after.to_fen();
    result.after.depth = depth;
    result.after.score = after_score;
    result.after.best_move = std::move(best_after);
    result.after.principal_variation = std::move(after_pv);
    result.evidence = build_move_analysis(before, *move, result.before, result.after, {}, &result.evidence_error);
    return result;
}

bool has_fact(const ChessDiagnosis& diagnosis, EvidenceCode code, EvidenceCertainty certainty) {
    return std::any_of(diagnosis.evidence.facts.begin(), diagnosis.evidence.facts.end(),
        [&](const EvidenceItem& item) { return item.code == code && item.certainty == certainty; });
}

void test_hanging_piece_positive_and_negative() {
    const Position before = position("4k3/8/5n2/8/8/8/8/3QK3 w - - 0 1");
    AnalyzedMove blunder = analyzed(before, "d1h5", cp(500), cp(900), "d1a4", "f6h5", {"f6h5"});
    ChessDiagnosis diagnosis = MistakeClassifier{}.classify(before, blunder);
    assert(diagnosis.primary == DiagnosisType::HangingPiece);
    assert(diagnosis.confidence > 0.95);
    assert(diagnosis.evidence.tactical.best_reply_capture);
    assert(diagnosis.evidence.tactical.best_reply_capture->captures_played_piece);
    assert(has_fact(diagnosis, EvidenceCode::PlayedPieceCaptured, EvidenceCertainty::ProvenBoard));
    assert(std::all_of(diagnosis.evidence.facts.begin(), diagnosis.evidence.facts.end(),
        [](const EvidenceItem& item) { return item.certainty != EvidenceCertainty::Inferred; }));
    assert(std::all_of(diagnosis.inferences.begin(), diagnosis.inferences.end(),
        [](const EvidenceItem& item) { return item.certainty == EvidenceCertainty::Inferred; }));

    AnalyzedMove safe = analyzed(before, "d1h5", cp(500), cp(-500), "d1h5", "e8e7", {"e8e7"});
    ChessDiagnosis negative = MistakeClassifier{}.classify(before, safe);
    assert(negative.primary == DiagnosisType::None);
    assert(!negative.evidence.tactical.best_reply_capture);
}

void test_fork_detection_and_negative_control() {
    const Position before = position("4k3/8/8/8/1n6/8/7P/R3K3 w Q - 0 1");
    AnalyzedMove forked = analyzed(before, "h2h3", cp(0), cp(400), "h2h4", "b4c2", {"b4c2"});
    ChessDiagnosis diagnosis = MistakeClassifier{}.classify(before, forked);
    assert(diagnosis.primary == DiagnosisType::Fork);
    assert(diagnosis.evidence.tactical.best_reply_fork);
    assert(diagnosis.evidence.tactical.best_reply_fork->target_squares.size() == 2);
    assert(has_fact(diagnosis, EvidenceCode::ForkRelation, EvidenceCertainty::ProvenBoard));

    AnalyzedMove quiet = analyzed(before, "h2h3", cp(0), cp(10), "h2h3", "e8e7", {"e8e7"});
    assert(MistakeClassifier{}.classify(before, quiet).primary == DiagnosisType::None);
}

void test_absolute_pin_detection() {
    const Position pinned = position("4r1k1/8/8/8/8/8/4N3/4K3 w - - 0 1");
    auto pins = detect_absolute_pins(pinned, Color::Black);
    assert(pins.size() == 1);
    assert(pins[0].attacker_square == Position::square_from_name("e8"));
    assert(pins[0].pinned_square == Position::square_from_name("e2"));
    assert(pins[0].king_square == Position::square_from_name("e1"));

    const Position not_pinned = position("4r1k1/8/8/8/8/4N3/8/3K4 w - - 0 1");
    assert(detect_absolute_pins(not_pinned, Color::Black).empty());
}

void test_forced_mate_transitions() {
    const Position start = Position::initial();
    AnalyzedMove allowed = analyzed(start, "e2e4", cp(0), mate(3), "d2d4", "e7e5", {"e7e5"});
    ChessDiagnosis allowed_diagnosis = MistakeClassifier{}.classify(start, allowed);
    assert(allowed_diagnosis.primary == DiagnosisType::AllowedForcedMate);
    assert(allowed_diagnosis.severity == DiagnosisSeverity::Critical);
    assert(has_fact(allowed_diagnosis, EvidenceCode::ForcedMate, EvidenceCertainty::ProvenEngine));

    AnalyzedMove missed = analyzed(start, "d2d4", mate(2), cp(0), "e2e4", "e7e5", {"e7e5"});
    ChessDiagnosis missed_diagnosis = MistakeClassifier{}.classify(start, missed);
    assert(missed_diagnosis.primary == DiagnosisType::MissedForcedMate);
    assert(missed_diagnosis.severity == DiagnosisSeverity::Critical);
}

void test_missed_capture_and_development() {
    const Position capture = position("q3k3/8/8/8/8/8/8/R3K3 w - - 0 1");
    AnalyzedMove missed = analyzed(capture, "e1e2", cp(900), cp(0), "a1a8", "e8e7", {"e8e7"});
    assert(MistakeClassifier{}.classify(capture, missed).primary == DiagnosisType::MissedCapture);

    const Position developed = position("4k3/8/8/8/8/5N2/8/4K3 w - - 0 1");
    AnalyzedMove retreat = analyzed(developed, "f3g1", cp(100), cp(0), "f3e5", "e8e7", {"e8e7"});
    ChessDiagnosis diagnosis = MistakeClassifier{}.classify(developed, retreat);
    assert(diagnosis.evidence.positional.mover_development_after <
           diagnosis.evidence.positional.mover_development_before);
    assert(diagnosis.primary == DiagnosisType::DevelopmentLoss);
}

void test_pawn_structure_and_confidence_depth() {
    const Position pawns = position("4k3/8/8/8/8/3n4/2PP4/4K3 w - - 0 1");
    const Move move = *Position::move_from_uci("c2d3");
    PositionalEvidence evidence = collect_positional_evidence(pawns, move);
    assert(std::find(evidence.added_pawn_features.begin(), evidence.added_pawn_features.end(),
                     "white_doubled_pawn_file_d") != evidence.added_pawn_features.end());

    const Position hanging = position("4k3/8/5n2/8/8/8/8/3QK3 w - - 0 1");
    ChessDiagnosis shallow = MistakeClassifier{}.classify(hanging,
        analyzed(hanging, "d1h5", cp(500), cp(900), "d1a4", "f6h5", {"f6h5"}, 6));
    ChessDiagnosis deep = MistakeClassifier{}.classify(hanging,
        analyzed(hanging, "d1h5", cp(500), cp(900), "d1a4", "f6h5", {"f6h5"}, 18));
    assert(shallow.primary == DiagnosisType::HangingPiece && deep.primary == DiagnosisType::HangingPiece);
    assert(shallow.confidence < deep.confidence);
}

void test_game_diagnosis_alignment() {
    const Position before = position("4k3/8/5n2/8/8/8/8/3QK3 w - - 0 1");
    Game game(before);
    assert(game.play(*Position::move_from_uci("d1h5")));
    GameAnalysisReport analysis;
    analysis.status = GameAnalysisStatus::Completed;
    analysis.game_hash = game_analysis_hash(game);
    analysis.moves.push_back(analyzed(before, "d1h5", cp(500), cp(900), "d1a4", "f6h5", {"f6h5"}));
    GameDiagnosisReport report = MistakeClassifier{}.classify_game(game, analysis);
    assert(report.error.empty());
    assert(report.game_hash == analysis.game_hash);
    assert(report.moves.size() == 1 && report.moves[0].primary == DiagnosisType::HangingPiece);
    assert(report.counts.size() == 1 && report.counts[0].count == 1);

    analysis.status = GameAnalysisStatus::Cancelled;
    assert(!MistakeClassifier{}.classify_game(game, analysis).error.empty());
}

} // namespace

int main() {
    test_hanging_piece_positive_and_negative();
    test_fork_detection_and_negative_control();
    test_absolute_pin_detection();
    test_forced_mate_transitions();
    test_missed_capture_and_development();
    test_pawn_structure_and_confidence_depth();
    test_game_diagnosis_alignment();
    std::cout << "all diagnosis tests passed\n";
}
