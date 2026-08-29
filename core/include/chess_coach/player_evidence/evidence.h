#pragma once

#include "chess_coach/diagnosis/diagnosis.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::player_evidence {

enum class EvidenceRole { Primary, Secondary };
enum class GamePhase { Opening, Middlegame, Endgame };
enum class EvidenceSourceKind { GameDiagnosis };

struct EvidenceSource {
    EvidenceSourceKind kind{EvidenceSourceKind::GameDiagnosis};
    std::string diagnosis_version;
    std::string diagnosis_report_version;
    std::string game_hash;
    analysis::GameAnalysisId analysis_id{0};
    std::string engine_identity;
    std::string engine_config;
    std::string game_analyzer_version;
    std::size_t conclusion_index{0};
    diagnosis::EvidenceDomain diagnosis_domain{diagnosis::EvidenceDomain::Tactical};
    std::string diagnosis_detail;
    std::vector<diagnosis::EvidenceCode> supporting_fact_codes;
    bool operator==(const EvidenceSource&) const = default;
};

struct ChessContext {
    PieceType moved_piece{PieceType::None};
    std::string from_square;
    std::string to_square;
    std::optional<PieceType> captured_piece;
    std::optional<int> material_delta;
    std::optional<int> centipawn_loss;
    GamePhase phase{GamePhase::Middlegame};
    std::string played_move;
    std::string best_move;
    std::string best_reply;
    bool best_reply_gives_check{false};
    bool forced_mate_before{false};
    bool forced_mate_after{false};
    bool operator==(const ChessContext&) const = default;
};

class PlayerEvidence final {
public:
    PlayerEvidence(std::string evidence_id, std::string player_id, std::string game_id,
                   std::size_t move_index, std::int64_t timestamp_ms,
                   diagnosis::DiagnosisType diagnosis_type,
                   diagnosis::DiagnosisSeverity severity, double confidence,
                   EvidenceRole role, ChessContext context, EvidenceSource source,
                   std::string schema_version = "player-evidence/1.0");

    const std::string& evidence_id() const { return evidence_id_; }
    const std::string& player_id() const { return player_id_; }
    const std::string& game_id() const { return game_id_; }
    std::size_t move_index() const { return move_index_; }
    std::int64_t timestamp_ms() const { return timestamp_ms_; }
    diagnosis::DiagnosisType diagnosis_type() const { return diagnosis_type_; }
    diagnosis::DiagnosisSeverity severity() const { return severity_; }
    double confidence() const { return confidence_; }
    EvidenceRole role() const { return role_; }
    const ChessContext& context() const { return context_; }
    const EvidenceSource& source() const { return source_; }
    const std::string& schema_version() const { return schema_version_; }
    bool operator==(const PlayerEvidence&) const = default;

private:
    const std::string evidence_id_;
    const std::string player_id_;
    const std::string game_id_;
    const std::size_t move_index_;
    const std::int64_t timestamp_ms_;
    const diagnosis::DiagnosisType diagnosis_type_;
    const diagnosis::DiagnosisSeverity severity_;
    const double confidence_;
    const EvidenceRole role_;
    const ChessContext context_;
    const EvidenceSource source_;
    const std::string schema_version_;
};

std::string stable_evidence_id(std::string_view schema_version,
                               std::string_view player_id,
                               std::string_view game_id,
                               std::size_t move_index,
                               std::int64_t timestamp_ms,
                               diagnosis::DiagnosisType diagnosis_type,
                               EvidenceRole role,
                               std::size_t conclusion_index,
                               std::string_view diagnosis_version,
                               std::string_view source_version_key);

} // namespace chess_coach::player_evidence
