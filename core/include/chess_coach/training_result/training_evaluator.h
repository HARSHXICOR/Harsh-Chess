#pragma once

#include "chess_coach/training/training_session.h"
#include "chess_coach/training_result/training_result.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace chess_coach::training_result {

struct TrainingEvaluatorConfig {
    std::string evaluator_version{"training-evaluator/1.0"};
    std::size_t maximum_attempts{100};
    bool validate(std::string* error = nullptr) const;
};

class TrainingEvaluator {
public:
    explicit TrainingEvaluator(TrainingEvaluatorConfig config = {}):config_(std::move(config)){}
    const TrainingEvaluatorConfig& config() const { return config_; }

    std::optional<TrainingResult> evaluate(
        const training::TrainingSession& session,
        std::string_view exercise_id,
        const std::vector<TrainingAttempt>& attempts,
        TrainingCompletionStatus completion_status,
        std::int64_t completed_at_ms,
        std::string* error = nullptr) const;

private:
    TrainingEvaluatorConfig config_;
};

} // namespace chess_coach::training_result
