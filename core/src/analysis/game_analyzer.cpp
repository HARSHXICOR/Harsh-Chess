#include "chess_coach/analysis/game_analyzer.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>

namespace chess_coach::analysis {
namespace {

template <typename Callback, typename Value>
void invoke_safely(const Callback& callback, const Value& value) {
    if (!callback) return;
    try { callback(value); } catch (...) {}
}

AnalysisCacheKey cache_key(const Position& position, const GameAnalysisConfig& config) {
    return {position.position_key(), config.engine_identity, config.engine_config,
            config.limits, config.analyzer_version};
}

void count_quality(GameAnalysisSummary& summary, const MoveAnalysis& move) {
    switch (move.quality) {
        case MoveQuality::Best: ++summary.best; break;
        case MoveQuality::Excellent: ++summary.excellent; break;
        case MoveQuality::Good: ++summary.good; break;
        case MoveQuality::Inaccuracy: ++summary.inaccuracies; break;
        case MoveQuality::Mistake: ++summary.mistakes; break;
        case MoveQuality::Blunder: ++summary.blunders; break;
        case MoveQuality::Forced:
        case MoveQuality::Unknown: ++summary.unknown; break;
    }
}

} // namespace

std::string game_analysis_hash(const Game& game) {
    std::uint64_t hash = 1469598103934665603ULL;
    auto add = [&](std::string_view value) {
        for (unsigned char byte : value) {
            hash ^= byte;
            hash *= 1099511628211ULL;
        }
        hash ^= 0xff;
        hash *= 1099511628211ULL;
    };
    add(game.initial_position().to_fen());
    for (std::size_t index = 0; index < game.moves().size(); ++index)
        add(game.positions()[index].move_to_uci(game.moves()[index].move));
    std::ostringstream output;
    output << std::hex << std::setfill('0') << std::setw(16) << hash;
    return output.str();
}

struct GameAnalyzer::Impl {
    struct Job {
        GameAnalysisId id;
        Game game;
        GameAnalysisConfig config;
        GameProgressCallback progress;
        GameCompletionCallback completion;
        std::atomic_bool cancelled{false};
        std::mutex active_mutex;
        engine::AnalysisHandle active_engine;
    };

    Impl(std::shared_ptr<engine::ChessEngine> configured_engine,
         std::shared_ptr<AnalysisCache> configured_cache)
        : engine(std::move(configured_engine)), cache(std::move(configured_cache)),
          worker([this] { run(); }) {}

    ~Impl() {
        std::vector<std::shared_ptr<Job>> abandoned;
        {
            std::lock_guard lock(mutex);
            stopping = true;
            for (auto& [id, job] : jobs) {
                (void)id;
                job->cancelled.store(true);
            }
            abandoned.assign(queue.begin(), queue.end());
            queue.clear();
        }
        for (const auto& job : abandoned) {
            GameAnalysisReport report;
            report.analysis_id = job->id;
            report.status = GameAnalysisStatus::Cancelled;
            report.game_hash = game_analysis_hash(job->game);
            report.config = job->config;
            invoke_safely(job->completion, report);
        }
        wake.notify_all();
        if (worker.joinable()) worker.join();
    }

