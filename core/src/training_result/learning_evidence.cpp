#include "chess_coach/training_result/learning_evidence.h"

#include "codec.h"

#include <utility>

namespace chess_coach::training_result {
namespace {

std::vector<std::string> semantic_tokens(const TrainingLearningEvidence& e) {
    const auto& s=e.source();std::vector<std::string> tokens{e.schema_version(),e.player_id(),e.session_id(),e.exercise_id(),
        e.result_id(),e.content_id(),std::to_string(static_cast<int>(e.skill())),std::to_string(static_cast<int>(e.task_type())),
        std::to_string(static_cast<int>(e.difficulty())),std::to_string(static_cast<int>(e.capability())),
        std::to_string(static_cast<int>(e.outcome())),e.solved()?"1":"0",e.exact_solution()?"1":"0",
        std::to_string(e.attempt_count()),std::to_string(e.hints_used()),std::to_string(e.active_time_ms()),
        std::to_string(e.elapsed_time_ms()),std::to_string(e.observed_at_ms()),std::to_string(e.supporting_attempt_ids().size())};
    tokens.insert(tokens.end(),e.supporting_attempt_ids().begin(),e.supporting_attempt_ids().end());
    tokens.insert(tokens.end(),{s.result_schema_version,s.evaluator_version,s.session_version,s.training_engine_version,
        s.training_config_fingerprint,s.catalog_version,s.content_version,s.coaching_decision_id,s.model_snapshot_id});return tokens;
}

bool validate(const TrainingLearningEvidence& e,std::string* error) {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};const auto& s=e.source();
    if(e.schema_version()!="training-learning-evidence/1.0"||e.player_id().empty()||e.session_id().empty()||
       e.exercise_id().empty()||e.result_id().empty()||e.content_id().empty()||!player::skill_definition(e.skill())||
       e.task_type()<training::TrainingTaskType::FindBestMove||e.task_type()>training::TrainingTaskType::CalculateSequence||
       e.difficulty()<training::TrainingDifficulty::Foundation||e.difficulty()>training::TrainingDifficulty::Expert||
       e.capability()!=capability_for(e.task_type())||e.outcome()<TrainingOutcome::SolvedFirstAttempt||e.outcome()>TrainingOutcome::Abandoned)
        return fail("training learning evidence domain is invalid");
    const bool expected_solved=e.outcome()==TrainingOutcome::SolvedFirstAttempt||e.outcome()==TrainingOutcome::SolvedAfterRetries;
    if(e.solved()!=expected_solved||(e.exact_solution()&&!e.solved())||e.attempt_count()!=e.supporting_attempt_ids().size()||
       e.active_time_ms()<0||e.elapsed_time_ms()<0||e.active_time_ms()>e.elapsed_time_ms()||e.observed_at_ms()<0)
        return fail("training learning evidence summary is inconsistent");
    if((e.outcome()==TrainingOutcome::SolvedFirstAttempt&&e.attempt_count()!=1)||
       (e.outcome()==TrainingOutcome::SolvedAfterRetries&&e.attempt_count()<2)||
       (e.outcome()==TrainingOutcome::Unsolved&&e.attempt_count()==0))return fail("training learning evidence outcome is inconsistent");
    for(const auto& id:e.supporting_attempt_ids())if(id.empty())return fail("supporting training attempt ID is empty");
    if(s.result_schema_version!="training-result/1.0"||s.evaluator_version!="training-evaluator/1.0"||
       s.session_version!="training-session/1.0"||s.training_engine_version.empty()||s.training_config_fingerprint.empty()||
       s.catalog_version.empty()||s.content_version!="training-content/1.0"||s.coaching_decision_id.empty()||s.model_snapshot_id.empty())
        return fail("training learning evidence provenance is incomplete");
    if(e.evidence_id().size()!=37||!e.evidence_id().starts_with("tle1_")||
       e.evidence_id()!=detail::digest128("tle1_",detail::canonical(semantic_tokens(e))))
        return fail("training learning evidence ID is not canonical");if(error)error->clear();return true;
}

} // namespace

