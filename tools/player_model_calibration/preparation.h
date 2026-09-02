#pragma once

#include "chess_coach/engine/chess_engine.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace chess_coach::calibration {

struct EvidencePreparationConfig {
    std::string player_id;
    std::string engine_identity;
    std::string engine_config;
    std::string analyzer_version{"game-analyzer/1.0"};
    int depth{15};
};

struct EvidencePreparationReport {
    std::size_t game_count{0};
    std::size_t evidence_count{0};
    std::string game_evidence_digest;
};

// Runs Game Analysis -> Chess Diagnosis -> Evidence Adapter for a fixed games.tsv
// index and writes canonical, ID-sorted PE1 records. The caller owns the engine
// choice; all engine provenance is explicit in config and embedded in every record.
bool prepare_game_evidence(const std::filesystem::path& games_index,
                           const std::filesystem::path& output,
                           std::shared_ptr<engine::ChessEngine> engine,
                           const EvidencePreparationConfig& config,
                           EvidencePreparationReport* report = nullptr,
                           std::string* error = nullptr);

} // namespace chess_coach::calibration
