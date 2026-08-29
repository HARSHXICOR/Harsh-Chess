#pragma once

#include "chess_coach/engine/analysis.h"
#include "chess_coach/engine/process_transport.h"

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace chess_coach::engine {

struct UciInfo {
    int multi_pv{1};
    std::optional<int> depth;
    std::optional<int> selective_depth;
    std::optional<std::uint64_t> nodes;
    std::optional<std::uint64_t> nps;
    std::optional<int> elapsed_ms;
    std::optional<EngineScore> score;
    std::vector<std::string> principal_variation;
};

struct UciBestMove {
    std::string move;
    std::string ponder;
};

std::optional<UciInfo> parse_uci_info(std::string_view line);
std::optional<UciBestMove> parse_uci_bestmove(std::string_view line);
std::string build_uci_go_command(const AnalysisLimits& limits);

class UciClient {
public:
    explicit UciClient(std::unique_ptr<ProcessTransport> transport);
    ~UciClient();

    bool initialize(const std::map<std::string, std::string>& options = {},
                    std::string* error = nullptr);
    EngineInfo info() const { return info_; }
    AnalysisResult analyze(RequestId request_id,
                           const Position& position,
                           const AnalysisLimits& limits,
                           const std::atomic_bool& cancelled,
                           const std::function<void(const AnalysisResult&)>& progress);
    void close();

private:
    std::unique_ptr<ProcessTransport> transport_;
    EngineInfo info_;
    bool initialized_{false};
};

} // namespace chess_coach::engine
