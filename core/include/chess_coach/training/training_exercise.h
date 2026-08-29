#pragma once

#include "chess_coach/training/training_content.h"

#include <cstddef>
#include <string>

namespace chess_coach::training {

struct TrainingExercise {
    std::string exercise_id;
    std::size_t ordinal{0};
    TrainingContent content;
    bool operator==(const TrainingExercise&) const = default;
};

std::string stable_training_exercise_id(std::string_view session_identity_seed,
                                        std::size_t ordinal,
                                        std::string_view content_id);

} // namespace chess_coach::training
