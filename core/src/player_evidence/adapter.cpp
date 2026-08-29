#include "chess_coach/player_evidence/adapter.h"

#include "chess_coach/diagnosis/tactical_evidence.h"

#include <algorithm>

namespace chess_coach::player_evidence {
namespace {

GamePhase phase_for(const Position& position) {
    int non_pawn_material = 0;
    int queens = 0;
    for (int square=0; square<64; ++square) {
        Piece piece = position.at(square);
        if (piece.type == PieceType::Queen) ++queens;
        if (piece.type != PieceType::None && piece.type != PieceType::King && piece.type != PieceType::Pawn)
            non_pawn_material += diagnosis::piece_value(piece.type);
    }
    if (position.fullmove_number() <= 12) return GamePhase::Opening;
    if (non_pawn_material <= 14 || (queens == 0 && non_pawn_material <= 24)) return GamePhase::Endgame;
    return GamePhase::Middlegame;
}

ChessContext context_for(const Position& before, const diagnosis::ChessDiagnosis& diagnosis,
                         const GameMove& game_move) {
    ChessContext context;
    context.moved_piece = before.at(game_move.move.from).type;
    context.from_square = Position::square_name(game_move.move.from);
    context.to_square = Position::square_name(game_move.move.to);
    context.material_delta = diagnosis.evidence.material.mover_net_change_in_line;
    context.centipawn_loss = diagnosis.evidence.engine.centipawn_loss;
    context.phase = phase_for(before);
    context.played_move = diagnosis.evidence.engine.played_move;
    context.best_move = diagnosis.evidence.engine.best_move;
    if (diagnosis.evidence.tactical.best_reply_capture) {
        context.captured_piece = diagnosis.evidence.tactical.best_reply_capture->captured.type;
        context.best_reply = diagnosis.evidence.tactical.best_reply_capture->move;
    } else if (!diagnosis.evidence.engine.principal_variation_after.empty()) {
        context.best_reply = diagnosis.evidence.engine.principal_variation_after.front();
    }
    context.best_reply_gives_check = diagnosis.evidence.tactical.best_reply_gives_check;
    context.forced_mate_before = diagnosis.evidence.tactical.mover_had_forced_mate_before;
    context.forced_mate_after = diagnosis.evidence.tactical.opponent_has_forced_mate_after;
    return context;
}

} // namespace

std::vector<PlayerEvidence> EvidenceAdapter::adapt(const EvidenceAdapterInput& input,
                                                   const Game& game,
                                                   const diagnosis::GameDiagnosisReport& diagnoses,
                                                   std::string* error) const {
    if (error) error->clear();
    std::vector<PlayerEvidence> result;
    if (input.player_id.empty() || input.game_id.empty()) {
        if (error) *error = "player_id and game_id are required";
        return result;
    }
    if (!diagnoses.error.empty() || diagnoses.moves.size() != game.moves().size()) {
        if (error) *error = "complete move-aligned diagnoses are required";
        return result;
    }
    if (!input.move_timestamps_ms.empty() && input.move_timestamps_ms.size() != game.moves().size()) {
        if (error) *error = "move_timestamps_ms must be empty or match the game move count";
        return result;
    }

    constexpr std::string_view schema = "player-evidence/1.0";
    for (std::size_t move_index=0; move_index<diagnoses.moves.size(); ++move_index) {
        const diagnosis::ChessDiagnosis& chess_diagnosis = diagnoses.moves[move_index];
        const std::int64_t timestamp = input.move_timestamps_ms.empty()
            ? input.game_timestamp_ms : input.move_timestamps_ms[move_index];
        for (std::size_t conclusion_index=0; conclusion_index<chess_diagnosis.conclusions.size(); ++conclusion_index) {
            const diagnosis::DiagnosisConclusion& conclusion = chess_diagnosis.conclusions[conclusion_index];
            if (conclusion.type == diagnosis::DiagnosisType::None) continue;
            const EvidenceRole role = conclusion.type == chess_diagnosis.primary && conclusion_index == 0
                ? EvidenceRole::Primary : EvidenceRole::Secondary;
            EvidenceSource source;
            source.diagnosis_version = chess_diagnosis.version;
            source.diagnosis_report_version = diagnoses.version;
            source.game_hash = diagnoses.game_hash;
            source.analysis_id = diagnoses.analysis_id;
            source.engine_identity = diagnoses.engine_identity;
            source.engine_config = diagnoses.engine_config;
            source.game_analyzer_version = diagnoses.game_analyzer_version;
            source.conclusion_index = conclusion_index;
            source.diagnosis_domain = conclusion.domain;
            source.diagnosis_detail = conclusion.detail;
            for (const diagnosis::EvidenceItem& fact : chess_diagnosis.evidence.facts)
                source.supporting_fact_codes.push_back(fact.code);
            ChessContext context = context_for(game.positions()[move_index], chess_diagnosis,
                                               game.moves()[move_index]);
            const std::string source_version_key = diagnoses.game_hash + "|" + diagnoses.engine_identity + "|" +
                diagnoses.engine_config + "|" + diagnoses.game_analyzer_version + "|" + diagnoses.version;
            std::string id = stable_evidence_id(schema, input.player_id, input.game_id, move_index,
                                                timestamp, conclusion.type, role, conclusion_index,
                                                chess_diagnosis.version, source_version_key);
            result.emplace_back(std::move(id), input.player_id, input.game_id, move_index, timestamp,
                                conclusion.type, chess_diagnosis.severity, conclusion.confidence, role,
                                std::move(context), std::move(source), std::string(schema));
        }
    }
    return result;
}

} // namespace chess_coach::player_evidence
