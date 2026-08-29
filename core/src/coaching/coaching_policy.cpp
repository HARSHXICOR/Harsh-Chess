#include "chess_coach/coaching/coaching_policy.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <utility>

namespace chess_coach::coaching {
namespace {

double bounded(double value) { return std::clamp(value,0.0,1.0); }

void add_rationale(CoachingCandidate& candidate,CoachingRationaleCode code,
                   std::optional<player::SkillId> related=std::nullopt,
                   std::optional<double> value=std::nullopt) {
    candidate.rationales.push_back({code,related,value});
}

bool validate_prerequisites(const std::vector<SkillPrerequisite>& prerequisites,
                            std::string* error) {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    std::set<std::pair<player::SkillId,player::SkillId>> edges;
    std::map<player::SkillId,std::vector<player::SkillId>> graph;
    for(const auto& edge:prerequisites){
        if(!player::skill_definition(edge.skill)||!player::skill_definition(edge.prerequisite)||
           edge.skill==edge.prerequisite)return fail("invalid coaching prerequisite");
        if(!edges.insert({edge.skill,edge.prerequisite}).second)
            return fail("duplicate coaching prerequisite");
        graph[edge.skill].push_back(edge.prerequisite);
    }
    std::set<player::SkillId> visiting,visited;
    const auto visit=[&](const auto& self,player::SkillId skill)->bool{
        if(visited.contains(skill))return true;
        if(!visiting.insert(skill).second)return false;
        for(const auto prerequisite:graph[skill])if(!self(self,prerequisite))return false;
        visiting.erase(skill);visited.insert(skill);return true;
    };
    for(const auto& definition:player::skill_definitions_v1())
        if(!visit(visit,definition.id))return fail("coaching prerequisite cycle");
    if(error)error->clear();
    return true;
}

double trend_factor(player::SkillTrend trend,const CoachingPolicyConfig& config) {
    switch(trend){
    case player::SkillTrend::Unknown:return config.unknown_trend_factor;
    case player::SkillTrend::Stable:return config.stable_trend_factor;
    case player::SkillTrend::Improving:return config.improving_trend_factor;
    case player::SkillTrend::Declining:return config.declining_trend_factor;
    }
    return 0.0;
}

CoachingRationaleCode trend_rationale(player::SkillTrend trend) {
    switch(trend){
    case player::SkillTrend::Declining:return CoachingRationaleCode::DecliningTrend;
    case player::SkillTrend::Stable:return CoachingRationaleCode::StableTrend;
    case player::SkillTrend::Improving:return CoachingRationaleCode::ImprovingTrend;
    case player::SkillTrend::Unknown:return CoachingRationaleCode::RecentEvidence;
    }
    return CoachingRationaleCode::RecentEvidence;
}

} // namespace

std::string CoachingPolicyConfig::fingerprint() const {
    std::ostringstream out;
    out<<std::setprecision(std::numeric_limits<double>::max_digits10)
       <<"policy-version="<<policy_version
       <<";supported-model="<<supported_model_version
       <<";supported-taxonomy="<<supported_taxonomy_version
       <<";supported-mapping="<<supported_mapping_version
       <<";minimum-evidence="<<minimum_evidence_count
       <<";minimum-games="<<minimum_independent_games
       <<";minimum-confidence="<<minimum_model_confidence
       <<";maximum-estimate="<<maximum_priority_estimate
       <<";prerequisite-ready="<<prerequisite_ready_estimate
       <<";recency-half-life="<<recency_half_life_ms
       <<";priority-cooldown="<<priority_cooldown_ms
       <<";declining-factor="<<declining_trend_factor
       <<";stable-factor="<<stable_trend_factor
       <<";improving-factor="<<improving_trend_factor
       <<";unknown-factor="<<unknown_trend_factor
       <<";dependency-bonus="<<blocked_dependency_bonus
       <<";maximum-secondary="<<maximum_secondary_skills;
    return out.str();
}

bool CoachingPolicyConfig::validate(std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(policy_version.empty()||supported_model_version.empty()||
       supported_taxonomy_version.empty()||supported_mapping_version.empty())
        return fail("coaching policy version coordinates are incomplete");
    if(minimum_evidence_count==0||minimum_independent_games==0)
        return fail("coaching evidence minimums must be positive");
    if(!(minimum_model_confidence>0.0&&minimum_model_confidence<=1.0)||
       !(maximum_priority_estimate>=0.0&&maximum_priority_estimate<=1.0)||
       !(prerequisite_ready_estimate>=0.0&&prerequisite_ready_estimate<=1.0))
        return fail("coaching policy threshold is outside its domain");
    if(recency_half_life_ms<=0||priority_cooldown_ms<=0)
        return fail("coaching time windows must be positive");
    if(!(declining_trend_factor>0.0&&stable_trend_factor>0.0&&
         improving_trend_factor>0.0&&unknown_trend_factor>0.0&&
         blocked_dependency_bonus>=0.0))
        return fail("coaching priority factor is invalid");
    if(error)error->clear();
    return true;
}

const std::vector<SkillPrerequisite>& coaching_prerequisites_v1() {
    using player::SkillId;
    static const std::vector<SkillPrerequisite> prerequisites{
        {SkillId::TacticalVision,SkillId::ThreatRecognition},
        {SkillId::TacticalAwareness,SkillId::ThreatRecognition},
        {SkillId::Calculation,SkillId::ThreatRecognition},
        {SkillId::Calculation,SkillId::TacticalVision}
    };
    return prerequisites;
}

CoachingPolicy::CoachingPolicy(CoachingPolicyConfig config,
                               std::vector<SkillPrerequisite> prerequisites)
    :config_(std::move(config)),prerequisites_(std::move(prerequisites)){
    std::sort(prerequisites_.begin(),prerequisites_.end(),[](const auto& left,const auto& right){
        if(left.skill!=right.skill)return left.skill<right.skill;
        return left.prerequisite<right.prerequisite;
    });
}

std::string CoachingPolicy::fingerprint() const {
    std::string result=config_.fingerprint()+";prerequisites=";
    for(const auto& edge:prerequisites_){
        result+=std::to_string(static_cast<int>(edge.skill));result.push_back('>');
        result+=std::to_string(static_cast<int>(edge.prerequisite));result.push_back(',');
    }
    return result;
}

CoachingDecision CoachingPolicy::decide(
    const player::ModelSnapshot& model,
    const std::vector<AvailableCurriculumSkill>& curriculum,
    const std::vector<RecentPriorityActivity>& recent_activity,
    std::string* error) const {
    auto fail=[error](std::string message){
        if(error)*error=std::move(message);return CoachingDecision{};
    };
    std::string validation_error;
    if(!config_.validate(&validation_error))return fail(validation_error);
    if(!validate_prerequisites(prerequisites_,&validation_error))return fail(validation_error);
    auto validated_model=player::deserialize_model_snapshot(player::serialize(model),&validation_error);
    if(!validated_model||*validated_model!=model)
        return fail("model snapshot identity is invalid");
    if(model.model_version!=config_.supported_model_version||
       model.taxonomy_version!=config_.supported_taxonomy_version||
       model.mapping_version!=config_.supported_mapping_version)
        return fail("model snapshot version is not supported by coaching policy");
    if(model.skills.size()!=player::skill_definitions_v1().size())
        return fail("model snapshot has an incomplete skill set");

    std::map<player::SkillId,const player::PlayerSkillState*> states;
    for(std::size_t index=0;index<model.skills.size();++index){
        const auto& state=model.skills[index];
        if(state.skill!=player::skill_definitions_v1()[index].id||
           !states.emplace(state.skill,&state).second)
            return fail("model skill states are not canonical");
    }

    std::map<player::SkillId,AvailableCurriculumSkill> curriculum_by_skill;
    for(const auto& item:curriculum){
        if(!player::skill_definition(item.skill)||!(item.training_value>0.0&&item.training_value<=1.0))
            return fail("available curriculum entry is invalid");
        if(!curriculum_by_skill.emplace(item.skill,item).second)
            return fail("duplicate available curriculum skill");
    }

    std::map<player::SkillId,std::int64_t> latest_activity;
    for(const auto& activity:recent_activity){
        if(!player::skill_definition(activity.skill)||activity.prioritized_at_ms<0||
           activity.prioritized_at_ms>model.as_of_timestamp_ms)
            return fail("recent priority activity is invalid");
        auto& latest=latest_activity[activity.skill];
        latest=std::max(latest,activity.prioritized_at_ms);
    }

    CoachingDecision decision;
    decision.player_id=model.player_id;
    decision.model_snapshot_id=model.snapshot_id;
    decision.model_version=model.model_version;
    decision.taxonomy_version=model.taxonomy_version;
    decision.mapping_version=model.mapping_version;
    decision.policy_version=config_.policy_version;
    decision.policy_config_fingerprint=fingerprint();
    decision.decided_at_ms=model.as_of_timestamp_ms;
    decision.constraints.minimum_evidence_count=config_.minimum_evidence_count;
    decision.constraints.minimum_independent_games=config_.minimum_independent_games;
    decision.constraints.minimum_model_confidence=config_.minimum_model_confidence;
    decision.constraints.maximum_priority_estimate=config_.maximum_priority_estimate;
    decision.constraints.prerequisite_ready_estimate=config_.prerequisite_ready_estimate;
    decision.constraints.maximum_secondary_skills=config_.maximum_secondary_skills;
    for(const auto& [skill,item]:curriculum_by_skill)
        if(item.available)decision.constraints.available_skills.push_back(skill);

    bool any_available=false,any_supported=false,any_need=false;
    for(const auto& definition:player::skill_definitions_v1()){
        const auto& state=*states.at(definition.id);
        CoachingCandidate candidate;
        candidate.skill=definition.id;
        candidate.components.weakness_signal=bounded(1.0-state.estimated_level);
        candidate.components.model_confidence=state.confidence;
        candidate.components.trend_factor=trend_factor(state.trend,config_);
        candidate.components.prerequisite_readiness=1.0;
        candidate.components.recent_activity_factor=1.0;
        candidate.components.dependency_factor=1.0;
        candidate.supporting_evidence_ids=state.supporting_evidence_ids;

        const auto curriculum_item=curriculum_by_skill.find(definition.id);
        if(curriculum_item==curriculum_by_skill.end()||!curriculum_item->second.available){
            candidate.eligibility=CandidateEligibility::CurriculumUnavailable;
            add_rationale(candidate,CoachingRationaleCode::CurriculumUnavailable);
            decision.candidates.push_back(std::move(candidate));continue;
        }
        any_available=true;
        candidate.components.curriculum_value=curriculum_item->second.training_value;
        if(state.evidence_count<config_.minimum_evidence_count||
           state.independent_game_count<config_.minimum_independent_games){
            candidate.eligibility=CandidateEligibility::InsufficientEvidence;
            if(state.evidence_count<config_.minimum_evidence_count)
                add_rationale(candidate,CoachingRationaleCode::InsufficientEvidence,std::nullopt,
                              static_cast<double>(state.evidence_count));
            if(state.independent_game_count<config_.minimum_independent_games)
                add_rationale(candidate,CoachingRationaleCode::InsufficientIndependentGames,std::nullopt,
                              static_cast<double>(state.independent_game_count));
            decision.candidates.push_back(std::move(candidate));continue;
        }
        if(state.confidence<config_.minimum_model_confidence){
            candidate.eligibility=CandidateEligibility::LowConfidence;
            add_rationale(candidate,CoachingRationaleCode::LowModelConfidence,std::nullopt,state.confidence);
            decision.candidates.push_back(std::move(candidate));continue;
        }
        any_supported=true;
        if(state.estimated_level>config_.maximum_priority_estimate){
            candidate.eligibility=CandidateEligibility::NoCurrentNeed;
            add_rationale(candidate,CoachingRationaleCode::CurrentEstimateAbovePriorityThreshold,
                          std::nullopt,state.estimated_level);
            decision.candidates.push_back(std::move(candidate));continue;
        }
        any_need=true;
        candidate.eligibility=CandidateEligibility::Eligible;
        add_rationale(candidate,CoachingRationaleCode::LowCurrentEstimate,std::nullopt,state.estimated_level);

        if(state.last_observed_at_ms){
            const double age=static_cast<double>(model.as_of_timestamp_ms-*state.last_observed_at_ms);
            candidate.components.recency_factor=std::exp2(-age/static_cast<double>(config_.recency_half_life_ms));
            add_rationale(candidate,age<=config_.recency_half_life_ms?
                CoachingRationaleCode::RecentEvidence:CoachingRationaleCode::StaleEvidence,
                std::nullopt,candidate.components.recency_factor);
        }
        if(state.trend!=player::SkillTrend::Unknown)
            add_rationale(candidate,trend_rationale(state.trend),std::nullopt,
                          candidate.components.trend_factor);
        const auto activity=latest_activity.find(definition.id);
        if(activity!=latest_activity.end()){
            const auto age=model.as_of_timestamp_ms-activity->second;
            if(age<config_.priority_cooldown_ms){
                candidate.components.recent_activity_factor=
                    0.5+0.5*static_cast<double>(age)/static_cast<double>(config_.priority_cooldown_ms);
                add_rationale(candidate,CoachingRationaleCode::RecentPriorityCooldown,std::nullopt,
                              candidate.components.recent_activity_factor);
            }
        }
        decision.candidates.push_back(std::move(candidate));
    }

    std::map<player::SkillId,std::size_t> blocked_dependents;
    for(auto& candidate:decision.candidates){
        if(candidate.eligibility!=CandidateEligibility::Eligible)continue;
        for(const auto& edge:prerequisites_){
            if(edge.skill!=candidate.skill)continue;
            const auto& prerequisite=*states.at(edge.prerequisite);
            bool ready=true;
            if(prerequisite.evidence_count<config_.minimum_evidence_count||
               prerequisite.independent_game_count<config_.minimum_independent_games||
               prerequisite.confidence<config_.minimum_model_confidence){
                ready=false;
                add_rationale(candidate,CoachingRationaleCode::PrerequisiteUnknown,
                              edge.prerequisite,prerequisite.confidence);
            }else if(prerequisite.estimated_level<config_.prerequisite_ready_estimate){
                ready=false;
                add_rationale(candidate,CoachingRationaleCode::PrerequisiteBelowReadiness,
                              edge.prerequisite,prerequisite.estimated_level);
            }else if(prerequisite.trend==player::SkillTrend::Declining){
                ready=false;
                add_rationale(candidate,CoachingRationaleCode::PrerequisiteDeclining,
                              edge.prerequisite,prerequisite.estimated_level);
            }else{
                candidate.components.prerequisite_readiness=std::min(
                    candidate.components.prerequisite_readiness,prerequisite.estimated_level);
            }
            if(!ready){candidate.eligibility=CandidateEligibility::PrerequisiteNotReady;
                       blocked_dependents[edge.prerequisite]++;}
        }
        if(candidate.eligibility==CandidateEligibility::PrerequisiteNotReady)
            candidate.components.prerequisite_readiness=0.0;
    }

    for(auto& candidate:decision.candidates){
        const auto blocked=blocked_dependents.find(candidate.skill);
        if(blocked!=blocked_dependents.end()&&candidate.eligibility==CandidateEligibility::Eligible){
            candidate.components.dependency_factor=1.0+
                config_.blocked_dependency_bonus*static_cast<double>(blocked->second);
            add_rationale(candidate,CoachingRationaleCode::PrerequisiteForDependent,std::nullopt,
                          static_cast<double>(blocked->second));
        }
        if(candidate.eligibility!=CandidateEligibility::Eligible){candidate.priority_score=0.0;continue;}
        const auto& component=candidate.components;
        candidate.priority_score=component.weakness_signal*component.model_confidence*
            component.recency_factor*component.trend_factor*component.curriculum_value*
            component.prerequisite_readiness*component.recent_activity_factor*
            component.dependency_factor;
        add_rationale(candidate,CoachingRationaleCode::EligibleCandidate,std::nullopt,
                      candidate.priority_score);
    }

    std::vector<std::size_t> ranked;
    for(std::size_t index=0;index<decision.candidates.size();++index)
        if(decision.candidates[index].eligibility==CandidateEligibility::Eligible)ranked.push_back(index);
    std::sort(ranked.begin(),ranked.end(),[&](std::size_t left,std::size_t right){
        const auto& a=decision.candidates[left];const auto& b=decision.candidates[right];
        if(a.priority_score!=b.priority_score)return a.priority_score>b.priority_score;
        return player::skill_key(a.skill)<player::skill_key(b.skill);
    });

    if(ranked.empty()){
        if(!any_available)decision.status=CoachingDecisionStatus::NoAvailableCurriculum;
        else if(any_supported&&!any_need)decision.status=CoachingDecisionStatus::NoPriorityNeeded;
        else decision.status=CoachingDecisionStatus::InsufficientEvidence;
    }else{
        decision.status=CoachingDecisionStatus::PrioritiesSelected;
        auto& primary=decision.candidates[ranked.front()];
        decision.primary_skill=primary.skill;decision.confidence=primary.components.model_confidence;
        decision.priority=primary.priority_score;
        add_rationale(primary,CoachingRationaleCode::SelectedPrimary);
        decision.rationale=primary.rationales;
        std::set<std::string> selected_evidence(primary.supporting_evidence_ids.begin(),
                                                primary.supporting_evidence_ids.end());
        const std::size_t secondary_count=std::min(config_.maximum_secondary_skills,
                                                   ranked.size()-1);
        for(std::size_t index=0;index<secondary_count;++index){
            auto& secondary=decision.candidates[ranked[index+1]];
            decision.secondary_skills.push_back(secondary.skill);
            add_rationale(secondary,CoachingRationaleCode::SelectedSecondary);
            selected_evidence.insert(secondary.supporting_evidence_ids.begin(),
                                     secondary.supporting_evidence_ids.end());
        }
        decision.supporting_evidence_ids.assign(selected_evidence.begin(),selected_evidence.end());
    }
    decision.decision_id=stable_coaching_decision_id(decision);
    if(error)error->clear();
    return decision;
}

bool CoachingPolicy::accepts(const CoachingDecision& decision,
                             const player::ModelSnapshot& model) const {
    std::string error;
    const auto validated=deserialize_coaching_decision(serialize(decision),&error);
    return validated&&*validated==decision&&
        decision.model_snapshot_id==model.snapshot_id&&
        decision.model_version==model.model_version&&
        decision.taxonomy_version==model.taxonomy_version&&
        decision.mapping_version==model.mapping_version&&
        model.model_version==config_.supported_model_version&&
        model.taxonomy_version==config_.supported_taxonomy_version&&
        model.mapping_version==config_.supported_mapping_version&&
        decision.policy_version==config_.policy_version&&
        decision.policy_config_fingerprint==fingerprint()&&
        model.snapshot_id==player::stable_snapshot_id(model);
}

} // namespace chess_coach::coaching
