#include "chess_coach/engine/mock_engine.h"

#include <atomic>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <vector>

namespace chess_coach::engine {

struct MockEngine::Impl {
    Impl(MockResponder configured_responder, std::chrono::milliseconds configured_latency)
        : responder(std::move(configured_responder)), latency(configured_latency) {}
    MockResponder responder;
    std::chrono::milliseconds latency;
    std::atomic<RequestId> next_id{1};
    std::mutex mutex;
    std::unordered_map<RequestId, std::shared_ptr<std::atomic_bool>> cancellations;
    ~Impl() {
        for (auto& worker : workers) if (worker.joinable()) worker.join();
    }
    std::vector<std::thread> workers;
};

MockEngine::MockEngine(MockResponder responder, std::chrono::milliseconds latency)
    : impl_(std::make_unique<Impl>(std::move(responder), latency)) {}

MockEngine::~MockEngine() {
    std::lock_guard lock(impl_->mutex);
    for (auto& [id, cancelled] : impl_->cancellations) {
        (void)id;
        cancelled->store(true);
    }
}

EngineInfo MockEngine::info() const { return {"MockEngine", "Chess Coach", "1.0"}; }

AnalysisHandle MockEngine::analyze(const Position& position, const AnalysisLimits& limits,
                                   AnalysisCallback callback) {
    const RequestId id = impl_->next_id.fetch_add(1);
    auto cancelled = std::make_shared<std::atomic_bool>(false);
    {
        std::lock_guard lock(impl_->mutex);
        impl_->cancellations[id] = cancelled;
        impl_->workers.emplace_back([this, id, position, limits, callback = std::move(callback), cancelled] {
            auto remaining = impl_->latency;
            while (remaining.count() > 0 && !cancelled->load()) {
                const auto slice = std::min(remaining, std::chrono::milliseconds(5));
                std::this_thread::sleep_for(slice);
                remaining -= slice;
            }
            AnalysisResult result;
            if (cancelled->load()) {
                result.request_id = id;
                result.position_fen = position.to_fen();
                result.engine = info();
                result.status = AnalysisStatus::Cancelled;
            } else {
                std::string error;
                if (!valid(limits, &error)) {
                    result.request_id = id;
                    result.position_fen = position.to_fen();
                    result.engine = info();
                    result.status = AnalysisStatus::Failed;
                    result.error = error;
                } else {
                    try {
                        if (!impl_->responder) throw std::runtime_error("mock responder is not configured");
                        result = impl_->responder(id, position, limits);
                        result.request_id = id;
                        result.position_fen = position.to_fen();
                        result.engine = info();
                        if (result.status == AnalysisStatus::Progress) result.status = AnalysisStatus::Completed;
                    } catch (const std::exception& exception) {
                        result.request_id = id;
                        result.position_fen = position.to_fen();
                        result.engine = info();
                        result.status = AnalysisStatus::Failed;
                        result.error = exception.what();
                    }
                }
            }
            if (callback) callback(result);
            std::lock_guard done_lock(impl_->mutex);
            impl_->cancellations.erase(id);
        });
    }
    return {id};
}

void MockEngine::cancel(AnalysisHandle handle) {
    std::lock_guard lock(impl_->mutex);
    auto found = impl_->cancellations.find(handle.request_id);
    if (found != impl_->cancellations.end()) found->second->store(true);
}

} // namespace chess_coach::engine
