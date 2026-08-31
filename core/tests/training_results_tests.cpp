#include "chess_coach/training_result/learning_evidence_store.h"
#include "chess_coach/training_result/training_evaluator.h"
#include "chess_coach/training_result/training_result_store.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>

using namespace chess_coach;
using namespace chess_coach::player;
using namespace chess_coach::training;
using namespace chess_coach::training_result;

namespace {

TrainingContent content(TrainingTaskType task=TrainingTaskType::FindBestMove) {
    TrainingContent value;value.fen="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    value.skill=SkillId::ThreatRecognition;value.task_type=task;value.difficulty=TrainingDifficulty::Foundation;
    value.solution_moves=task==TrainingTaskType::CalculateSequence?std::vector<std::string>{"e2e4","e7e5"}:std::vector<std::string>{"e2e4"};
    value.acceptable_moves={"b1c3","e2e4"};value.explanation_reference="concept://threat-recognition";
    value.source={TrainingContentSourceKind::Curated,"results-test","1.0"};value.content_id=stable_training_content_id(value);
    assert(validate_training_content(value));return value;
}

TrainingSession session(TrainingTaskType task=TrainingTaskType::FindBestMove) {
    TrainingSession value;value.player_id="player-1";value.primary_objective=SkillId::ThreatRecognition;
    value.target_duration_minutes=10;value.generated_at_ms=1000;value.coaching_decision_id="decision-1";
    value.model_snapshot_id="model-1";value.model_version="player-model/1.0";value.taxonomy_version="skill-taxonomy/1.0";
    value.mapping_version="evidence-mapping/1.0";value.coaching_policy_version="coaching-policy/1.0";
    value.training_engine_version="training-engine/1.0";value.training_config_fingerprint="config-1";value.catalog_version="training-catalog/1.0";
    const auto item=content(task);const auto seed=training_session_identity_seed(value);
    value.exercises.push_back({stable_training_exercise_id(seed,0,item.content_id),0,item});value.session_id=stable_training_session_id(value);
    assert(deserialize_training_session(training::serialize(value)));return value;
}

TrainingAttempt attempt(const TrainingSession& session,std::size_t index,std::int64_t start,std::int64_t end,
                        std::vector<std::string> moves,std::size_t hints=0) {
    TrainingAttemptInput input{session.player_id,session.session_id,session.exercises.front().exercise_id,index,start,end,
        std::move(moves),hints,{"android-test","1.0",TrainingInputMethod::ImportedTest}};
    auto value=make_training_attempt(std::move(input));assert(value);return *value;
}

TrainingResult solved_result() {
    const auto s=session();std::vector<TrainingAttempt> attempts{
        attempt(s,0,1100,1200,{"not-uci"}),attempt(s,1,1300,1450,{"e2e4"},1)};
    auto result=TrainingEvaluator{}.evaluate(s,s.exercises.front().exercise_id,attempts,
        TrainingCompletionStatus::Completed,1500);assert(result);return *result;
}

void test_attempt_capture_and_lossless_serialization() {
    const auto s=session();const auto value=attempt(s,0,1100,1200,{"bad|move"},2);
    assert(value.attempt_id().starts_with("ta1_")&&value.submitted_moves()==std::vector<std::string>{"bad|move"});
    std::string error;auto decoded=deserialize_training_attempt(serialize(value),&error);
    assert(decoded&&*decoded==value&&error.empty());assert(!deserialize_training_attempt(serialize(value)+"|00",&error));
}

void test_deterministic_trajectory_evaluation() {
    const auto result=solved_result();const auto& e=result.evaluation();
    assert(e.outcome==TrainingOutcome::SolvedAfterRetries&&e.solved&&e.solved_attempt_index==1&&e.exact_solution);
    assert(e.attempt_count==2&&e.hints_used==1&&e.active_time_ms==250&&e.elapsed_time_ms==400);
    assert(e.attempts[0].judgment==ResponseJudgment::MalformedResponse&&e.attempts[1].judgment==ResponseJudgment::ExactSolution);
    std::string error;auto decoded=deserialize_training_result(serialize(result),&error);
    assert(decoded&&*decoded==result&&error.empty()&&result.result_id().starts_with("tr1_"));

    const auto s=session();auto illegal=attempt(s,0,1100,1200,{"e2e5"});
    auto illegal_result=TrainingEvaluator{}.evaluate(s,s.exercises.front().exercise_id,{illegal},TrainingCompletionStatus::Completed,1250);
    assert(illegal_result&&illegal_result->evaluation().attempts[0].judgment==ResponseJudgment::IllegalMoveSequence&&
           illegal_result->evaluation().outcome==TrainingOutcome::Unsolved);
    auto accepted=attempt(s,0,1100,1200,{"b1c3"});auto accepted_result=TrainingEvaluator{}.evaluate(
        s,s.exercises.front().exercise_id,{accepted},TrainingCompletionStatus::Completed,1250);
    assert(accepted_result&&accepted_result->evaluation().attempts[0].judgment==ResponseJudgment::AcceptedMove&&!accepted_result->evaluation().exact_solution);
    auto abandoned=TrainingEvaluator{}.evaluate(s,s.exercises.front().exercise_id,{},TrainingCompletionStatus::Abandoned,1250);
    assert(abandoned&&abandoned->evaluation().outcome==TrainingOutcome::Abandoned&&abandoned->evaluation().elapsed_time_ms==0);
}

void test_calculation_and_invalid_trajectories_stop() {
    const auto s=session(TrainingTaskType::CalculateSequence);std::string error;
    auto partial=attempt(s,0,1100,1200,{"e2e4"});auto result=TrainingEvaluator{}.evaluate(
        s,s.exercises.front().exercise_id,{partial},TrainingCompletionStatus::Completed,1250,&error);
    assert(result&&!result->evaluation().solved&&result->evaluation().attempts[0].judgment==ResponseJudgment::IncorrectLegalResponse);
    auto exact=attempt(s,0,1100,1200,{"e2e4","e7e5"});auto exact_result=TrainingEvaluator{}.evaluate(
        s,s.exercises.front().exercise_id,{exact},TrainingCompletionStatus::Completed,1250,&error);assert(exact_result&&exact_result->evaluation().exact_solution);
    auto retry=attempt(s,1,1150,1300,{"e2e4","e7e5"});
    assert(!TrainingEvaluator{}.evaluate(s,s.exercises.front().exercise_id,{partial,retry},TrainingCompletionStatus::Completed,1350,&error));
    auto after=attempt(s,1,1300,1400,{"e2e4","e7e5"});
    assert(!TrainingEvaluator{}.evaluate(s,s.exercises.front().exercise_id,{exact,after},TrainingCompletionStatus::Completed,1450,&error));
}

void test_learning_evidence_is_separate_and_auditable() {
    const auto result=solved_result();std::string error;auto evidence=adapt_learning_evidence(result,&error);
    assert(evidence&&error.empty()&&evidence->evidence_id().starts_with("tle1_")&&evidence->result_id()==result.result_id());
    assert(evidence->capability()==TrainingCapability::DecisionExecution&&evidence->attempt_count()==2&&
           evidence->supporting_attempt_ids()[1]==result.attempts()[1].attempt_id());
    auto decoded=deserialize_learning_evidence(serialize(*evidence),&error);assert(decoded&&*decoded==*evidence);
}

void test_append_only_memory_and_file_stores() {
    const auto result=solved_result();const auto evidence=*adapt_learning_evidence(result);std::string error;
    MemoryTrainingResultStore results;assert(results.append(result,&error)&&results.append(result,&error)&&results.size()==1);
    MemoryTrainingLearningEvidenceStore learning;assert(learning.append(evidence,&error)&&learning.append(evidence,&error)&&learning.size()==1);
    const auto unique=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto result_path=std::filesystem::temp_directory_path()/("training-results-"+std::to_string(unique)+".tr1");
    const auto evidence_path=std::filesystem::temp_directory_path()/("learning-evidence-"+std::to_string(unique)+".tle1");
    {FileTrainingResultStore file(result_path,&error);assert(error.empty()&&file.append(result,&error)&&file.size()==1);}
    {FileTrainingResultStore file(result_path,&error);assert(error.empty()&&file.get(result.result_id())==result&&file.size()==1);}
    {FileTrainingLearningEvidenceStore file(evidence_path,&error);assert(error.empty()&&file.append(evidence,&error)&&file.size()==1);}
    {FileTrainingLearningEvidenceStore file(evidence_path,&error);assert(error.empty()&&file.get(evidence.evidence_id())==evidence);}
    std::error_code ignored;std::filesystem::remove(result_path,ignored);std::filesystem::remove(evidence_path,ignored);
}

} // namespace

int main() {
    test_attempt_capture_and_lossless_serialization();test_deterministic_trajectory_evaluation();
    test_calculation_and_invalid_trajectories_stop();test_learning_evidence_is_separate_and_auditable();
    test_append_only_memory_and_file_stores();std::cout<<"all training results and evidence tests passed\n";
}
