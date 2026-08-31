#pragma once

#include "chess_coach/training_result/training_result.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training_result {

class TrainingResultStore {
public:
    virtual ~TrainingResultStore()=default;
    virtual bool append(const TrainingResult& result,std::string* error = nullptr)=0;
    virtual std::optional<TrainingResult> get(std::string_view result_id) const=0;
    virtual std::vector<TrainingResult> for_player(std::string_view player_id) const=0;
    virtual std::size_t size() const=0;
};

class MemoryTrainingResultStore final : public TrainingResultStore {
public:
    bool append(const TrainingResult& result,std::string* error = nullptr) override;
    std::optional<TrainingResult> get(std::string_view result_id) const override;
    std::vector<TrainingResult> for_player(std::string_view player_id) const override;
    std::size_t size() const override;
private:
    mutable std::mutex mutex_;
    std::vector<TrainingResult> results_;
};

class FileTrainingResultStore final : public TrainingResultStore {
public:
    explicit FileTrainingResultStore(std::filesystem::path path,std::string* error = nullptr);
    bool append(const TrainingResult& result,std::string* error = nullptr) override;
    std::optional<TrainingResult> get(std::string_view result_id) const override;
    std::vector<TrainingResult> for_player(std::string_view player_id) const override;
    std::size_t size() const override;
private:
    std::filesystem::path path_;
    mutable std::mutex mutex_;
    MemoryTrainingResultStore memory_;
};

} // namespace chess_coach::training_result
