#pragma once

#include "chess_coach/player/skill.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training {

enum class TrainingTaskType {
    FindBestMove,
    FindWinningCapture,
    IdentifyThreat,
    FindDefensiveMove,
    CalculateSequence
};

enum class TrainingDifficulty { Foundation=1, Developing=2, Intermediate=3, Advanced=4, Expert=5 };
enum class TrainingContentSourceKind { Bundled, Curated, Generated, PlayerDerived };

struct TrainingContentSource {
    TrainingContentSourceKind kind{TrainingContentSourceKind::Bundled};
    std::string source_id;
    std::string source_version;
    bool operator==(const TrainingContentSource&) const = default;
};

struct TrainingContent {
    std::string content_id;
    std::string fen;
    player::SkillId skill{player::SkillId::ThreatRecognition};
    TrainingTaskType task_type{TrainingTaskType::FindBestMove};
    TrainingDifficulty difficulty{TrainingDifficulty::Foundation};
    std::vector<std::string> solution_moves;
    std::vector<std::string> acceptable_moves;
    std::string explanation_reference;
    TrainingContentSource source;
    std::map<std::string,std::string> metadata;
    std::string content_version{"training-content/1.0"};
    bool operator==(const TrainingContent&) const = default;
};

std::string stable_training_content_id(const TrainingContent& content);
bool validate_training_content(const TrainingContent& content,std::string* error = nullptr);
std::string serialize(const TrainingContent& content);
std::optional<TrainingContent> deserialize_training_content(
    std::string_view encoded,std::string* error = nullptr);

} // namespace chess_coach::training
