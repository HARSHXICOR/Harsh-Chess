#pragma once

#include "chess_coach/analysis/analysis_cache.h"
#include "chess_coach/analysis/move_analysis.h"
#include "chess_coach/engine/chess_engine.h"
#include "chess_coach/game.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace chess_coach::analysis {

using GameAnalysisId = std::uint64_t;

struct GameAnalysisConfig {
    engine::AnalysisLimits limits;
    std::string engine_identity;
    std::string engine_config{"default"};
    std::string analyzer_version{"game-analyzer/1.0"};
    MoveAnalysisPolicy move_policy;
};

enum class GameAnalysisStatus { Completed, Cancelled, Failed };

struct GameAnalysisProgress {
    GameAnalysisId analysis_id{0};
    std::size_t completed_positions{0};
    std::size_t total_positions{0};
    std::size_t cache_hits{0};
    std::size_t current_position{0};
};

struct AnalyzedMove {
    std::size_t move_index{0};
    GameMove move;
    engine::AnalysisResult before;
    engine::AnalysisResult after;
    MoveAnalysis evidence;
    std::string evidence_error;
};

struct GameAnalysisSummary {
    std::size_t total_moves{0};
    std::size_t best{0};
    std::size_t excellent{0};
    std::size_t good{0};
    std::size_t inaccuracies{0};
    std::size_t mistakes{0};
    std::size_t blunders{0};
    std::size_t unknown{0};
    std::optional<std::size_t> largest_loss_move;
    std::optional<int> largest_centipawn_loss;
};

struct GameAnalysisReport {
    GameAnalysisId analysis_id{0};
    GameAnalysisStatus status{GameAnalysisStatus::Failed};
    std::string game_hash;
    GameAnalysisConfig config;
    std::vector<engine::AnalysisResult> positions;
    std::vector<AnalyzedMove> moves;
    GameAnalysisSummary summary;
    std::size_t cache_hits{0};
    std::vector<std::string> warnings;
    std::string error;
};

struct GameAnalysisHandle {
    GameAnalysisId analysis_id{0};
    explicit operator bool() const { return analysis_id != 0; }
};

using GameProgressCallback = std::function<void(const GameAnalysisProgress&)>;
using GameCompletionCallback = std::function<void(const GameAnalysisReport&)>;

class GameAnalyzer {
public:
    GameAnalyzer(std::shared_ptr<engine::ChessEngine> engine,
                 std::shared_ptr<AnalysisCache> cache);
    ~GameAnalyzer();

    GameAnalysisHandle analyze(const Game& game, const GameAnalysisConfig& config,
                               GameProgressCallback progress,
                               GameCompletionCallback completion);
    std::vector<GameAnalysisHandle> analyze_batch(const std::vector<Game>& games,
                                                  const GameAnalysisConfig& config,
                                                  GameProgressCallback progress,
                                                  GameCompletionCallback completion);
    void cancel(GameAnalysisHandle handle);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

std::string game_analysis_hash(const Game& game);

} // namespace chess_coach::analysis
