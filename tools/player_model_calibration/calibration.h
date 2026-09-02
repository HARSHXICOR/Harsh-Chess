#pragma once

#include "chess_coach/player/model_snapshot.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace chess_coach::calibration {

enum class TransferAssessment { Supported, NotSupported, Unknown };

struct HumanSkillAssessment {
    player::SkillId skill{player::SkillId::ThreatRecognition};
    std::optional<double> estimated_level;
    std::optional<double> confidence;
    TransferAssessment transfer{TransferAssessment::Unknown};
    std::vector<std::string> supporting_game_ids;
    std::string notes;
    bool operator==(const HumanSkillAssessment&) const = default;
};

struct HumanAssessment {
    std::string player_id;
    std::string assessor_pseudonym;
    std::int64_t assessed_at_ms{0};
    bool blind{false};
    std::vector<HumanSkillAssessment> skills;
    bool operator==(const HumanAssessment&) const = default;
};

struct CalibrationManifest {
    std::string schema;
    std::string dataset_id;
    std::string player_id;
    std::int64_t as_of_timestamp_ms{0};
    std::filesystem::path games_index;
    std::filesystem::path game_evidence;
    std::filesystem::path training_evidence;
    std::filesystem::path human_assessment;
    std::string engine_identity;
    std::string engine_config;
    std::string game_analyzer_version;
    std::string model_version;
    std::string taxonomy_version;
    std::string mapping_version;
    std::string training_policy_version;
};

struct SkillComparison {
    player::SkillId skill{player::SkillId::ThreatRecognition};
    double game_only_estimate{0.5};
    double training_only_estimate{0.5};
    double fused_estimate{0.5};
    double fused_confidence{0.0};
    double game_effective_weight{0.0};
    double training_effective_weight{0.0};
    double game_weighted_signal{0.0};
    double training_weighted_signal{0.0};
    std::size_t game_evidence_count{0};
    std::size_t training_evidence_count{0};
    HumanSkillAssessment human;
    std::string agreement;
};

struct CalibrationReport {
    std::string schema{"pm-calibration-report/1.0"};
    std::string dataset_id;
    std::string dataset_digest;
    std::size_t game_count{0};
    std::size_t game_evidence_count{0};
    std::size_t training_evidence_count{0};
    player::ModelSnapshot fused_snapshot;
    std::vector<SkillComparison> skills;
    std::string markdown;
    std::string json;
};

struct CalibrationOptions {
    std::size_t minimum_games{20};
};

std::optional<CalibrationManifest> load_manifest(
    const std::filesystem::path& path,
    std::string* error = nullptr);
std::optional<HumanAssessment> load_human_assessment(
    const std::filesystem::path& path,
    std::string* error = nullptr);
std::optional<CalibrationReport> run_calibration(
    const std::filesystem::path& manifest_path,
    CalibrationOptions options = {},
    std::string* error = nullptr);
bool write_report(const CalibrationReport& report,
                  const std::filesystem::path& output_directory,
                  std::string* error = nullptr);

} // namespace chess_coach::calibration
