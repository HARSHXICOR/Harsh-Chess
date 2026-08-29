#include "chess_coach/engine/mock_engine.h"
#include "chess_coach/engine/stockfish_engine.h"

#include <cassert>
#include <chrono>
#include <future>
#include <iostream>

using namespace chess_coach;
using namespace chess_coach::engine;
using namespace std::chrono_literals;

namespace {

AnalysisResult response(RequestId, const Position&, const AnalysisLimits&) {
    AnalysisResult result;
    result.status = AnalysisStatus::Completed;
    result.depth = 14;
    result.score = EngineScore{ScoreType::Centipawns, 25, ScoreBound::Exact};
    result.best_move = "e2e4";
    result.principal_variation = {"e2e4", "e7e5"};
    return result;
}

void test_mock_completion_and_request_id() {
    MockEngine engine(response);
    std::promise<AnalysisResult> delivered;
    auto future = delivered.get_future();
    AnalysisHandle handle = engine.analyze(Position::initial(), AnalysisLimits{.depth = 14},
        [&](const AnalysisResult& result) { delivered.set_value(result); });
    assert(handle);
    assert(future.wait_for(1s) == std::future_status::ready);
    AnalysisResult result = future.get();
    assert(result.request_id == handle.request_id);
    assert(result.status == AnalysisStatus::Completed);
    assert(result.engine.name == "MockEngine" && result.best_move == "e2e4");
}

void test_mock_cancellation() {
    MockEngine engine(response, 100ms);
    std::promise<AnalysisResult> delivered;
    auto future = delivered.get_future();
    AnalysisHandle handle = engine.analyze(Position::initial(), AnalysisLimits{.depth = 20},
        [&](const AnalysisResult& result) { delivered.set_value(result); });
    engine.cancel(handle);
    assert(future.wait_for(1s) == std::future_status::ready);
    assert(future.get().status == AnalysisStatus::Cancelled);
}

void test_stockfish_missing_binary_fails_asynchronously() {
    StockfishEngine engine("/definitely/not/a/stockfish/binary");
    std::promise<AnalysisResult> delivered;
    auto future = delivered.get_future();
    AnalysisHandle handle = engine.analyze(Position::initial(), AnalysisLimits{.move_time_ms = 10},
        [&](const AnalysisResult& result) { delivered.set_value(result); });
    assert(handle);
    assert(future.wait_for(1s) == std::future_status::ready);
    AnalysisResult result = future.get();
    assert(result.request_id == handle.request_id);
    assert(result.status == AnalysisStatus::Failed);
    assert(!result.error.empty());
}

#ifdef FAKE_UCI_ENGINE_PATH
void test_stockfish_adapter_end_to_end() {
    StockfishEngine engine(FAKE_UCI_ENGINE_PATH, {{"Threads", "1"}});
    std::promise<AnalysisResult> delivered;
    auto future = delivered.get_future();
    AnalysisHandle handle = engine.analyze(Position::initial(), AnalysisLimits{.depth = 14},
        [&](const AnalysisResult& result) {
            if (result.status != AnalysisStatus::Progress) delivered.set_value(result);
        });
    assert(future.wait_for(2s) == std::future_status::ready);
    AnalysisResult result = future.get();
    assert(result.request_id == handle.request_id);
    assert(result.status == AnalysisStatus::Completed);
    assert(result.engine.name == "Fake Stockfish");
    assert(result.best_move == "e2e4");
    assert(result.score && result.score->value == 31);
}
#endif

} // namespace

int main() {
    test_mock_completion_and_request_id();
    test_mock_cancellation();
    test_stockfish_missing_binary_fails_asynchronously();
#ifdef FAKE_UCI_ENGINE_PATH
    test_stockfish_adapter_end_to_end();
#endif
    std::cout << "all engine tests passed\n";
}
