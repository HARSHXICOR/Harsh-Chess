#pragma once

#include "chess_coach/coaching/coaching_decision.h"
#include "chess_coach/training/training_catalog.h"
#include "chess_coach/training/training_session.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace chess_coach::training {

struct TrainingEngineConfig {
    std::string engine_version{"training-engine/1.0"};
    std::string supported_decision_schema{"coaching-decision/1.0"};
    int seconds_per_exercise{90};
    std::size_t maximum_exercises{20};
    double primary_objective_share{0.7};

    std::string fingerprint() const;
    bool validate(std::string* error = nullptr) const;
};

struct TrainingSessionRequest {
    std::string player_id;
    int target_duration_minutes{20};
    std::int64_t generated_at_ms{0};
    bool operator==(const TrainingSessionRequest&) const = default;
};

class TrainingEngine {
public:
    explicit TrainingEngine(TrainingEngineConfig config = {}):config_(std::move(config)){}

    const TrainingEngineConfig& config() const { return config_; }
    std::optional<TrainingSession> generate(
        const coaching::CoachingDecision& decision,
        const TrainingContentCatalog& catalog,
        const TrainingSessionRequest& request,
        std::string* error = nullptr) const;
    bool accepts(const TrainingSession& session,
                 const coaching::CoachingDecision& decision,
                 const TrainingContentCatalog& catalog) const;

private:
    TrainingEngineConfig config_;
};

} // namespace chess_coach::training
