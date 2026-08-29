#include "chess_coach/training/training_engine.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>

namespace chess_coach::training {

std::string TrainingEngineConfig::fingerprint() const {
    std::ostringstream out;out<<std::setprecision(std::numeric_limits<double>::max_digits10)
        <<"engine-version="<<engine_version<<";decision-schema="<<supported_decision_schema
        <<";seconds-per-exercise="<<seconds_per_exercise<<";maximum-exercises="<<maximum_exercises
        <<";primary-share="<<primary_objective_share;return out.str();
}

bool TrainingEngineConfig::validate(std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(engine_version.empty()||supported_decision_schema.empty())
        return fail("training engine version coordinates are incomplete");
    if(seconds_per_exercise<=0||maximum_exercises==0||maximum_exercises>100)
        return fail("training exercise limits are invalid");
    if(!(primary_objective_share>0.0&&primary_objective_share<=1.0))
        return fail("primary objective share is outside (0,1]");
    if(error)error->clear();return true;
}

std::optional<TrainingSession> TrainingEngine::generate(
    const coaching::CoachingDecision& decision,const TrainingContentCatalog& catalog,
    const TrainingSessionRequest& request,std::string* error) const {
    auto fail=[error](std::string message)->std::optional<TrainingSession>{
        if(error)*error=std::move(message);return std::nullopt;};
    std::string validation_error;
    if(!config_.validate(&validation_error))return fail(validation_error);
    auto validated_decision=coaching::deserialize_coaching_decision(
        coaching::serialize(decision),&validation_error);
    if(!validated_decision||*validated_decision!=decision)return fail("coaching decision is invalid");
    if(decision.schema_version!=config_.supported_decision_schema||
       decision.status!=coaching::CoachingDecisionStatus::PrioritiesSelected||!decision.primary_skill)
        return fail("coaching decision does not select a training objective");
    if(!catalog.valid())return fail("training catalog is invalid: "+catalog.error());
    if(catalog.version().empty())return fail("training catalog version is empty");
    if(request.player_id.empty()||request.player_id!=decision.player_id||
       request.target_duration_minutes<=0||request.generated_at_ms<decision.decided_at_ms)
        return fail("training session request is invalid");

    const auto duration_seconds=static_cast<long long>(request.target_duration_minutes)*60;
    const std::size_t desired=std::min(config_.maximum_exercises,
        static_cast<std::size_t>(std::max(1LL,(duration_seconds+config_.seconds_per_exercise-1)/
                                              config_.seconds_per_exercise)));
    const std::size_t primary_target=std::max<std::size_t>(1,
        static_cast<std::size_t>(std::ceil(static_cast<double>(desired)*config_.primary_objective_share)));
    auto primary_content=catalog.for_skill(*decision.primary_skill);
    if(primary_content.empty())return fail("no content exists for the primary coaching objective");
    std::vector<std::vector<TrainingContent>> secondary_content;
    for(const auto skill:decision.secondary_skills)secondary_content.push_back(catalog.for_skill(skill));

    std::vector<TrainingContent> selected;std::set<std::string> selected_ids;
    auto take=[&](const TrainingContent& content){
        if(selected.size()>=desired||!selected_ids.insert(content.content_id).second)return false;
        selected.push_back(content);return true;};
    std::size_t primary_index=0;
    while(primary_index<primary_content.size()&&selected.size()<primary_target)
        take(primary_content[primary_index++]);
    std::vector<std::size_t> secondary_indices(secondary_content.size(),0);
    bool progress=true;
    while(selected.size()<desired&&progress){
        progress=false;
        for(std::size_t skill_index=0;skill_index<secondary_content.size()&&selected.size()<desired;++skill_index){
            auto& index=secondary_indices[skill_index];
            if(index<secondary_content[skill_index].size()){
                progress=take(secondary_content[skill_index][index++])||progress;
            }
        }
    }
    while(primary_index<primary_content.size()&&selected.size()<desired)
        take(primary_content[primary_index++]);
    progress=true;
    while(selected.size()<desired&&progress){
        progress=false;
        for(std::size_t skill_index=0;skill_index<secondary_content.size()&&selected.size()<desired;++skill_index){
            auto& index=secondary_indices[skill_index];
            if(index<secondary_content[skill_index].size())
                progress=take(secondary_content[skill_index][index++])||progress;
        }
    }

    TrainingSession session;
    session.player_id=request.player_id;session.primary_objective=*decision.primary_skill;
    session.secondary_objectives=decision.secondary_skills;
    session.target_duration_minutes=request.target_duration_minutes;
    session.generated_at_ms=request.generated_at_ms;session.coaching_decision_id=decision.decision_id;
    session.model_snapshot_id=decision.model_snapshot_id;session.model_version=decision.model_version;
    session.taxonomy_version=decision.taxonomy_version;session.mapping_version=decision.mapping_version;
    session.coaching_policy_version=decision.policy_version;
    session.training_engine_version=config_.engine_version;
    session.training_config_fingerprint=config_.fingerprint();session.catalog_version=catalog.version();
    const std::string seed=training_session_identity_seed(session);
    for(std::size_t index=0;index<selected.size();++index)
        session.exercises.push_back({stable_training_exercise_id(seed,index,selected[index].content_id),
                                     index,std::move(selected[index])});
    session.session_id=stable_training_session_id(session);
    if(error)error->clear();return session;
}

bool TrainingEngine::accepts(const TrainingSession& session,
                             const coaching::CoachingDecision& decision,
                             const TrainingContentCatalog& catalog) const {
    std::string error;const auto validated=deserialize_training_session(serialize(session),&error);
    if(!validated||*validated!=session)return false;
    const auto expected=generate(decision,catalog,
        {session.player_id,session.target_duration_minutes,session.generated_at_ms},&error);
    return expected&&*expected==session;
}

} // namespace chess_coach::training
