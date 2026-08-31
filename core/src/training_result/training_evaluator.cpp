#include "chess_coach/training_result/training_evaluator.h"

#include "chess_coach/chess_core.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace chess_coach::training_result {
namespace {

ResponseJudgment judge(const training::TrainingContent& content,const TrainingAttempt& attempt) {
    auto position=Position::from_fen(content.fen);if(!position)return ResponseJudgment::MalformedResponse;
    for(const auto& text:attempt.submitted_moves()){
        auto move=Position::move_from_uci(text);if(!move)return ResponseJudgment::MalformedResponse;
        if(!position->apply(*move))return ResponseJudgment::IllegalMoveSequence;
    }
    if(content.task_type==training::TrainingTaskType::CalculateSequence)
        return attempt.submitted_moves()==content.solution_moves?ResponseJudgment::ExactSolution:ResponseJudgment::IncorrectLegalResponse;
    if(attempt.submitted_moves().size()==1){
        if(attempt.submitted_moves().front()==content.solution_moves.front())return ResponseJudgment::ExactSolution;
        if(std::binary_search(content.acceptable_moves.begin(),content.acceptable_moves.end(),attempt.submitted_moves().front()))
            return ResponseJudgment::AcceptedMove;
    }
    return ResponseJudgment::IncorrectLegalResponse;
}

bool is_solved(ResponseJudgment judgment) {
    return judgment==ResponseJudgment::ExactSolution||judgment==ResponseJudgment::AcceptedMove;
}

} // namespace

bool TrainingEvaluatorConfig::validate(std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(evaluator_version!="training-evaluator/1.0")return fail("unsupported training evaluator version");
    if(maximum_attempts==0||maximum_attempts>1000)return fail("maximum training attempts is outside its domain");
    if(error)error->clear();return true;
}

std::optional<TrainingResult> TrainingEvaluator::evaluate(
    const training::TrainingSession& session,std::string_view exercise_id,
    const std::vector<TrainingAttempt>& attempts,TrainingCompletionStatus completion_status,
    std::int64_t completed_at_ms,std::string* error) const {
    auto fail=[error](std::string message)->std::optional<TrainingResult>{if(error)*error=std::move(message);return std::nullopt;};
    std::string config_error;if(!config_.validate(&config_error))return fail(config_error);
    std::string session_error;auto canonical=training::deserialize_training_session(training::serialize(session),&session_error);
    if(!canonical||*canonical!=session)return fail(session_error.empty()?"training session is not canonical":session_error);
    if(completion_status<TrainingCompletionStatus::Completed||completion_status>TrainingCompletionStatus::Abandoned)
        return fail("training completion status is invalid");
    if(completed_at_ms<session.generated_at_ms)return fail("training result predates its session");
    const auto exercise=std::find_if(session.exercises.begin(),session.exercises.end(),[exercise_id](const auto& value){
        return value.exercise_id==exercise_id;});
    if(exercise==session.exercises.end())return fail("training exercise is not in the session");
    if(attempts.size()>config_.maximum_attempts)return fail("training attempt limit exceeded");
    if(completion_status==TrainingCompletionStatus::Completed&&attempts.empty())return fail("completed training requires an attempt");

    TrainingEvaluation evaluation;evaluation.completion_status=completion_status;evaluation.attempt_count=attempts.size();
    evaluation.evaluator_version=config_.evaluator_version;std::size_t previous_hints=0;std::int64_t previous_completed=session.generated_at_ms;
    bool solved=false;std::int64_t active=0;
    for(std::size_t index=0;index<attempts.size();++index){const auto& attempt=attempts[index];
        if(attempt.player_id()!=session.player_id||attempt.session_id()!=session.session_id||
           attempt.exercise_id()!=exercise_id||attempt.attempt_index()!=index)
            return fail("training attempt does not match its session trajectory");
        std::string attempt_error;auto canonical_attempt=deserialize_training_attempt(serialize(attempt),&attempt_error);
        if(!canonical_attempt||*canonical_attempt!=attempt)return fail(attempt_error.empty()?"training attempt is not canonical":attempt_error);
        if(attempt.started_at_ms()<session.generated_at_ms||attempt.started_at_ms()<previous_completed||
           attempt.completed_at_ms()>completed_at_ms||attempt.hints_used_before()<previous_hints)
            return fail("training attempt timeline is not canonical");
        if(solved)return fail("training trajectory continues after a solved attempt");
        const auto judgment=judge(exercise->content,attempt);evaluation.attempts.push_back({attempt.attempt_id(),judgment});
        if(is_solved(judgment)){solved=true;evaluation.solved_attempt_index=index;evaluation.exact_solution=judgment==ResponseJudgment::ExactSolution;}
        active+=attempt.completed_at_ms()-attempt.started_at_ms();previous_completed=attempt.completed_at_ms();
        previous_hints=attempt.hints_used_before();
    }
    if(completion_status==TrainingCompletionStatus::Abandoned&&solved)return fail("solved training cannot be abandoned");
    evaluation.solved=solved;evaluation.hints_used=attempts.empty()?0:attempts.back().hints_used_before();
    evaluation.active_time_ms=active;evaluation.elapsed_time_ms=attempts.empty()?0:completed_at_ms-attempts.front().started_at_ms();
    evaluation.outcome=completion_status==TrainingCompletionStatus::Abandoned?TrainingOutcome::Abandoned:
        solved?(evaluation.solved_attempt_index==0?TrainingOutcome::SolvedFirstAttempt:TrainingOutcome::SolvedAfterRetries):TrainingOutcome::Unsolved;
    TrainingResultSource source{session.coaching_decision_id,session.model_snapshot_id,session.model_version,
        session.taxonomy_version,session.mapping_version,session.coaching_policy_version,
        session.training_engine_version,session.training_config_fingerprint,session.catalog_version,session.session_version,
        session.generated_at_ms};
    TrainingResult provisional("",session.player_id,session.session_id,std::string(exercise_id),completed_at_ms,
        attempts,evaluation,exercise->content,std::move(source));
    TrainingResult result(stable_training_result_id(provisional),session.player_id,session.session_id,
        std::string(exercise_id),completed_at_ms,attempts,evaluation,exercise->content,provisional.source());
    if(error)error->clear();return result;
}

} // namespace chess_coach::training_result
