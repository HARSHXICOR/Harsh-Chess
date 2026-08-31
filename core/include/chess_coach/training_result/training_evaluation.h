#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace chess_coach::training_result {

enum class TrainingCompletionStatus { Completed, Abandoned };
enum class ResponseJudgment {
    ExactSolution,
    AcceptedMove,
    IncorrectLegalResponse,
    IllegalMoveSequence,
    MalformedResponse
};
enum class TrainingOutcome { SolvedFirstAttempt, SolvedAfterRetries, Unsolved, Abandoned };

struct EvaluatedAttempt {
    std::string attempt_id;
    ResponseJudgment judgment{ResponseJudgment::IncorrectLegalResponse};
    bool operator==(const EvaluatedAttempt&) const = default;
};

struct TrainingEvaluation {
    TrainingCompletionStatus completion_status{TrainingCompletionStatus::Completed};
    TrainingOutcome outcome{TrainingOutcome::Unsolved};
    bool solved{false};
    std::optional<std::size_t> solved_attempt_index;
    std::size_t attempt_count{0};
    std::size_t hints_used{0};
    std::int64_t active_time_ms{0};
    std::int64_t elapsed_time_ms{0};
    bool exact_solution{false};
    std::vector<EvaluatedAttempt> attempts;
    std::string evaluator_version{"training-evaluator/1.0"};
    bool operator==(const TrainingEvaluation&) const = default;
};

} // namespace chess_coach::training_result
