#include "chess_coach/engine/uci.h"

#include <cassert>
#include <deque>
#include <iostream>
#include <string>
#include <vector>

using namespace chess_coach;
using namespace chess_coach::engine;

namespace {

class ScriptedTransport final : public ProcessTransport {
public:
    explicit ScriptedTransport(std::deque<std::string> output) : output_(std::move(output)) {}
    bool start(std::string*) override { running_ = true; return true; }
    bool write_line(const std::string& line, std::string*) override { writes.push_back(line); return running_; }
    std::optional<std::string> read_line(std::chrono::milliseconds, std::string*) override {
        if (output_.empty()) return std::nullopt;
        std::string line = std::move(output_.front());
        output_.pop_front();
        return line;
    }
    bool running() const override { return running_; }
    void close() override { running_ = false; }
    std::vector<std::string> writes;
private:
    bool running_{false};
    std::deque<std::string> output_;
};

void test_info_parser() {
    auto info = parse_uci_info("info depth 18 seldepth 27 multipv 2 score cp -43 lowerbound nodes 123456 nps 9999 time 321 pv e2e4 e7e5");
    assert(info);
    assert(info->depth == 18);
    assert(info->selective_depth == 27);
    assert(info->multi_pv == 2);
    assert(info->score && info->score->type == ScoreType::Centipawns && info->score->value == -43);
    assert(info->score->bound == ScoreBound::Lower);
    assert(info->nodes == 123456);
    assert(info->principal_variation.size() == 2);

    auto mate = parse_uci_info("info depth 22 score mate -3 pv h7h8q");
    assert(mate && mate->score && mate->score->type == ScoreType::Mate && mate->score->value == -3);
    assert(!parse_uci_info("info string NNUE evaluation enabled"));
}

void test_commands_and_client() {
    assert(build_uci_go_command(AnalysisLimits{.depth = 16}) == "go depth 16");
    assert(build_uci_go_command(AnalysisLimits{.nodes = 5000}) == "go nodes 5000");
    assert(build_uci_go_command(AnalysisLimits{.move_time_ms = 250}) == "go movetime 250");

    auto scripted = std::make_unique<ScriptedTransport>(std::deque<std::string>{
        "id name FakeFish 1", "id author Tests", "uciok", "readyok",
        "info depth 12 seldepth 18 multipv 1 score cp 34 nodes 5000 nps 10000 time 500 pv e2e4 e7e5",
        "info depth 12 multipv 2 score cp 20 nodes 5000 time 500 pv d2d4 d7d5",
        "bestmove e2e4 ponder e7e5"
    });
    ScriptedTransport* transport = scripted.get();
    UciClient client(std::move(scripted));
    std::string error;
    assert(client.initialize({{"Threads", "2"}}, &error));
    assert(client.info().name == "FakeFish 1");
    std::atomic_bool cancelled{false};
    int progress_count = 0;
    AnalysisResult result = client.analyze(42, Position::initial(), AnalysisLimits{.depth = 12, .multi_pv = 2}, cancelled,
        [&](const AnalysisResult& progress) { assert(progress.request_id == 42); ++progress_count; });
    assert(result.status == AnalysisStatus::Completed);
    assert(result.best_move == "e2e4" && result.ponder_move == "e7e5");
    assert(result.score && result.score->value == 34);
    assert(result.alternatives.size() == 1 && result.alternatives[0].rank == 2);
    assert(progress_count == 2);
    assert(transport->writes[0] == "uci");
    assert(transport->writes[1] == "setoption name Threads value 2");
    assert(transport->writes[2] == "isready");
    assert(transport->writes[3] == "setoption name MultiPV value 2");
    assert(transport->writes[4].starts_with("position fen "));
    assert(transport->writes[5] == "go depth 12");
}

void test_cancel_sends_stop() {
    auto scripted = std::make_unique<ScriptedTransport>(std::deque<std::string>{
        "id name Fake", "uciok", "readyok", "bestmove (none)"
    });
    ScriptedTransport* transport = scripted.get();
    UciClient client(std::move(scripted));
    assert(client.initialize());
    std::atomic_bool cancelled{true};
    AnalysisResult result = client.analyze(7, Position::initial(), AnalysisLimits{.depth = 30}, cancelled, {});
    assert(result.status == AnalysisStatus::Cancelled);
    assert(transport->writes.back() == "stop");
}

} // namespace

int main() {
    test_info_parser();
    test_commands_and_client();
    test_cancel_sends_stop();
    std::cout << "all UCI tests passed\n";
}
