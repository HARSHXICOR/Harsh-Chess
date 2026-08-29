#include "chess_coach/coaching/coaching_candidate.h"

namespace chess_coach::coaching {

std::string_view candidate_eligibility_name(CandidateEligibility eligibility) {
    switch(eligibility){
    case CandidateEligibility::Eligible:return "eligible";
    case CandidateEligibility::CurriculumUnavailable:return "curriculum-unavailable";
    case CandidateEligibility::InsufficientEvidence:return "insufficient-evidence";
    case CandidateEligibility::LowConfidence:return "low-confidence";
    case CandidateEligibility::NoCurrentNeed:return "no-current-need";
    case CandidateEligibility::PrerequisiteNotReady:return "prerequisite-not-ready";
    }
    return "unknown";
}

std::string_view rationale_code_name(CoachingRationaleCode code) {
    switch(code){
    case CoachingRationaleCode::CurriculumUnavailable:return "curriculum-unavailable";
    case CoachingRationaleCode::InsufficientEvidence:return "insufficient-evidence";
    case CoachingRationaleCode::InsufficientIndependentGames:return "insufficient-independent-games";
    case CoachingRationaleCode::LowModelConfidence:return "low-model-confidence";
    case CoachingRationaleCode::CurrentEstimateAbovePriorityThreshold:return "current-estimate-above-priority-threshold";
    case CoachingRationaleCode::LowCurrentEstimate:return "low-current-estimate";
    case CoachingRationaleCode::RecentEvidence:return "recent-evidence";
    case CoachingRationaleCode::StaleEvidence:return "stale-evidence";
    case CoachingRationaleCode::DecliningTrend:return "declining-trend";
    case CoachingRationaleCode::StableTrend:return "stable-trend";
    case CoachingRationaleCode::ImprovingTrend:return "improving-trend";
    case CoachingRationaleCode::RecentPriorityCooldown:return "recent-priority-cooldown";
    case CoachingRationaleCode::PrerequisiteUnknown:return "prerequisite-unknown";
    case CoachingRationaleCode::PrerequisiteBelowReadiness:return "prerequisite-below-readiness";
    case CoachingRationaleCode::PrerequisiteDeclining:return "prerequisite-declining";
    case CoachingRationaleCode::PrerequisiteForDependent:return "prerequisite-for-dependent";
    case CoachingRationaleCode::EligibleCandidate:return "eligible-candidate";
    case CoachingRationaleCode::SelectedPrimary:return "selected-primary";
    case CoachingRationaleCode::SelectedSecondary:return "selected-secondary";
    }
    return "unknown";
}

} // namespace chess_coach::coaching
