#pragma once

#include "chess_coach/training/training_exercise.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training {

struct TrainingSession {
    std::string session_id;
    std::string player_id;
    player::SkillId primary_objective{player::SkillId::ThreatRecognition};
    std::vector<player::SkillId> secondary_objectives;
    std::vector<TrainingExercise> exercises;
    int target_duration_minutes{0};
    std::int64_t generated_at_ms{0};
    std::string coaching_decision_id;
    std::string model_snapshot_id;
    std::string model_version;
    std::string taxonomy_version;
    std::string mapping_version;
    std::string coaching_policy_version;
    std::string training_engine_version;
    std::string training_config_fingerprint;
    std::string catalog_version;
    std::string session_version{"training-session/1.0"};
    bool operator==(const TrainingSession&) const = default;
};

std::string stable_training_session_id(const TrainingSession& session);
std::string training_session_identity_seed(const TrainingSession& session);
std::string serialize(const TrainingSession& session);
std::optional<TrainingSession> deserialize_training_session(
    std::string_view encoded,std::string* error = nullptr);

} // namespace chess_coach::training
