#pragma once

#include "chess_coach/training_result/learning_evidence.h"

#include <string>
#include <utility>

namespace chess_coach::player {

struct InterpretedTrainingSignal {
    SkillId skill{SkillId::ThreatRecognition};
    training_result::TrainingCapability capability{training_result::TrainingCapability::Recognition};
    double reliability{0.0};
    double outcome{0.0};
};

struct TrainingEvidencePolicyConfig {
    std::string version{"training-evidence-policy/1.0"};
    double base_weight{0.8};
    double recognition_weight{0.85};
    double calculation_weight{1.0};
    double execution_weight{0.9};
    double accepted_move_factor{0.85};
    double retry_penalty{0.20};
    double hint_penalty{0.30};
    double abandoned_weight{0.30};

    std::string fingerprint() const;
    bool validate(std::string* error = nullptr) const;
};

class TrainingEvidencePolicy {
public:
    explicit TrainingEvidencePolicy(TrainingEvidencePolicyConfig config = {}):config_(std::move(config)){}
    const TrainingEvidencePolicyConfig& config() const { return config_; }
    std::optional<InterpretedTrainingSignal> interpret(
        const training_result::TrainingLearningEvidence& evidence,
        std::string* error = nullptr) const;
private:
    TrainingEvidencePolicyConfig config_;
};

} // namespace chess_coach::player
