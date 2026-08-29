#pragma once

#include <string>
#include <vector>

namespace chess_coach {

enum class SkillId { ThreatRecognition, TacticalVision, Calculation, KingSafety, PieceSafety, Development, PawnStructure, EndgameTechnique };
enum class Outcome { Success, Failure, Partial };
struct SkillEvent { SkillId skill; Outcome outcome; double difficulty; double confidence; long long occurred_at_ms; };
struct SkillState { SkillId skill; double rating{50}; double confidence{0}; int attempts{0}; double recent_success{0.5}; long long last_practiced_ms{0}; };
struct Recommendation { SkillId skill; double priority; std::string reason; };

class PlayerModel {
public:
    void record(const SkillEvent& event);
    const SkillState& state(SkillId skill) const;
    std::vector<SkillState> states() const;
private:
    std::vector<SkillState> states_;
};

class TrainingPlanner {
public:
    std::vector<Recommendation> recommend(const PlayerModel& model, int available_minutes, long long now_ms) const;
};

std::string skill_id_name(SkillId skill);
} // namespace chess_coach
