#include "chess_coach/diagnosis/diagnosis.h"

#include "chess_coach/diagnosis/positional_evidence.h"
#include "chess_coach/diagnosis/tactical_evidence.h"

#include <algorithm>

namespace chess_coach::diagnosis {
namespace {

void fact(ChessEvidence& evidence, EvidenceCode code, EvidenceDomain domain,
          EvidenceCertainty certainty, double confidence, std::string detail,
          std::optional<int> value = std::nullopt, std::vector<int> squares = {},
          std::vector<std::string> moves = {}) {
    evidence.facts.push_back({code,domain,certainty,confidence,value,std::move(squares),std::move(moves),std::move(detail)});
}

bool same_pin(const PinEvidence& left, const PinEvidence& right) {
    return left.attacker_square == right.attacker_square && left.pinned_square == right.pinned_square &&
           left.king_square == right.king_square;
}

} // namespace

ChessEvidence collect_chess_evidence(const Position& before, const analysis::AnalyzedMove& move) {
    ChessEvidence result;
    result.engine.played_move = move.evidence.played_uci;
    result.engine.best_move = move.evidence.best_move;
    result.engine.depth_before = move.before.depth;
    result.engine.depth_after = move.after.depth;
    result.engine.evaluation_before_white_cp = move.evidence.evaluation_before_white_cp;
    result.engine.evaluation_after_white_cp = move.evidence.evaluation_after_white_cp;
    result.engine.centipawn_loss = move.evidence.centipawn_loss;
    result.engine.score_before = move.before.score;
    result.engine.score_after = move.after.score;
    result.engine.principal_variation_before = move.before.principal_variation;
    result.engine.principal_variation_after = move.after.principal_variation;
    result.tactical = collect_tactical_evidence(before, move, &result.material);
    result.king = collect_king_evidence(before, move.move.move);
    result.positional = collect_positional_evidence(before, move.move.move);

    const int depth = std::min(move.before.depth, move.after.depth);
    const double engine_confidence = std::clamp(0.35 + 0.65 * depth / 18.0, 0.35, 1.0);
    if (result.engine.centipawn_loss) {
        fact(result, EvidenceCode::EvaluationChange, EvidenceDomain::Engine,
             EvidenceCertainty::ProvenEngine, engine_confidence, "exact_centipawn_loss",
             result.engine.centipawn_loss, {}, {result.engine.played_move});
    }
    if (!result.engine.best_move.empty()) {
        fact(result, EvidenceCode::EngineBestMove, EvidenceDomain::Engine,
             EvidenceCertainty::ProvenEngine, engine_confidence, "engine_best_move",
             std::nullopt, {}, {result.engine.best_move});
    }
    if (result.tactical.mover_had_forced_mate_before) {
        fact(result, EvidenceCode::ForcedMate, EvidenceDomain::Engine,
             EvidenceCertainty::ProvenEngine, engine_confidence, "mover_had_forced_mate");
    }
    if (result.tactical.opponent_has_forced_mate_after) {
        fact(result, EvidenceCode::ForcedMate, EvidenceDomain::Engine,
             EvidenceCertainty::ProvenEngine, engine_confidence, "opponent_has_forced_mate");
    }

    fact(result, EvidenceCode::MaterialChange, EvidenceDomain::Material,
         EvidenceCertainty::ProvenBoard, 1.0, "mover_material_change_in_engine_line",
         result.material.mover_net_change_in_line);
    if (result.tactical.best_reply_capture) {
        const auto& capture = *result.tactical.best_reply_capture;
        fact(result, EvidenceCode::BestReplyCapture, EvidenceDomain::Tactical,
             EvidenceCertainty::ProvenBoard, 1.0, "legal_best_reply_captures_piece",
             capture.captured_value, {capture.from,capture.to}, {capture.move});
        if (capture.captures_played_piece) {
            fact(result, EvidenceCode::PlayedPieceCaptured, EvidenceDomain::Tactical,
                 EvidenceCertainty::ProvenBoard, 1.0, "best_reply_captures_moved_piece",
                 capture.captured_value, {move.move.move.to}, {capture.move});
        }
    }
    if (result.tactical.best_reply_fork) {
        const auto& fork = *result.tactical.best_reply_fork;
        std::vector<int> squares{fork.attacker_square};
        squares.insert(squares.end(), fork.target_squares.begin(), fork.target_squares.end());
        fact(result, EvidenceCode::ForkRelation, EvidenceDomain::Tactical,
             EvidenceCertainty::ProvenBoard, 1.0, "best_reply_piece_attacks_multiple_valuable_targets",
             static_cast<int>(fork.target_squares.size()), std::move(squares), {fork.move});
    }
    for (const PinEvidence& pin : result.tactical.absolute_pins_after_line) {
        if (std::none_of(result.tactical.absolute_pins_before.begin(), result.tactical.absolute_pins_before.end(),
                         [&](const PinEvidence& before_pin) { return same_pin(pin,before_pin); })) {
            fact(result, EvidenceCode::AbsolutePin, EvidenceDomain::Tactical,
                 EvidenceCertainty::ProvenBoard, 1.0, "engine_line_creates_absolute_pin",
                 std::nullopt, {pin.attacker_square,pin.pinned_square,pin.king_square});
        }
    }
    if (result.tactical.best_reply_gives_check) {
        fact(result, EvidenceCode::Check, EvidenceDomain::Tactical,
             EvidenceCertainty::ProvenBoard, 1.0, "best_reply_gives_check");
    }
    if (result.king.exposure_delta != 0) {
        fact(result, EvidenceCode::KingZoneChange, EvidenceDomain::King,
             EvidenceCertainty::ProvenBoard, 1.0, "attacked_king_zone_square_delta",
             result.king.exposure_delta);
    }
    if (!result.positional.added_pawn_features.empty() || !result.positional.removed_pawn_features.empty()) {
        fact(result, EvidenceCode::PawnStructureChange, EvidenceDomain::Positional,
             EvidenceCertainty::ProvenBoard, 1.0, "pawn_structure_features_changed",
             static_cast<int>(result.positional.added_pawn_features.size()) -
             static_cast<int>(result.positional.removed_pawn_features.size()));
    }
    const int development_delta = result.positional.mover_development_after - result.positional.mover_development_before;
    if (development_delta != 0) {
        fact(result, EvidenceCode::DevelopmentChange, EvidenceDomain::Positional,
             EvidenceCertainty::ProvenBoard, 1.0, "developed_piece_count_delta", development_delta);
    }
    const int activity_delta = result.positional.moved_piece_activity_after - result.positional.moved_piece_activity_before;
    if (activity_delta != 0) {
        fact(result, EvidenceCode::PieceActivityChange, EvidenceDomain::Positional,
             EvidenceCertainty::ProvenBoard, 1.0, "moved_piece_attacked_square_delta", activity_delta);
    }
    return result;
}

std::string diagnosis_type_name(DiagnosisType type) {
    switch (type) {
        case DiagnosisType::None: return "none";
        case DiagnosisType::AllowedForcedMate: return "allowed_forced_mate";
        case DiagnosisType::MissedForcedMate: return "missed_forced_mate";
        case DiagnosisType::HangingPiece: return "hanging_piece";
        case DiagnosisType::Fork: return "fork";
        case DiagnosisType::Pin: return "pin";
        case DiagnosisType::MaterialLoss: return "material_loss";
        case DiagnosisType::MissedCapture: return "missed_capture";
        case DiagnosisType::KingExposure: return "king_exposure";
        case DiagnosisType::PawnStructureDamage: return "pawn_structure_damage";
        case DiagnosisType::DevelopmentLoss: return "development_loss";
        case DiagnosisType::TacticalOversight: return "tactical_oversight";
    }
    return "none";
}

} // namespace chess_coach::diagnosis
