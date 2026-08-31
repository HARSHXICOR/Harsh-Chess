#pragma once

#include "chess_coach/training_result/training_result.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training_result {

enum class TrainingCapability { Recognition, Calculation, DecisionExecution };

struct LearningEvidenceSource {
    std::string result_schema_version;
    std::string evaluator_version;
    std::string session_version;
    std::string training_engine_version;
    std::string training_config_fingerprint;
    std::string catalog_version;
    std::string content_version;
    std::string coaching_decision_id;
    std::string model_snapshot_id;
    bool operator==(const LearningEvidenceSource&) const = default;
};

class TrainingLearningEvidence final {
public:
    TrainingLearningEvidence(
        std::string evidence_id,std::string player_id,std::string session_id,
        std::string exercise_id,std::string result_id,std::string content_id,
        player::SkillId skill,training::TrainingTaskType task_type,
        training::TrainingDifficulty difficulty,TrainingCapability capability,
        TrainingOutcome outcome,bool solved,bool exact_solution,std::size_t attempt_count,
        std::size_t hints_used,std::int64_t active_time_ms,std::int64_t elapsed_time_ms,
        std::int64_t observed_at_ms,std::vector<std::string> supporting_attempt_ids,
        LearningEvidenceSource source,
        std::string schema_version="training-learning-evidence/1.0");

    const std::string& evidence_id() const { return evidence_id_; }
    const std::string& player_id() const { return player_id_; }
    const std::string& session_id() const { return session_id_; }
    const std::string& exercise_id() const { return exercise_id_; }
    const std::string& result_id() const { return result_id_; }
    const std::string& content_id() const { return content_id_; }
    player::SkillId skill() const { return skill_; }
    training::TrainingTaskType task_type() const { return task_type_; }
    training::TrainingDifficulty difficulty() const { return difficulty_; }
    TrainingCapability capability() const { return capability_; }
    TrainingOutcome outcome() const { return outcome_; }
    bool solved() const { return solved_; }
    bool exact_solution() const { return exact_solution_; }
    std::size_t attempt_count() const { return attempt_count_; }
    std::size_t hints_used() const { return hints_used_; }
    std::int64_t active_time_ms() const { return active_time_ms_; }
    std::int64_t elapsed_time_ms() const { return elapsed_time_ms_; }
    std::int64_t observed_at_ms() const { return observed_at_ms_; }
    const std::vector<std::string>& supporting_attempt_ids() const { return supporting_attempt_ids_; }
    const LearningEvidenceSource& source() const { return source_; }
    const std::string& schema_version() const { return schema_version_; }
    bool operator==(const TrainingLearningEvidence&) const = default;

private:
    const std::string evidence_id_,player_id_,session_id_,exercise_id_,result_id_,content_id_;
    const player::SkillId skill_;
    const training::TrainingTaskType task_type_;
    const training::TrainingDifficulty difficulty_;
    const TrainingCapability capability_;
    const TrainingOutcome outcome_;
    const bool solved_,exact_solution_;
    const std::size_t attempt_count_,hints_used_;
    const std::int64_t active_time_ms_,elapsed_time_ms_,observed_at_ms_;
    const std::vector<std::string> supporting_attempt_ids_;
    const LearningEvidenceSource source_;
    const std::string schema_version_;
};

TrainingCapability capability_for(training::TrainingTaskType task_type);
std::string stable_learning_evidence_id(const TrainingResult& result,
                                        std::string_view schema_version="training-learning-evidence/1.0");
std::optional<TrainingLearningEvidence> adapt_learning_evidence(
    const TrainingResult& result,std::string* error = nullptr);
std::string serialize(const TrainingLearningEvidence& evidence);
std::optional<TrainingLearningEvidence> deserialize_learning_evidence(
    std::string_view encoded,std::string* error = nullptr);

} // namespace chess_coach::training_result
