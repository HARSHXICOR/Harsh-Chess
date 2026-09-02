#pragma once

#include "chess_coach/coaching/coaching_decision.h"
#include "chess_coach/player/model_snapshot.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace chess_coach::coaching {

struct AvailableCurriculumSkill {
    player::SkillId skill{player::SkillId::ThreatRecognition};
    bool available{true};
    double training_value{1.0};
    bool operator==(const AvailableCurriculumSkill&) const = default;
};

struct RecentPriorityActivity {
    player::SkillId skill{player::SkillId::ThreatRecognition};
    std::int64_t prioritized_at_ms{0};
    bool operator==(const RecentPriorityActivity&) const = default;
};

struct SkillPrerequisite {
    player::SkillId skill{player::SkillId::Calculation};
    player::SkillId prerequisite{player::SkillId::ThreatRecognition};
    bool operator==(const SkillPrerequisite&) const = default;
};

struct CoachingPolicyConfig {
    std::string policy_version{"coaching-policy/1.0"};
    std::string supported_model_version{"player-model/1.1"};
    std::string supported_taxonomy_version{"skill-taxonomy/1.0"};
    std::string supported_mapping_version{"skill-mapping/1.0"};
    std::size_t minimum_evidence_count{3};
    std::size_t minimum_independent_games{2};
    double minimum_model_confidence{0.15};
    double maximum_priority_estimate{0.55};
    double prerequisite_ready_estimate{0.30};
    std::int64_t recency_half_life_ms{60LL*24*60*60*1000};
    std::int64_t priority_cooldown_ms{14LL*24*60*60*1000};
    double declining_trend_factor{1.2};
    double stable_trend_factor{1.0};
    double improving_trend_factor{0.75};
    double unknown_trend_factor{0.9};
    double blocked_dependency_bonus{0.15};
    std::size_t maximum_secondary_skills{2};

    std::string fingerprint() const;
    bool validate(std::string* error = nullptr) const;
};

const std::vector<SkillPrerequisite>& coaching_prerequisites_v1();

class CoachingPolicy {
public:
    explicit CoachingPolicy(CoachingPolicyConfig config = {},
                            std::vector<SkillPrerequisite> prerequisites =
                                coaching_prerequisites_v1());

    const CoachingPolicyConfig& config() const { return config_; }
    const std::vector<SkillPrerequisite>& prerequisites() const { return prerequisites_; }
    std::string fingerprint() const;

    CoachingDecision decide(
        const player::ModelSnapshot& model,
        const std::vector<AvailableCurriculumSkill>& curriculum,
        const std::vector<RecentPriorityActivity>& recent_activity = {},
        std::string* error = nullptr) const;
    bool accepts(const CoachingDecision& decision,
                 const player::ModelSnapshot& model) const;

private:
    CoachingPolicyConfig config_;
    std::vector<SkillPrerequisite> prerequisites_;
};

} // namespace chess_coach::coaching
