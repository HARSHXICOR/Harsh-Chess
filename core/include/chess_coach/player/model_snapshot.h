#pragma once

#include "chess_coach/player/skill_state.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::player {

struct ModelSnapshot {
    std::string snapshot_id;
    std::string player_id;
    std::int64_t as_of_timestamp_ms{0};
    std::string model_version;
    std::string taxonomy_version;
    std::string mapping_version;
    std::string config_fingerprint;
    std::string source_evidence_digest;
    std::vector<PlayerSkillState> skills;

    bool is_compatible(std::string_view expected_model_version,
                       std::string_view expected_taxonomy_version,
                       std::string_view expected_mapping_version,
                       std::string_view expected_config_fingerprint) const;
    bool operator==(const ModelSnapshot&) const = default;
};

std::string stable_source_evidence_digest(
    const std::vector<std::string>& sorted_evidence_ids);
std::string stable_snapshot_id(const ModelSnapshot& snapshot);
std::string serialize(const ModelSnapshot& snapshot);
std::optional<ModelSnapshot> deserialize_model_snapshot(
    std::string_view encoded, std::string* error = nullptr);

} // namespace chess_coach::player