TrainingLearningEvidence::TrainingLearningEvidence(std::string evidence_id,std::string player_id,
    std::string session_id,std::string exercise_id,std::string result_id,std::string content_id,
    player::SkillId skill,training::TrainingTaskType task_type,training::TrainingDifficulty difficulty,
    TrainingCapability capability,TrainingOutcome outcome,bool solved,bool exact_solution,std::size_t attempt_count,
    std::size_t hints_used,std::int64_t active_time_ms,std::int64_t elapsed_time_ms,std::int64_t observed_at_ms,
    std::vector<std::string> supporting_attempt_ids,LearningEvidenceSource source,std::string schema_version)
    :evidence_id_(std::move(evidence_id)),player_id_(std::move(player_id)),session_id_(std::move(session_id)),
     exercise_id_(std::move(exercise_id)),result_id_(std::move(result_id)),content_id_(std::move(content_id)),skill_(skill),
     task_type_(task_type),difficulty_(difficulty),capability_(capability),outcome_(outcome),solved_(solved),
     exact_solution_(exact_solution),attempt_count_(attempt_count),hints_used_(hints_used),active_time_ms_(active_time_ms),
     elapsed_time_ms_(elapsed_time_ms),observed_at_ms_(observed_at_ms),supporting_attempt_ids_(std::move(supporting_attempt_ids)),
     source_(std::move(source)),schema_version_(std::move(schema_version)){}

TrainingCapability capability_for(training::TrainingTaskType task_type) {
    if(task_type==training::TrainingTaskType::IdentifyThreat)return TrainingCapability::Recognition;
    if(task_type==training::TrainingTaskType::CalculateSequence)return TrainingCapability::Calculation;
    return TrainingCapability::DecisionExecution;
}

std::string stable_learning_evidence_id(const TrainingResult& result,std::string_view schema_version) {
    auto adapted=adapt_learning_evidence(result);if(!adapted)return {};
    if(schema_version==adapted->schema_version())return adapted->evidence_id();
    return {};
}

std::optional<TrainingLearningEvidence> adapt_learning_evidence(const TrainingResult& result,std::string* error) {
    auto fail=[error](std::string message)->std::optional<TrainingLearningEvidence>{if(error)*error=std::move(message);return std::nullopt;};
    std::string result_error;auto canonical=deserialize_training_result(serialize(result),&result_error);
    if(!canonical||*canonical!=result)return fail(result_error.empty()?"training result is not canonical":result_error);
    std::vector<std::string> ids;ids.reserve(result.attempts().size());for(const auto& attempt:result.attempts())ids.push_back(attempt.attempt_id());
    LearningEvidenceSource source{result.schema_version(),result.evaluation().evaluator_version,result.source().session_version,
        result.source().training_engine_version,result.source().training_config_fingerprint,result.source().catalog_version,
        result.content().content_version,result.source().coaching_decision_id,result.source().model_snapshot_id};
    TrainingLearningEvidence provisional("",result.player_id(),result.session_id(),result.exercise_id(),result.result_id(),
        result.content().content_id,result.content().skill,result.content().task_type,result.content().difficulty,
        capability_for(result.content().task_type),result.evaluation().outcome,result.evaluation().solved,
        result.evaluation().exact_solution,result.evaluation().attempt_count,result.evaluation().hints_used,
        result.evaluation().active_time_ms,result.evaluation().elapsed_time_ms,result.completed_at_ms(),ids,source);
    const auto id=detail::digest128("tle1_",detail::canonical(semantic_tokens(provisional)));
    TrainingLearningEvidence evidence(id,result.player_id(),result.session_id(),result.exercise_id(),result.result_id(),
        result.content().content_id,result.content().skill,result.content().task_type,result.content().difficulty,
        capability_for(result.content().task_type),result.evaluation().outcome,result.evaluation().solved,
        result.evaluation().exact_solution,result.evaluation().attempt_count,result.evaluation().hints_used,
        result.evaluation().active_time_ms,result.evaluation().elapsed_time_ms,result.completed_at_ms(),std::move(ids),std::move(source));
    if(!validate(evidence,error))return std::nullopt;if(error)error->clear();return evidence;
}

