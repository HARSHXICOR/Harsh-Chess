#pragma once

#include "chess_coach/diagnosis/evidence.h"

namespace chess_coach::diagnosis {

enum class DiagnosisType {
    None,
    AllowedForcedMate,
    MissedForcedMate,
    HangingPiece,
    Fork,
    Pin,
    MaterialLoss,
    MissedCapture,
    KingExposure,
    PawnStructureDamage,
    DevelopmentLoss,
    TacticalOversight
};

enum class DiagnosisSeverity { None, Minor, Moderate, Major, Critical };

struct DiagnosisConclusion {
    DiagnosisType type{DiagnosisType::None};
    EvidenceDomain domain{EvidenceDomain::Tactical};
    double confidence{0.0};
    std::string detail;
};

struct ChessDiagnosis {
    std::string version{"chess-diagnosis/1.0"};
    DiagnosisType primary{DiagnosisType::None};
    std::vector<DiagnosisType> secondary;
    DiagnosisSeverity severity{DiagnosisSeverity::None};
    double confidence{0.0};
    ChessEvidence evidence;
    std::vector<EvidenceItem> inferences;
    std::vector<DiagnosisConclusion> conclusions;
};

struct DiagnosisCount {
    DiagnosisType type{DiagnosisType::None};
    std::size_t count{0};
};

struct GameDiagnosisReport {
    std::string version{"chess-diagnosis/1.0"};
    std::string game_hash;
    analysis::GameAnalysisId analysis_id{0};
    std::string engine_identity;
    std::string engine_config;
    std::string game_analyzer_version;
    std::vector<ChessDiagnosis> moves;
    std::vector<DiagnosisCount> counts;
    std::string error;
};

ChessEvidence collect_chess_evidence(const Position& before,
                                     const analysis::AnalyzedMove& move);
std::string diagnosis_type_name(DiagnosisType type);

} // namespace chess_coach::diagnosis
