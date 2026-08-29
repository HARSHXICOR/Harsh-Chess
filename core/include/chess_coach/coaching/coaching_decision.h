#pragma once

#include "chess_coach/coaching/coaching_candidate.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::coaching {

enum class CoachingDecisionStatus {
    PrioritiesSelected,
    InsufficientEvidence,
    NoAvailableCurriculum,
    NoPriorityNeeded
};

struct CoachingDecisionConstraints {
    std::size_t minimum_evidence_count{0};
    std::size_t minimum_independent_games{0};
    double minimum_model_confidence{0.0};
    double maximum_priority_estimate{0.0};
    double prerequisite_ready_estimate{0.0};
    std::size_t maximum_secondary_skills{0};
    std::vector<player::SkillId> available_skills;
    bool operator==(const CoachingDecisionConstraints&) const = default;
};

struct CoachingDecision {
    std::string decision_id;
    std::string player_id;
    CoachingDecisionStatus status{CoachingDecisionStatus::InsufficientEvidence};
    std::optional<player::SkillId> primary_skill;
    std::vector<player::SkillId> secondary_skills;
    double confidence{0.0};
    double priority{0.0};
    std::vector<CoachingRationale> rationale;
    std::vector<std::string> supporting_evidence_ids;
    std::string model_snapshot_id;
    std::string model_version;
    std::string taxonomy_version;
    std::string mapping_version;
    std::string policy_version;
    std::string policy_config_fingerprint;
    std::string schema_version{"coaching-decision/1.0"};
    std::int64_t decided_at_ms{0};
    CoachingDecisionConstraints constraints;
    std::vector<CoachingCandidate> candidates;
    bool operator==(const CoachingDecision&) const = default;
};

std::string stable_coaching_decision_id(const CoachingDecision& decision);
std::string serialize(const CoachingDecision& decision);
std::optional<CoachingDecision> deserialize_coaching_decision(
    std::string_view encoded, std::string* error = nullptr);

} // namespace chess_coach::coaching
