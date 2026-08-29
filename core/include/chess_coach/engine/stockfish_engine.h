#pragma once

#include "chess_coach/engine/chess_engine.h"

#include <map>
#include <memory>
#include <string>

namespace chess_coach::engine {

class StockfishEngine final : public ChessEngine {
public:
    explicit StockfishEngine(std::string executable_path,
                             std::map<std::string, std::string> options = {});
    ~StockfishEngine() override;
    EngineInfo info() const override;
    AnalysisHandle analyze(const Position& position, const AnalysisLimits& limits,
                           AnalysisCallback callback) override;
    void cancel(AnalysisHandle handle) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace chess_coach::engine
