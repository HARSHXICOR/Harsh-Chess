#pragma once

#include "chess_coach/coaching/coaching_rationale.h"

#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::coaching {

enum class CandidateEligibility {
    Eligible,
    CurriculumUnavailable,
    InsufficientEvidence,
    LowConfidence,
    NoCurrentNeed,
    PrerequisiteNotReady
};

struct PriorityComponents {
    double weakness_signal{0.0};
    double model_confidence{0.0};
    double recency_factor{0.0};
    double trend_factor{0.0};
    double curriculum_value{0.0};
    double prerequisite_readiness{0.0};
    double recent_activity_factor{0.0};
    double dependency_factor{0.0};
    bool operator==(const PriorityComponents&) const = default;
};

struct CoachingCandidate {
    player::SkillId skill{player::SkillId::ThreatRecognition};
    CandidateEligibility eligibility{CandidateEligibility::InsufficientEvidence};
    PriorityComponents components;
    double priority_score{0.0};
    std::vector<CoachingRationale> rationales;
    std::vector<std::string> supporting_evidence_ids;
    bool operator==(const CoachingCandidate&) const = default;
};

std::string_view candidate_eligibility_name(CandidateEligibility eligibility);
std::string_view rationale_code_name(CoachingRationaleCode code);

} // namespace chess_coach::coaching
