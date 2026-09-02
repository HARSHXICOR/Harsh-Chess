#pragma once

#include "chess_coach/player/skill.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace chess_coach::player {

enum class SkillTrend { Unknown, Stable, Improving, Declining };
enum class RetentionEstimate { Unknown };

struct PlayerSkillState {
    SkillId skill{SkillId::ThreatRecognition};
    double estimated_level{0.5};
    double confidence{0.0};
    std::size_t evidence_count{0};
    std::size_t game_evidence_count{0};
    std::size_t training_evidence_count{0};
    std::size_t independent_game_count{0};
    std::size_t independent_training_session_count{0};
    std::size_t distinct_training_content_count{0};
    std::size_t recognition_evidence_count{0};
    std::size_t calculation_evidence_count{0};
    std::size_t execution_evidence_count{0};
    std::optional<double> recent_performance;
    std::optional<double> historical_performance;
    SkillTrend trend{SkillTrend::Unknown};
    RetentionEstimate retention{RetentionEstimate::Unknown};
    std::optional<std::int64_t> last_observed_at_ms;
    std::string model_version;
    std::string mapping_version;
    std::vector<std::string> supporting_evidence_ids;
    bool operator==(const PlayerSkillState&) const = default;
};

} // namespace chess_coach::player
