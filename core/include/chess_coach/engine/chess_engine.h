#pragma once

#include "chess_coach/engine/analysis.h"

#include <functional>

namespace chess_coach::engine {

struct AnalysisHandle {
    RequestId request_id{0};
    explicit operator bool() const { return request_id != 0; }
};

using AnalysisCallback = std::function<void(const AnalysisResult&)>;

class ChessEngine {
public:
    virtual ~ChessEngine() = default;
    virtual EngineInfo info() const = 0;

    // Returns immediately. Progress and one terminal result are delivered asynchronously.
    // Consumers must verify request_id before applying results to UI or coaching state.
    virtual AnalysisHandle analyze(const Position& position,
                                   const AnalysisLimits& limits,
                                   AnalysisCallback callback) = 0;
    virtual void cancel(AnalysisHandle handle) = 0;
};

} // namespace chess_coach::engine