std::string serialize(const TrainingLearningEvidence& evidence) {
    auto tokens=semantic_tokens(evidence);tokens.insert(tokens.begin(),evidence.evidence_id());return detail::encode_record("TLE1",tokens);
}

std::optional<TrainingLearningEvidence> deserialize_learning_evidence(std::string_view encoded,std::string* error) {
    auto fail=[error](std::string message)->std::optional<TrainingLearningEvidence>{if(error)*error=std::move(message);return std::nullopt;};
    std::vector<std::string> t;if(!detail::decode_record(encoded,"TLE1",t)||t.size()<29)return fail("unsupported or invalid learning evidence format");
    std::size_t c=0;auto next=[&]()->const std::string*{return c<t.size()?&t[c++]:nullptr;};
    const auto* id=next();const auto* schema=next();const auto* player_id=next();const auto* session_id=next();const auto* exercise_id=next();
    const auto* result_id=next();const auto* content_id=next();const auto* skill=next();const auto* task=next();const auto* difficulty=next();
    const auto* capability=next();const auto* outcome=next();const auto* solved=next();const auto* exact=next();const auto* attempts=next();
    const auto* hints=next();const auto* active=next();const auto* elapsed=next();const auto* observed=next();const auto* support_count=next();
    int skill_v=0,task_v=0,difficulty_v=0,capability_v=0,outcome_v=0,solved_v=0,exact_v=0;std::size_t attempt_count=0,hints_v=0,count=0;
    std::int64_t active_v=0,elapsed_v=0,observed_v=0;
    if(!id||!schema||!player_id||!session_id||!exercise_id||!result_id||!content_id||!skill||!task||!difficulty||!capability||!outcome||!solved||!exact||!attempts||!hints||!active||!elapsed||!observed||!support_count||
       !detail::parse_integer(*skill,skill_v)||!detail::parse_integer(*task,task_v)||!detail::parse_integer(*difficulty,difficulty_v)||
       !detail::parse_integer(*capability,capability_v)||!detail::parse_integer(*outcome,outcome_v)||!detail::parse_integer(*solved,solved_v)||
       !detail::parse_integer(*exact,exact_v)||!detail::parse_integer(*attempts,attempt_count)||!detail::parse_integer(*hints,hints_v)||
       !detail::parse_integer(*active,active_v)||!detail::parse_integer(*elapsed,elapsed_v)||!detail::parse_integer(*observed,observed_v)||
       !detail::parse_integer(*support_count,count)||count>1000||(solved_v!=0&&solved_v!=1)||(exact_v!=0&&exact_v!=1))return fail("invalid learning evidence summary");
    std::vector<std::string> support;for(std::size_t i=0;i<count;++i){const auto* token=next();if(!token)return fail("missing supporting attempt ID");support.push_back(*token);}
    const auto* result_schema=next();const auto* evaluator=next();const auto* session_version=next();const auto* engine=next();const auto* config=next();
    const auto* catalog=next();const auto* content_version=next();const auto* decision=next();const auto* model=next();
    if(!result_schema||!evaluator||!session_version||!engine||!config||!catalog||!content_version||!decision||!model||c!=t.size())return fail("invalid learning evidence provenance");
    LearningEvidenceSource source{*result_schema,*evaluator,*session_version,*engine,*config,*catalog,*content_version,*decision,*model};
    TrainingLearningEvidence evidence(*id,*player_id,*session_id,*exercise_id,*result_id,*content_id,
        static_cast<player::SkillId>(skill_v),static_cast<training::TrainingTaskType>(task_v),static_cast<training::TrainingDifficulty>(difficulty_v),
        static_cast<TrainingCapability>(capability_v),static_cast<TrainingOutcome>(outcome_v),solved_v,exact_v,attempt_count,hints_v,
        active_v,elapsed_v,observed_v,std::move(support),std::move(source),*schema);
    if(!validate(evidence,error))return std::nullopt;if(error)error->clear();return evidence;
}

} // namespace chess_coach::training_result
