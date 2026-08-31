#include "chess_coach/training_result/training_result.h"

#include "chess_coach/chess_core.h"
#include "codec.h"

#include <algorithm>
#include <utility>

namespace chess_coach::training_result {
namespace {

ResponseJudgment expected_judgment(const training::TrainingContent& content,const TrainingAttempt& attempt) {
    auto position=Position::from_fen(content.fen);if(!position)return ResponseJudgment::MalformedResponse;
    for(const auto& text:attempt.submitted_moves()){auto move=Position::move_from_uci(text);
        if(!move)return ResponseJudgment::MalformedResponse;if(!position->apply(*move))return ResponseJudgment::IllegalMoveSequence;}
    if(content.task_type==training::TrainingTaskType::CalculateSequence)
        return attempt.submitted_moves()==content.solution_moves?ResponseJudgment::ExactSolution:ResponseJudgment::IncorrectLegalResponse;
    if(attempt.submitted_moves().size()==1){
        if(attempt.submitted_moves().front()==content.solution_moves.front())return ResponseJudgment::ExactSolution;
        if(std::binary_search(content.acceptable_moves.begin(),content.acceptable_moves.end(),attempt.submitted_moves().front()))
            return ResponseJudgment::AcceptedMove;
    }return ResponseJudgment::IncorrectLegalResponse;
}

std::vector<std::string> semantic_tokens(const TrainingResult& result) {
    const auto& evaluation=result.evaluation();const auto& source=result.source();
    std::vector<std::string> tokens{result.schema_version(),result.player_id(),result.session_id(),result.exercise_id(),
        std::to_string(result.completed_at_ms()),training::serialize(result.content()),
        std::to_string(result.attempts().size())};
    for(const auto& attempt:result.attempts())tokens.push_back(serialize(attempt));
    tokens.insert(tokens.end(),{std::to_string(static_cast<int>(evaluation.completion_status)),
        std::to_string(static_cast<int>(evaluation.outcome)),evaluation.solved?"1":"0",
        evaluation.solved_attempt_index?std::to_string(*evaluation.solved_attempt_index):"-1",
        std::to_string(evaluation.attempt_count),std::to_string(evaluation.hints_used),
        std::to_string(evaluation.active_time_ms),std::to_string(evaluation.elapsed_time_ms),
        evaluation.exact_solution?"1":"0",std::to_string(evaluation.attempts.size())});
    for(const auto& attempt:evaluation.attempts){tokens.push_back(attempt.attempt_id);tokens.push_back(std::to_string(static_cast<int>(attempt.judgment)));}
    tokens.insert(tokens.end(),{evaluation.evaluator_version,source.coaching_decision_id,source.model_snapshot_id,
        source.model_version,source.taxonomy_version,source.mapping_version,source.coaching_policy_version,
        source.training_engine_version,source.training_config_fingerprint,source.catalog_version,source.session_version,
        std::to_string(source.session_generated_at_ms)});
    return tokens;
}

bool validate(const TrainingResult& result,std::string* error) {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};const auto& e=result.evaluation();
    if(result.schema_version()!="training-result/1.0"||result.player_id().empty()||result.session_id().empty()||
       result.exercise_id().empty()||result.completed_at_ms()<0)return fail("training result identity is invalid");
    std::string content_error;if(!training::validate_training_content(result.content(),&content_error))return fail(content_error);
    if(e.completion_status<TrainingCompletionStatus::Completed||e.completion_status>TrainingCompletionStatus::Abandoned||
       e.outcome<TrainingOutcome::SolvedFirstAttempt||e.outcome>TrainingOutcome::Abandoned||
       e.attempt_count!=result.attempts().size()||e.attempts.size()!=result.attempts().size()||
       e.active_time_ms<0||e.elapsed_time_ms<0||e.active_time_ms>e.elapsed_time_ms||
       e.evaluator_version!="training-evaluator/1.0")return fail("training evaluation is invalid");
    if(e.completion_status==TrainingCompletionStatus::Completed&&result.attempts().empty())return fail("completed training requires an attempt");
    bool solved=false;std::optional<std::size_t> solved_index;std::int64_t active=0;
    for(std::size_t i=0;i<result.attempts().size();++i){const auto& attempt=result.attempts()[i];
        std::string attempt_error;auto decoded=deserialize_training_attempt(serialize(attempt),&attempt_error);
        if(!decoded||*decoded!=attempt)return fail(attempt_error);
        if(attempt.player_id()!=result.player_id()||attempt.session_id()!=result.session_id()||
           attempt.exercise_id()!=result.exercise_id()||attempt.attempt_index()!=i||
           attempt.started_at_ms()<result.source().session_generated_at_ms||
           attempt.completed_at_ms()>result.completed_at_ms()||(i&&attempt.started_at_ms()<result.attempts()[i-1].completed_at_ms())||
           (i&&attempt.hints_used_before()<result.attempts()[i-1].hints_used_before()))return fail("training result trajectory is invalid");
        if(e.attempts[i].attempt_id!=attempt.attempt_id()||e.attempts[i].judgment<ResponseJudgment::ExactSolution||
           e.attempts[i].judgment>ResponseJudgment::MalformedResponse||
           e.attempts[i].judgment!=expected_judgment(result.content(),attempt))return fail("evaluated attempt is invalid");
        const bool accepted=e.attempts[i].judgment==ResponseJudgment::ExactSolution||e.attempts[i].judgment==ResponseJudgment::AcceptedMove;
        if(solved)return fail("training result continues after a solution");if(accepted){solved=true;solved_index=i;}
        active+=attempt.completed_at_ms()-attempt.started_at_ms();
    }
    const auto hints=result.attempts().empty()?0:result.attempts().back().hints_used_before();
    const auto elapsed=result.attempts().empty()?0:result.completed_at_ms()-result.attempts().front().started_at_ms();
    const auto expected=e.completion_status==TrainingCompletionStatus::Abandoned?TrainingOutcome::Abandoned:
        solved?(solved_index==0?TrainingOutcome::SolvedFirstAttempt:TrainingOutcome::SolvedAfterRetries):TrainingOutcome::Unsolved;
    if((e.completion_status==TrainingCompletionStatus::Abandoned&&solved)||e.solved!=solved||e.solved_attempt_index!=solved_index||
       e.hints_used!=hints||e.active_time_ms!=active||e.elapsed_time_ms!=elapsed||e.outcome!=expected||
       e.exact_solution!=(solved&&e.attempts[*solved_index].judgment==ResponseJudgment::ExactSolution))
        return fail("training evaluation summary is inconsistent");
    const auto& s=result.source();if(s.coaching_decision_id.empty()||s.model_snapshot_id.empty()||s.model_version.empty()||
       s.taxonomy_version.empty()||s.mapping_version.empty()||s.coaching_policy_version.empty()||s.training_engine_version.empty()||
       s.training_config_fingerprint.empty()||s.catalog_version.empty()||s.session_version!="training-session/1.0"||
       s.session_generated_at_ms<0||result.completed_at_ms()<s.session_generated_at_ms)
        return fail("training result provenance is incomplete");
    if(result.result_id().size()!=36||!result.result_id().starts_with("tr1_")||result.result_id()!=stable_training_result_id(result))
        return fail("training result ID is not canonical");if(error)error->clear();return true;
}

} // namespace

