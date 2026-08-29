#pragma once

#include "chess_coach/engine/analysis.h"

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace chess_coach::analysis {

struct AnalysisCacheKey {
    std::string position_key;
    std::string engine_identity;
    std::string engine_config;
    engine::AnalysisLimits limits;
    std::string analyzer_version;

    std::string stable_string() const;
    bool operator==(const AnalysisCacheKey&) const = default;
};

class AnalysisCache {
public:
    virtual ~AnalysisCache() = default;
    virtual std::optional<engine::AnalysisResult> get(const AnalysisCacheKey& key) = 0;
    virtual bool put(const AnalysisCacheKey& key, const engine::AnalysisResult& result,
                     std::string* error = nullptr) = 0;
};

class MemoryAnalysisCache final : public AnalysisCache {
public:
    std::optional<engine::AnalysisResult> get(const AnalysisCacheKey& key) override;
    bool put(const AnalysisCacheKey& key, const engine::AnalysisResult& result,
             std::string* error = nullptr) override;
    std::size_t size() const;
private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, engine::AnalysisResult> entries_;
};

// Append-oriented platform-neutral cache for desktop/server/tests. Android can implement
// AnalysisCache with Room without changing GameAnalyzer.
class FileAnalysisCache final : public AnalysisCache {
public:
    explicit FileAnalysisCache(std::filesystem::path path, std::string* error = nullptr);
    std::optional<engine::AnalysisResult> get(const AnalysisCacheKey& key) override;
    bool put(const AnalysisCacheKey& key, const engine::AnalysisResult& result,
             std::string* error = nullptr) override;
    std::size_t size() const;
private:
    void load(std::string* error);
    std::filesystem::path path_;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, engine::AnalysisResult> entries_;
};

} // namespace chess_coach::analysis
