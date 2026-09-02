#include "chess_coach/engine/stockfish_engine.h"

#include "chess_coach/engine/process_transport.h"
#include "chess_coach/engine/uci.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

namespace chess_coach::engine {
namespace {

AnalysisResult cancelled_result(RequestId id, const Position& position, const EngineInfo& info) {
    AnalysisResult result;
    result.request_id = id;
    result.position_fen = position.to_fen();
    result.engine = info;
    result.status = AnalysisStatus::Cancelled;
    return result;
}

} // namespace

struct StockfishEngine::Impl {
    struct Request {
        RequestId id;
        Position position;
        AnalysisLimits limits;
        AnalysisCallback callback;
    };

    explicit Impl(std::string path, std::map<std::string, std::string> configured_options)
        : executable_path(std::move(path)), options(std::move(configured_options)),
          worker([this] { run(); }) {}

    ~Impl() {
        std::optional<Request> abandoned;
        {
            std::lock_guard lock(mutex);
            stopping = true;
            if (active_cancel) active_cancel->store(true);
            abandoned = std::move(pending);
            pending.reset();
        }
        if (abandoned && abandoned->callback)
            abandoned->callback(cancelled_result(abandoned->id, abandoned->position, engine_info));
        wake.notify_all();
        if (worker.joinable()) worker.join();
    }

    void run() {
        UciClient client(make_process_transport(executable_path));
        bool initialized = false;
        while (true) {
            Request request{0, Position::initial(), {}, {}};
            {
                std::unique_lock lock(mutex);
                wake.wait(lock, [&] { return stopping || pending.has_value(); });
                if (stopping) break;
                request = std::move(*pending);
                pending.reset();
                active_id = request.id;
                active_cancel = std::make_shared<std::atomic_bool>(false);
            }

            std::string validation_error;
            AnalysisResult terminal;
            if (!valid(request.limits, &validation_error)) {
                terminal.request_id = request.id;
                terminal.position_fen = request.position.to_fen();
                terminal.engine = engine_info;
                terminal.status = AnalysisStatus::Failed;
                terminal.error = validation_error;
            } else {
                if (!initialized) {
                    std::string init_error;
                    initialized = client.initialize(options, &init_error);
                    if (initialized) {
                        std::lock_guard info_lock(mutex);
                        engine_info = client.info();
                    } else {
                        terminal.request_id = request.id;
                        terminal.position_fen = request.position.to_fen();
                        terminal.engine = engine_info;
                        terminal.status = AnalysisStatus::Failed;
                        terminal.error = init_error;
                    }
                }
                if (initialized) {
                    auto cancellation = active_cancel;
                    terminal = client.analyze(request.id, request.position, request.limits, *cancellation,
                        [&](const AnalysisResult& progress) { if (request.callback) request.callback(progress); });
                }
            }
            if (request.callback) request.callback(terminal);
            {
                std::lock_guard lock(mutex);
                active_id = 0;
                active_cancel.reset();
            }
        }
        client.close();
    }

    std::string executable_path;
    std::map<std::string, std::string> options;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::optional<Request> pending;
    RequestId active_id{0};
    std::shared_ptr<std::atomic_bool> active_cancel;
    std::atomic<RequestId> next_id{1};
    EngineInfo engine_info{"Stockfish (not initialized)", "", "UCI"};
    bool stopping{false};
    std::thread worker;
};

StockfishEngine::StockfishEngine(std::string executable_path,
                                 std::map<std::string, std::string> options)
    : impl_(std::make_unique<Impl>(std::move(executable_path), std::move(options))) {}
StockfishEngine::~StockfishEngine() = default;

EngineInfo StockfishEngine::info() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->engine_info;
}

AnalysisHandle StockfishEngine::analyze(const Position& position, const AnalysisLimits& limits,
                                        AnalysisCallback callback) {
    const RequestId id = impl_->next_id.fetch_add(1);
    std::optional<Impl::Request> superseded;
    {
        std::lock_guard lock(impl_->mutex);
        if (impl_->active_cancel) impl_->active_cancel->store(true);
        superseded = std::move(impl_->pending);
        impl_->pending = Impl::Request{id, position, limits, std::move(callback)};
    }
    if (superseded && superseded->callback)
        superseded->callback(cancelled_result(superseded->id, superseded->position, info()));
    impl_->wake.notify_one();
    return {id};
}

void StockfishEngine::cancel(AnalysisHandle handle) {
    std::optional<Impl::Request> pending_cancel;
    {
        std::lock_guard lock(impl_->mutex);
        if (impl_->active_id == handle.request_id && impl_->active_cancel) impl_->active_cancel->store(true);
        if (impl_->pending && impl_->pending->id == handle.request_id) {
            pending_cancel = std::move(impl_->pending);
            impl_->pending.reset();
        }
    }
    if (pending_cancel && pending_cancel->callback)
        pending_cancel->callback(cancelled_result(pending_cancel->id, pending_cancel->position, info()));
}

} // namespace chess_coach::engine
