#pragma once

#include "chess_coach/player/skill.h"

#include <optional>

namespace chess_coach::coaching {

enum class CoachingRationaleCode {
    CurriculumUnavailable,
    InsufficientEvidence,
    InsufficientIndependentGames,
    LowModelConfidence,
    CurrentEstimateAbovePriorityThreshold,
    LowCurrentEstimate,
    RecentEvidence,
    StaleEvidence,
    DecliningTrend,
    StableTrend,
    ImprovingTrend,
    RecentPriorityCooldown,
    PrerequisiteUnknown,
    PrerequisiteBelowReadiness,
    PrerequisiteDeclining,
    PrerequisiteForDependent,
    EligibleCandidate,
    SelectedPrimary,
    SelectedSecondary
};

struct CoachingRationale {
    CoachingRationaleCode code{CoachingRationaleCode::InsufficientEvidence};
    std::optional<player::SkillId> related_skill;
    std::optional<double> value;
    bool operator==(const CoachingRationale&) const = default;
};

} // namespace chess_coach::coaching