TrainingResult::TrainingResult(std::string result_id,std::string player_id,std::string session_id,
    std::string exercise_id,std::int64_t completed_at_ms,std::vector<TrainingAttempt> attempts,
    TrainingEvaluation evaluation,training::TrainingContent content,TrainingResultSource source,std::string schema_version)
    :result_id_(std::move(result_id)),player_id_(std::move(player_id)),session_id_(std::move(session_id)),
     exercise_id_(std::move(exercise_id)),completed_at_ms_(completed_at_ms),attempts_(std::move(attempts)),
     evaluation_(std::move(evaluation)),content_(std::move(content)),source_(std::move(source)),schema_version_(std::move(schema_version)){}

std::string stable_training_result_id(const TrainingResult& result) {
    return detail::digest128("tr1_",detail::canonical(semantic_tokens(result)));
}

std::string serialize(const TrainingResult& result) {
    auto tokens=semantic_tokens(result);tokens.insert(tokens.begin(),result.result_id());return detail::encode_record("TR1",tokens);
}

std::optional<TrainingResult> deserialize_training_result(std::string_view encoded,std::string* error) {
    auto fail=[error](std::string message)->std::optional<TrainingResult>{if(error)*error=std::move(message);return std::nullopt;};
    std::vector<std::string> t;if(!detail::decode_record(encoded,"TR1",t)||t.size()<30)return fail("unsupported or invalid training result format");
    std::size_t c=0;auto next=[&]()->const std::string*{return c<t.size()?&t[c++]:nullptr;};
    const auto* id=next();const auto* schema=next();const auto* player=next();const auto* session=next();const auto* exercise=next();const auto* completed=next();const auto* content_token=next();const auto* attempt_count_token=next();
    std::int64_t completed_at=0;std::size_t attempt_count=0;if(!id||!schema||!player||!session||!exercise||!completed||!content_token||!attempt_count_token||
       !detail::parse_integer(*completed,completed_at)||!detail::parse_integer(*attempt_count_token,attempt_count)||attempt_count>1000)return fail("invalid training result header");
    std::string content_error;auto content=training::deserialize_training_content(*content_token,&content_error);if(!content)return fail(content_error);
    std::vector<TrainingAttempt> attempts;for(std::size_t i=0;i<attempt_count;++i){const auto* token=next();if(!token)return fail("missing training attempt");
        std::string attempt_error;auto attempt=deserialize_training_attempt(*token,&attempt_error);if(!attempt)return fail(attempt_error);attempts.push_back(std::move(*attempt));}
    const auto* completion=next();const auto* outcome=next();const auto* solved_token=next();const auto* solved_index_token=next();
    const auto* evaluation_count=next();const auto* hints=next();const auto* active=next();const auto* elapsed=next();const auto* exact=next();const auto* judged_count_token=next();
    int completion_value=0,outcome_value=0,solved_value=0,exact_value=0;long long solved_index=-1;std::size_t judged_count=0;
    TrainingEvaluation e;if(!completion||!outcome||!solved_token||!solved_index_token||!evaluation_count||!hints||!active||!elapsed||!exact||!judged_count_token||
       !detail::parse_integer(*completion,completion_value)||!detail::parse_integer(*outcome,outcome_value)||!detail::parse_integer(*solved_token,solved_value)||
       !detail::parse_integer(*solved_index_token,solved_index)||!detail::parse_integer(*evaluation_count,e.attempt_count)||!detail::parse_integer(*hints,e.hints_used)||
       !detail::parse_integer(*active,e.active_time_ms)||!detail::parse_integer(*elapsed,e.elapsed_time_ms)||!detail::parse_integer(*exact,exact_value)||
       !detail::parse_integer(*judged_count_token,judged_count)||judged_count>1000||(solved_value!=0&&solved_value!=1)||(exact_value!=0&&exact_value!=1))return fail("invalid training evaluation");
    e.completion_status=static_cast<TrainingCompletionStatus>(completion_value);e.outcome=static_cast<TrainingOutcome>(outcome_value);e.solved=solved_value;e.exact_solution=exact_value;
    if(solved_index>=0)e.solved_attempt_index=static_cast<std::size_t>(solved_index);
    for(std::size_t i=0;i<judged_count;++i){const auto* attempt_id=next();const auto* judgment=next();int value=0;if(!attempt_id||!judgment||!detail::parse_integer(*judgment,value))return fail("invalid evaluated attempt");e.attempts.push_back({*attempt_id,static_cast<ResponseJudgment>(value)});}
    const auto* evaluator=next();const auto* decision=next();const auto* model_id=next();const auto* model_version=next();const auto* taxonomy=next();const auto* mapping=next();const auto* policy=next();const auto* engine=next();const auto* config=next();const auto* catalog=next();const auto* session_version=next();const auto* generated=next();std::int64_t generated_at=0;
    if(!evaluator||!decision||!model_id||!model_version||!taxonomy||!mapping||!policy||!engine||!config||!catalog||!session_version||!generated||
       !detail::parse_integer(*generated,generated_at)||c!=t.size())return fail("invalid training result provenance");
    e.evaluator_version=*evaluator;TrainingResultSource source{*decision,*model_id,*model_version,*taxonomy,*mapping,*policy,*engine,*config,*catalog,*session_version,generated_at};
    TrainingResult result(*id,*player,*session,*exercise,completed_at,std::move(attempts),std::move(e),std::move(*content),std::move(source),*schema);
    if(!validate(result,error))return std::nullopt;if(error)error->clear();return result;
}

} // namespace chess_coach::training_result
