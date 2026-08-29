#pragma once

#include "chess_coach/engine/chess_engine.h"

#include <chrono>
#include <functional>
#include <memory>

namespace chess_coach::engine {

using MockResponder = std::function<AnalysisResult(RequestId, const Position&, const AnalysisLimits&)>;

class MockEngine final : public ChessEngine {
public:
    explicit MockEngine(MockResponder responder,
                        std::chrono::milliseconds latency = std::chrono::milliseconds{0});
    ~MockEngine() override;
    EngineInfo info() const override;
    AnalysisHandle analyze(const Position& position, const AnalysisLimits& limits,
                           AnalysisCallback callback) override;
    void cancel(AnalysisHandle handle) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace chess_coach::engine
