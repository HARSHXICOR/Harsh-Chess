#pragma once

#include "chess_coach/analysis/game_analyzer.h"

#include <optional>
#include <string>
#include <vector>

namespace chess_coach::diagnosis {

enum class EvidenceCertainty { ProvenEngine, ProvenBoard, Inferred };
enum class EvidenceDomain { Engine, Material, Tactical, King, Positional };
enum class EvidenceCode {
    EvaluationChange,
    EngineBestMove,
    ForcedMate,
    MissedForcedMate,
    MaterialChange,
    BestReplyCapture,
    PlayedPieceCaptured,
    ForkRelation,
    AbsolutePin,
    Check,
    KingZoneChange,
    PawnStructureChange,
    DevelopmentChange,
    PieceActivityChange,
    DiagnosisInference
};

struct EvidenceItem {
    EvidenceCode code;
    EvidenceDomain domain;
    EvidenceCertainty certainty;
    double confidence{1.0};
    std::optional<int> numeric_value;
    std::vector<int> squares;
    std::vector<std::string> moves;
    std::string detail;
};

struct MaterialSnapshot {
    int white{0};
    int black{0};
};

struct MaterialEvidence {
    MaterialSnapshot before;
    MaterialSnapshot after_played_move;
    MaterialSnapshot after_engine_line;
    int mover_net_change_in_line{0};
};

struct CaptureEvidence {
    std::string move;
    int from{-1};
    int to{-1};
    Piece captured;
    int captured_value{0};
    bool captures_played_piece{false};
};

struct ForkEvidence {
    std::string move;
    int attacker_square{-1};
    std::vector<int> target_squares;
    std::vector<Piece> targets;
};

struct PinEvidence {
    int attacker_square{-1};
    int pinned_square{-1};
    int king_square{-1};
};

struct TacticalEvidence {
    std::optional<CaptureEvidence> best_reply_capture;
    std::optional<ForkEvidence> best_reply_fork;
    std::vector<PinEvidence> absolute_pins_before;
    std::vector<PinEvidence> absolute_pins_after_line;
    bool best_reply_gives_check{false};
    bool mover_had_forced_mate_before{false};
    bool opponent_has_forced_mate_after{false};
};

struct KingEvidence {
    int attacked_zone_before{0};
    int attacked_zone_after{0};
    int exposure_delta{0};
};

struct PositionalEvidence {
    int mover_development_before{0};
    int mover_development_after{0};
    int moved_piece_activity_before{0};
    int moved_piece_activity_after{0};
    std::vector<std::string> added_pawn_features;
    std::vector<std::string> removed_pawn_features;
};

struct EngineEvidence {
    std::string played_move;
    std::string best_move;
    int depth_before{0};
    int depth_after{0};
    std::optional<int> evaluation_before_white_cp;
    std::optional<int> evaluation_after_white_cp;
    std::optional<int> centipawn_loss;
    std::optional<engine::EngineScore> score_before;
    std::optional<engine::EngineScore> score_after;
    std::vector<std::string> principal_variation_before;
    std::vector<std::string> principal_variation_after;
};

struct ChessEvidence {
    EngineEvidence engine;
    MaterialEvidence material;
    TacticalEvidence tactical;
    KingEvidence king;
    PositionalEvidence positional;
    std::vector<EvidenceItem> facts;
};

} // namespace chess_coach::diagnosis
