#pragma once

#include "chess_coach/player/evidence_mapping.h"
#include "chess_coach/player/model_snapshot.h"
#include "chess_coach/player/skill_graph.h"
#include "chess_coach/player/training_evidence_policy.h"
#include "chess_coach/player_evidence/evidence.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace chess_coach::player {

struct PlayerModelConfig {
    std::string model_version{"player-model/1.1"};
    std::int64_t recency_half_life_ms{30LL * 24 * 60 * 60 * 1000};
    std::int64_t recent_window_ms{30LL * 24 * 60 * 60 * 1000};
    double neutral_prior{0.5};
    double prior_strength{3.0};
    double per_game_weight_cap{1.5};
    double per_training_session_weight_cap{1.25};
    double per_training_content_weight_cap{1.0};
    double confidence_scale{6.0};
    double trend_threshold{0.08};
    std::size_t minimum_trend_observations{2};

    std::string fingerprint() const;
    bool validate(std::string* error = nullptr) const;
};

class PlayerModel {
public:
    explicit PlayerModel(PlayerModelConfig config = {},
                         const SkillGraph& graph = skill_graph_v1(),
                         const EvidenceMapping& mapping = evidence_mapping_v1(),
                         TrainingEvidencePolicy training_policy = TrainingEvidencePolicy{});

    const PlayerModelConfig& config() const { return config_; }
    const SkillGraph& graph() const { return graph_; }
    const EvidenceMapping& mapping() const { return mapping_; }
    const TrainingEvidencePolicy& training_policy() const { return training_policy_; }

    ModelSnapshot build(
        std::string player_id, std::int64_t as_of_timestamp_ms,
        const std::vector<player_evidence::PlayerEvidence>& evidence,
        std::string* error = nullptr) const;
    ModelSnapshot build(
        std::string player_id, std::int64_t as_of_timestamp_ms,
        const std::vector<player_evidence::PlayerEvidence>& game_evidence,
        const std::vector<training_result::TrainingLearningEvidence>& training_evidence,
        std::string* error = nullptr) const;
    bool accepts(const ModelSnapshot& snapshot) const;

private:
    PlayerModelConfig config_;
    SkillGraph graph_;
    EvidenceMapping mapping_;
    TrainingEvidencePolicy training_policy_;
};

} // namespace chess_coach::player
