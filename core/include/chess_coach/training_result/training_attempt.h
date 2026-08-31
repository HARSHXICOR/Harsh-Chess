#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training_result {

enum class TrainingInputMethod { Board, Keyboard, ImportedTest };

struct TrainingAttemptSource {
    std::string client_instance_id;
    std::string client_version;
    TrainingInputMethod input_method{TrainingInputMethod::Board};
    bool operator==(const TrainingAttemptSource&) const = default;
};

struct TrainingAttemptInput {
    std::string player_id;
    std::string session_id;
    std::string exercise_id;
    std::size_t attempt_index{0};
    std::int64_t started_at_ms{0};
    std::int64_t completed_at_ms{0};
    std::vector<std::string> submitted_moves;
    std::size_t hints_used_before{0};
    TrainingAttemptSource source;
    bool operator==(const TrainingAttemptInput&) const = default;
};

class TrainingAttempt final {
public:
    TrainingAttempt(std::string attempt_id,TrainingAttemptInput input,
                    std::string schema_version="training-attempt/1.0");

    const std::string& attempt_id() const { return attempt_id_; }
    const std::string& player_id() const { return input_.player_id; }
    const std::string& session_id() const { return input_.session_id; }
    const std::string& exercise_id() const { return input_.exercise_id; }
    std::size_t attempt_index() const { return input_.attempt_index; }
    std::int64_t started_at_ms() const { return input_.started_at_ms; }
    std::int64_t completed_at_ms() const { return input_.completed_at_ms; }
    const std::vector<std::string>& submitted_moves() const { return input_.submitted_moves; }
    std::size_t hints_used_before() const { return input_.hints_used_before; }
    const TrainingAttemptSource& source() const { return input_.source; }
    const std::string& schema_version() const { return schema_version_; }
    const TrainingAttemptInput& input() const { return input_; }
    bool operator==(const TrainingAttempt&) const = default;

private:
    const std::string attempt_id_;
    const TrainingAttemptInput input_;
    const std::string schema_version_;
};

std::string stable_training_attempt_id(const TrainingAttemptInput& input,
                                       std::string_view schema_version="training-attempt/1.0");
std::optional<TrainingAttempt> make_training_attempt(
    TrainingAttemptInput input,std::string* error = nullptr);
std::string serialize(const TrainingAttempt& attempt);
std::optional<TrainingAttempt> deserialize_training_attempt(
    std::string_view encoded,std::string* error = nullptr);

} // namespace chess_coach::training_result