    void run() {
        while (true) {
            std::shared_ptr<Job> job;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock, [&] { return stopping || !queue.empty(); });
                if (stopping) break;
                job = queue.front();
                queue.pop_front();
            }
            GameAnalysisReport report = execute(*job);
            invoke_safely(job->completion, report);
            std::lock_guard lock(mutex);
            jobs.erase(job->id);
        }
    }

    GameAnalysisReport execute(Job& job) {
        GameAnalysisReport report;
        report.analysis_id = job.id;
        report.game_hash = game_analysis_hash(job.game);
        report.config = job.config;
        report.summary.total_moves = job.game.moves().size();
        std::string validation_error;
        if (!engine || !cache || job.config.engine_identity.empty() ||
            !engine::valid(job.config.limits, &validation_error)) {
            report.status = GameAnalysisStatus::Failed;
            report.error = !engine ? "ChessEngine is required" : !cache ? "AnalysisCache is required" :
                job.config.engine_identity.empty() ? "engine_identity is required for cache versioning" : validation_error;
            return report;
        }

        const auto& positions = job.game.positions();
        report.positions.reserve(positions.size());
        for (std::size_t index = 0; index < positions.size(); ++index) {
            if (job.cancelled.load()) {
                report.status = GameAnalysisStatus::Cancelled;
                return report;
            }
            const AnalysisCacheKey key = cache_key(positions[index], job.config);
            std::optional<engine::AnalysisResult> evidence = cache->get(key);
            if (evidence) {
                ++report.cache_hits;
                evidence->position_fen = positions[index].to_fen();
                evidence->request_id = 0;
            } else {
                auto promise = std::make_shared<std::promise<engine::AnalysisResult>>();
                auto delivered = std::make_shared<std::atomic_bool>(false);
                std::future<engine::AnalysisResult> future = promise->get_future();
                engine::AnalysisHandle handle = engine->analyze(positions[index], job.config.limits,
                    [promise, delivered](const engine::AnalysisResult& result) {
                        if (result.status == engine::AnalysisStatus::Progress || delivered->exchange(true)) return;
                        try { promise->set_value(result); } catch (...) {}
                    });
                if (!handle) {
                    report.status = GameAnalysisStatus::Failed;
                    report.error = "ChessEngine rejected position " + std::to_string(index) + " without a request handle";
                    return report;
                }
                {
                    std::lock_guard active_lock(job.active_mutex);
                    job.active_engine = handle;
                }
                bool cancel_sent = false;
                while (future.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) {
                    if (job.cancelled.load() && !cancel_sent) {
                        engine->cancel(handle);
                        cancel_sent = true;
                    }
                }
                {
                    std::lock_guard active_lock(job.active_mutex);
                    job.active_engine = {};
                }
                engine::AnalysisResult terminal = future.get();
                if (terminal.status == engine::AnalysisStatus::Cancelled || job.cancelled.load()) {
                    report.status = GameAnalysisStatus::Cancelled;
                    return report;
                }
                if (terminal.status != engine::AnalysisStatus::Completed) {
                    report.status = GameAnalysisStatus::Failed;
                    report.error = "position " + std::to_string(index) + " analysis failed: " + terminal.error;
                    return report;
                }
                evidence = std::move(terminal);
                std::string cache_error;
                if (!cache->put(key, *evidence, &cache_error)) report.warnings.push_back(cache_error);
            }
            report.positions.push_back(std::move(*evidence));
            invoke_safely(job.progress, GameAnalysisProgress{job.id, report.positions.size(), positions.size(),
                                                             report.cache_hits, index});
        }

        report.moves.reserve(job.game.moves().size());
        for (std::size_t index = 0; index < job.game.moves().size(); ++index) {
            AnalyzedMove analyzed;
            analyzed.move_index = index;
            analyzed.move = job.game.moves()[index];
            analyzed.before = report.positions[index];
            analyzed.after = report.positions[index + 1];
            analyzed.evidence = build_move_analysis(job.game.positions()[index], analyzed.move.move,
                                                    analyzed.before, analyzed.after,
                                                    job.config.move_policy, &analyzed.evidence_error);
            count_quality(report.summary, analyzed.evidence);
            if (analyzed.evidence.centipawn_loss &&
                (!report.summary.largest_centipawn_loss ||
                 *analyzed.evidence.centipawn_loss > *report.summary.largest_centipawn_loss)) {
                report.summary.largest_centipawn_loss = analyzed.evidence.centipawn_loss;
                report.summary.largest_loss_move = index;
            }
            report.moves.push_back(std::move(analyzed));
        }
        report.status = GameAnalysisStatus::Completed;
        return report;
    }

    std::shared_ptr<engine::ChessEngine> engine;
    std::shared_ptr<AnalysisCache> cache;
    std::atomic<GameAnalysisId> next_id{1};
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::shared_ptr<Job>> queue;
    std::unordered_map<GameAnalysisId, std::shared_ptr<Job>> jobs;
    bool stopping{false};
    std::thread worker;
};

GameAnalyzer::GameAnalyzer(std::shared_ptr<engine::ChessEngine> engine,
                           std::shared_ptr<AnalysisCache> cache)
    : impl_(std::make_unique<Impl>(std::move(engine), std::move(cache))) {}
GameAnalyzer::~GameAnalyzer() = default;

GameAnalysisHandle GameAnalyzer::analyze(const Game& game, const GameAnalysisConfig& config,
                                         GameProgressCallback progress, GameCompletionCallback completion) {
    const GameAnalysisId id = impl_->next_id.fetch_add(1);
    auto job = std::make_shared<Impl::Job>();
    job->id = id;
    job->game = game;
    job->config = config;
    job->progress = std::move(progress);
    job->completion = std::move(completion);
    {
        std::lock_guard lock(impl_->mutex);
        impl_->jobs[id] = job;
        impl_->queue.push_back(job);
    }
    impl_->wake.notify_one();
    return {id};
}

std::vector<GameAnalysisHandle> GameAnalyzer::analyze_batch(const std::vector<Game>& games,
                                                            const GameAnalysisConfig& config,
                                                            GameProgressCallback progress,
                                                            GameCompletionCallback completion) {
    std::vector<GameAnalysisHandle> handles;
    handles.reserve(games.size());
    for (const Game& game : games) handles.push_back(analyze(game, config, progress, completion));
    return handles;
}

void GameAnalyzer::cancel(GameAnalysisHandle handle) {
    std::shared_ptr<Impl::Job> job;
    {
        std::lock_guard lock(impl_->mutex);
        auto found = impl_->jobs.find(handle.analysis_id);
        if (found == impl_->jobs.end()) return;
        job = found->second;
        job->cancelled.store(true);
    }
    std::lock_guard active_lock(job->active_mutex);
    if (job->active_engine) impl_->engine->cancel(job->active_engine);
}

} // namespace chess_coach::analysis
