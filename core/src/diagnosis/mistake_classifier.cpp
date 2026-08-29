#include "chess_coach/diagnosis/mistake_classifier.h"

#include <algorithm>
#include <cmath>

namespace chess_coach::diagnosis {
namespace {

bool best_move_is_capture(const Position& position, std::string_view best_move) {
    auto move = Position::move_from_uci(std::string(best_move));
    if (!move || position.san_for(*move).empty()) return false;
    if (position.at(move->to).type != PieceType::None) return true;
    Piece moving = position.at(move->from);
    return moving.type == PieceType::Pawn && (move->from % 8) != (move->to % 8);
}

DiagnosisSeverity severity_for(const analysis::MoveAnalysis& move) {
    switch (move.quality) {
        case analysis::MoveQuality::Blunder: return DiagnosisSeverity::Major;
        case analysis::MoveQuality::Mistake: return DiagnosisSeverity::Major;
        case analysis::MoveQuality::Inaccuracy: return DiagnosisSeverity::Moderate;
        case analysis::MoveQuality::Good: return DiagnosisSeverity::Minor;
        default: return DiagnosisSeverity::None;
    }
}

void add_secondary(std::vector<DiagnosisType>& values, DiagnosisType type) {
    if (type != DiagnosisType::None && std::find(values.begin(), values.end(), type) == values.end()) values.push_back(type);
}

bool same_pin(const PinEvidence& left, const PinEvidence& right) {
    return left.attacker_square == right.attacker_square && left.pinned_square == right.pinned_square &&
           left.king_square == right.king_square;
}

} // namespace

ChessDiagnosis MistakeClassifier::classify(const Position& before,
                                           const analysis::AnalyzedMove& move) const {
    ChessDiagnosis result;
    result.evidence = collect_chess_evidence(before, move);
    result.severity = severity_for(move.evidence);
    const int depth = std::min(move.before.depth, move.after.depth);
    const double engine_reliability = std::clamp(
        0.35 + 0.65 * depth / static_cast<double>(std::max(1, policy_.minimum_reliable_depth)), 0.35, 1.0);
    const int loss = move.evidence.centipawn_loss.value_or(0);
    auto infer = [&](DiagnosisType type, EvidenceDomain domain, double pattern_confidence, std::string detail) {
        const double confidence = std::clamp(engine_reliability * pattern_confidence, 0.0, 1.0);
        result.inferences.push_back({EvidenceCode::DiagnosisInference, domain,
                                     EvidenceCertainty::Inferred, confidence, std::nullopt, {}, {}, std::move(detail)});
        const std::string& inference_detail = result.inferences.back().detail;
        result.conclusions.push_back({type, domain, confidence, inference_detail});
        if (result.primary == DiagnosisType::None) {
            result.primary = type;
            result.confidence = confidence;
        } else add_secondary(result.secondary, type);
    };

    if (result.evidence.tactical.opponent_has_forced_mate_after) {
        result.severity = DiagnosisSeverity::Critical;
        infer(DiagnosisType::AllowedForcedMate, EvidenceDomain::Tactical, 0.99, "move_allows_engine_proven_forced_mate");
    }
    if (result.evidence.tactical.mover_had_forced_mate_before &&
        !result.evidence.tactical.opponent_has_forced_mate_after &&
        !(move.after.score && move.after.score->type == engine::ScoreType::Mate && move.after.score->value < 0)) {
        result.severity = DiagnosisSeverity::Critical;
        infer(DiagnosisType::MissedForcedMate, EvidenceDomain::Tactical, 0.98, "move_loses_engine_proven_forced_mate");
    }
    if (result.evidence.tactical.best_reply_capture &&
        result.evidence.tactical.best_reply_capture->captures_played_piece &&
        loss >= policy_.significant_loss_cp) {
        infer(DiagnosisType::HangingPiece, EvidenceDomain::Tactical, 0.98, "best_reply_legally_captures_moved_piece");
    }
    if (result.evidence.tactical.best_reply_fork && loss >= policy_.significant_loss_cp) {
        infer(DiagnosisType::Fork, EvidenceDomain::Tactical, 0.94, "best_reply_creates_multi_target_attack");
    }
    const bool new_pin = std::any_of(result.evidence.tactical.absolute_pins_after_line.begin(),
        result.evidence.tactical.absolute_pins_after_line.end(), [&](const PinEvidence& after_pin) {
            return std::none_of(result.evidence.tactical.absolute_pins_before.begin(),
                result.evidence.tactical.absolute_pins_before.end(),
                [&](const PinEvidence& before_pin) { return same_pin(after_pin, before_pin); });
        });
    if (new_pin && loss >= policy_.significant_loss_cp)
        infer(DiagnosisType::Pin, EvidenceDomain::Tactical, 0.90, "engine_line_creates_absolute_pin");
    if (result.evidence.material.mover_net_change_in_line < 0 && loss >= policy_.material_loss_cp)
        infer(DiagnosisType::MaterialLoss, EvidenceDomain::Material, 0.92, "engine_line_proves_mover_material_loss");
    if (!result.evidence.engine.best_move.empty() &&
        result.evidence.engine.best_move != result.evidence.engine.played_move &&
        best_move_is_capture(before, result.evidence.engine.best_move) && loss >= policy_.significant_loss_cp)
        infer(DiagnosisType::MissedCapture, EvidenceDomain::Tactical, 0.86, "engine_best_move_was_legal_capture");
    if (result.evidence.king.exposure_delta >= 2 && loss >= policy_.significant_loss_cp)
        infer(DiagnosisType::KingExposure, EvidenceDomain::King, 0.80, "move_increases_attacked_king_zone_squares");
    if (!result.evidence.positional.added_pawn_features.empty() && loss >= policy_.significant_loss_cp)
        infer(DiagnosisType::PawnStructureDamage, EvidenceDomain::Positional, 0.78, "move_adds_measurable_pawn_structure_defect");
    if (result.evidence.positional.mover_development_after < result.evidence.positional.mover_development_before &&
        loss >= policy_.significant_loss_cp)
        infer(DiagnosisType::DevelopmentLoss, EvidenceDomain::Positional, 0.74, "move_reduces_developed_piece_count");
    if (result.primary == DiagnosisType::None && loss >= policy_.major_loss_cp)
        infer(DiagnosisType::TacticalOversight, EvidenceDomain::Tactical, 0.55, "large_engine_loss_without_specific_proven_motif");

    if (result.primary == DiagnosisType::None) {
        result.severity = DiagnosisSeverity::None;
        result.confidence = engine_reliability;
    }
    return result;
}

GameDiagnosisReport MistakeClassifier::classify_game(const Game& game,
                                                     const analysis::GameAnalysisReport& game_analysis) const {
    GameDiagnosisReport result;
    result.game_hash = game_analysis.game_hash;
    result.analysis_id = game_analysis.analysis_id;
    result.engine_identity = game_analysis.config.engine_identity;
    result.engine_config = game_analysis.config.engine_config;
    result.game_analyzer_version = game_analysis.config.analyzer_version;
    if (game_analysis.status != analysis::GameAnalysisStatus::Completed ||
        game_analysis.moves.size() != game.moves().size() || game.positions().size() != game.moves().size() + 1) {
        result.error = "completed aligned game analysis is required";
        return result;
    }
    for (std::size_t index = 0; index < game_analysis.moves.size(); ++index) {
        ChessDiagnosis diagnosis = classify(game.positions()[index], game_analysis.moves[index]);
        auto count = std::find_if(result.counts.begin(), result.counts.end(),
            [&](const DiagnosisCount& value) { return value.type == diagnosis.primary; });
        if (count == result.counts.end()) result.counts.push_back({diagnosis.primary,1});
        else ++count->count;
        result.moves.push_back(std::move(diagnosis));
    }
    return result;
}

} // namespace chess_coach::diagnosis
