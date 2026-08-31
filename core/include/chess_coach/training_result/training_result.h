#pragma once

#include "chess_coach/training/training_content.h"
#include "chess_coach/training_result/training_attempt.h"
#include "chess_coach/training_result/training_evaluation.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training_result {

struct TrainingResultSource {
    std::string coaching_decision_id;
    std::string model_snapshot_id;
    std::string model_version;
    std::string taxonomy_version;
    std::string mapping_version;
    std::string coaching_policy_version;
    std::string training_engine_version;
    std::string training_config_fingerprint;
    std::string catalog_version;
    std::string session_version;
    std::int64_t session_generated_at_ms{0};
    bool operator==(const TrainingResultSource&) const = default;
};

class TrainingResult final {
public:
    TrainingResult(std::string result_id,std::string player_id,std::string session_id,
                   std::string exercise_id,std::int64_t completed_at_ms,
                   std::vector<TrainingAttempt> attempts,TrainingEvaluation evaluation,
                   training::TrainingContent content,TrainingResultSource source,
                   std::string schema_version="training-result/1.0");

    const std::string& result_id() const { return result_id_; }
    const std::string& player_id() const { return player_id_; }
    const std::string& session_id() const { return session_id_; }
    const std::string& exercise_id() const { return exercise_id_; }
    std::int64_t completed_at_ms() const { return completed_at_ms_; }
    const std::vector<TrainingAttempt>& attempts() const { return attempts_; }
    const TrainingEvaluation& evaluation() const { return evaluation_; }
    const training::TrainingContent& content() const { return content_; }
    const TrainingResultSource& source() const { return source_; }
    const std::string& schema_version() const { return schema_version_; }
    bool operator==(const TrainingResult&) const = default;

private:
    const std::string result_id_;
    const std::string player_id_;
    const std::string session_id_;
    const std::string exercise_id_;
    const std::int64_t completed_at_ms_;
    const std::vector<TrainingAttempt> attempts_;
    const TrainingEvaluation evaluation_;
    const training::TrainingContent content_;
    const TrainingResultSource source_;
    const std::string schema_version_;
};

std::string stable_training_result_id(const TrainingResult& result);
std::string serialize(const TrainingResult& result);
std::optional<TrainingResult> deserialize_training_result(
    std::string_view encoded,std::string* error = nullptr);

} // namespace chess_coach::training_result
