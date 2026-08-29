#pragma once

#include "chess_coach/chess_core.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace chess_coach::engine {

using RequestId = std::uint64_t;

struct EngineInfo {
    std::string name;
    std::string author;
    std::string version;
};

struct AnalysisLimits {
    std::optional<int> depth;
    std::optional<std::uint64_t> nodes;
    std::optional<int> move_time_ms;
    int multi_pv{1};
    bool operator==(const AnalysisLimits&) const = default;
};

enum class ScoreType { Centipawns, Mate };
enum class ScoreBound { Exact, Lower, Upper };

// UCI scores are expressed from the side-to-move's perspective.
struct EngineScore {
    ScoreType type{ScoreType::Centipawns};
    int value{0};
    ScoreBound bound{ScoreBound::Exact};
};

struct PrincipalVariation {
    int rank{1};
    EngineScore score;
    std::vector<std::string> moves;
};

enum class AnalysisStatus { Progress, Completed, Cancelled, Failed };

struct AnalysisResult {
    RequestId request_id{0};
    AnalysisStatus status{AnalysisStatus::Progress};
    EngineInfo engine;
    std::string position_fen;
    int depth{0};
    int selective_depth{0};
    std::uint64_t nodes{0};
    std::uint64_t nps{0};
    int elapsed_ms{0};
    std::optional<EngineScore> score;
    std::vector<std::string> principal_variation;
    std::vector<PrincipalVariation> alternatives;
    std::string best_move;
    std::string ponder_move;
    std::string error;
};

bool valid(const AnalysisLimits& limits, std::string* error = nullptr);

} // namespace chess_coach::engine
