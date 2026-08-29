#include "chess_coach/analysis/game_analyzer.h"
#include "chess_coach/engine/mock_engine.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <future>
#include <iostream>
#include <mutex>
#include <unordered_map>

using namespace chess_coach;
using namespace chess_coach::analysis;
using namespace chess_coach::engine;
using namespace std::chrono_literals;

namespace {

class BlockingEngine final : public ChessEngine {
public:
    EngineInfo info() const override { return {"BlockingEngine", "Tests", "1"}; }
    AnalysisHandle analyze(const Position& position, const AnalysisLimits&, AnalysisCallback callback) override {
        const RequestId id = next_id_.fetch_add(1);
        {
            std::lock_guard lock(mutex_);
            pending_[id] = {position.to_fen(), std::move(callback)};
            ++started_;
        }
        wake_.notify_all();
        return {id};
    }
    void cancel(AnalysisHandle handle) override {
        Pending pending;
        {
            std::lock_guard lock(mutex_);
            auto found = pending_.find(handle.request_id);
            if (found == pending_.end()) return;
            pending = std::move(found->second);
            pending_.erase(found);
        }
        AnalysisResult result;
        result.request_id = handle.request_id;
        result.position_fen = pending.fen;
        result.status = AnalysisStatus::Cancelled;
        pending.callback(result);
    }
    bool wait_for_started(int count) {
        std::unique_lock lock(mutex_);
        return wake_.wait_for(lock, 2s, [&] { return started_ >= count; });
    }
    int started() const { std::lock_guard lock(mutex_); return started_; }
private:
    struct Pending { std::string fen; AnalysisCallback callback; };
    std::atomic<RequestId> next_id_{1};
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::unordered_map<RequestId, Pending> pending_;
    int started_{0};
};

Game sample_game() {
    Game game;
    assert(game.play_san("e4"));
    assert(game.play_san("e5"));
    assert(game.play_san("Nf3"));
    return game;
}

MockResponder counting_responder(const std::shared_ptr<std::atomic_int>& calls) {
    return [calls](RequestId, const Position& position, const AnalysisLimits&) {
        ++*calls;
        AnalysisResult result;
        result.status = AnalysisStatus::Completed;
        result.depth = 15;
        result.nodes = 10000;
        result.score = EngineScore{ScoreType::Centipawns, 0, ScoreBound::Exact};
        const auto moves = position.legal_moves();
        assert(!moves.empty());
        result.best_move = position.move_to_uci(moves.front());
        result.principal_variation = {result.best_move};
        return result;
    };
}

GameAnalysisConfig config(std::string version = "game-analyzer/1.0") {
    GameAnalysisConfig value;
    value.limits.depth = 15;
    value.engine_identity = "mock-engine:test-build-1";
    value.engine_config = "deterministic";
    value.analyzer_version = std::move(version);
    return value;
}

GameAnalysisReport analyze_and_wait(GameAnalyzer& analyzer, const Game& game,
                                    const GameAnalysisConfig& settings,
                                    std::atomic_int* progress_count = nullptr) {
    std::promise<GameAnalysisReport> delivered;
    auto future = delivered.get_future();
    analyzer.analyze(game, settings,
        [progress_count](const GameAnalysisProgress&) { if (progress_count) ++*progress_count; },
        [&](const GameAnalysisReport& report) { delivered.set_value(report); });
    assert(future.wait_for(3s) == std::future_status::ready);
    return future.get();
}

void test_orchestration_cache_and_versioning() {
    auto calls = std::make_shared<std::atomic_int>(0);
    auto engine = std::make_shared<MockEngine>(counting_responder(calls));
    auto cache = std::make_shared<MemoryAnalysisCache>();
    GameAnalyzer analyzer(engine, cache);
    const Game game = sample_game();
    std::atomic_int progress{0};

    GameAnalysisReport first = analyze_and_wait(analyzer, game, config(), &progress);
    assert(first.status == GameAnalysisStatus::Completed);
    assert(first.positions.size() == game.positions().size());
    assert(first.moves.size() == game.moves().size());
    assert(first.summary.total_moves == 3);
    assert(first.cache_hits == 0);
    assert(*calls == static_cast<int>(game.positions().size()));
    assert(progress == static_cast<int>(game.positions().size()));
    for (std::size_t index = 0; index < first.moves.size(); ++index) {
        assert(first.moves[index].before.position_fen == game.positions()[index].to_fen());
        assert(first.moves[index].after.position_fen == game.positions()[index + 1].to_fen());
    }

    GameAnalysisReport cached = analyze_and_wait(analyzer, game, config());
    assert(cached.status == GameAnalysisStatus::Completed);
    assert(cached.cache_hits == game.positions().size());
    assert(*calls == static_cast<int>(game.positions().size()));

    GameAnalysisReport invalidated = analyze_and_wait(analyzer, game, config("game-analyzer/2.0"));
    assert(invalidated.status == GameAnalysisStatus::Completed);
    assert(invalidated.cache_hits == 0);
    assert(*calls == static_cast<int>(game.positions().size() * 2));
}

void test_batch_queue() {
    auto calls = std::make_shared<std::atomic_int>(0);
    auto engine = std::make_shared<MockEngine>(counting_responder(calls));
    auto cache = std::make_shared<MemoryAnalysisCache>();
    GameAnalyzer analyzer(engine, cache);
    std::mutex mutex;
    std::condition_variable wake;
    int completed = 0;
    auto handles = analyzer.analyze_batch({sample_game(), sample_game()}, config(), {},
        [&](const GameAnalysisReport& report) {
            assert(report.status == GameAnalysisStatus::Completed);
            std::lock_guard lock(mutex);
            ++completed;
            wake.notify_one();
        });
    assert(handles.size() == 2 && handles[0].analysis_id != handles[1].analysis_id);
    std::unique_lock lock(mutex);
    assert(wake.wait_for(lock, 4s, [&] { return completed == 2; }));
    assert(*calls == static_cast<int>(sample_game().positions().size()));
}

void test_cancellation() {
    auto calls = std::make_shared<std::atomic_int>(0);
    auto engine = std::make_shared<MockEngine>(counting_responder(calls), 200ms);
    auto cache = std::make_shared<MemoryAnalysisCache>();
    GameAnalyzer analyzer(engine, cache);
    std::promise<GameAnalysisReport> delivered;
    auto future = delivered.get_future();
    GameAnalysisHandle handle = analyzer.analyze(sample_game(), config(), {},
        [&](const GameAnalysisReport& report) { delivered.set_value(report); });
    analyzer.cancel(handle);
    assert(future.wait_for(3s) == std::future_status::ready);
    assert(future.get().status == GameAnalysisStatus::Cancelled);
}

void test_active_and_queued_cancellation() {
    auto engine = std::make_shared<BlockingEngine>();
    auto cache = std::make_shared<MemoryAnalysisCache>();
    GameAnalyzer analyzer(engine, cache);
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<GameAnalysisStatus> statuses;
    auto completion = [&](const GameAnalysisReport& report) {
        std::lock_guard lock(mutex);
        statuses.push_back(report.status);
        wake.notify_all();
    };
    GameAnalysisHandle active = analyzer.analyze(sample_game(), config(), {}, completion);
    GameAnalysisHandle queued = analyzer.analyze(sample_game(), config(), {}, completion);
    assert(engine->wait_for_started(1));
    analyzer.cancel(queued);
    analyzer.cancel(active);
    std::unique_lock lock(mutex);
    assert(wake.wait_for(lock, 3s, [&] { return statuses.size() == 2; }));
    assert(statuses[0] == GameAnalysisStatus::Cancelled);
    assert(statuses[1] == GameAnalysisStatus::Cancelled);
    assert(engine->started() == 1);
}

void test_file_cache_round_trip() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        ("chess-coach-analysis-cache-" + std::to_string(unique) + ".txt");
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    AnalysisCacheKey key{"position", "engine-v1", "threads=1", AnalysisLimits{.depth = 18}, "analyzer-v1"};
    AnalysisCacheKey changed_engine = key;
    changed_engine.engine_identity = "engine-v2";
    AnalysisCacheKey changed_limits = key;
    changed_limits.limits.depth = 20;
    assert(key.stable_string() != changed_engine.stable_string());
    assert(key.stable_string() != changed_limits.stable_string());
    AnalysisResult result;
    result.status = AnalysisStatus::Completed;
    result.engine = {"Engine Name", "Author", "1.2"};
    result.position_fen = Position::initial().to_fen();
    result.depth = 18;
    result.score = EngineScore{ScoreType::Centipawns, 42, ScoreBound::Exact};
    result.best_move = "e2e4";
    result.principal_variation = {"e2e4", "e7e5"};
    {
        FileAnalysisCache cache(path);
        std::string error;
        assert(cache.put(key, result, &error));
        assert(error.empty());
    }
    {
        std::string error;
        FileAnalysisCache cache(path, &error);
        assert(error.empty());
        auto restored = cache.get(key);
        assert(restored && restored->status == AnalysisStatus::Completed);
        assert(restored->score && restored->score->value == 42);
        assert(restored->principal_variation.size() == 2);
        assert(restored->best_move == "e2e4");
    }
    std::filesystem::remove(path, ignored);
}

} // namespace

int main() {
    test_orchestration_cache_and_versioning();
    test_batch_queue();
    test_cancellation();
    test_active_and_queued_cancellation();
    test_file_cache_round_trip();
    std::cout << "all game analysis tests passed\n";
}
