#pragma once

#include "chess_coach/training_result/learning_evidence.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training_result {

class TrainingLearningEvidenceStore {
public:
    virtual ~TrainingLearningEvidenceStore()=default;
    virtual bool append(const TrainingLearningEvidence& evidence,std::string* error = nullptr)=0;
    virtual std::optional<TrainingLearningEvidence> get(std::string_view evidence_id) const=0;
    virtual std::vector<TrainingLearningEvidence> for_player(std::string_view player_id) const=0;
    virtual std::size_t size() const=0;
};

class MemoryTrainingLearningEvidenceStore final : public TrainingLearningEvidenceStore {
public:
    bool append(const TrainingLearningEvidence& evidence,std::string* error = nullptr) override;
    std::optional<TrainingLearningEvidence> get(std::string_view evidence_id) const override;
    std::vector<TrainingLearningEvidence> for_player(std::string_view player_id) const override;
    std::size_t size() const override;
private:
    mutable std::mutex mutex_;
    std::vector<TrainingLearningEvidence> evidence_;
};

class FileTrainingLearningEvidenceStore final : public TrainingLearningEvidenceStore {
public:
    explicit FileTrainingLearningEvidenceStore(std::filesystem::path path,
                                               std::string* error = nullptr);
    bool append(const TrainingLearningEvidence& evidence,std::string* error = nullptr) override;
    std::optional<TrainingLearningEvidence> get(std::string_view evidence_id) const override;
    std::vector<TrainingLearningEvidence> for_player(std::string_view player_id) const override;
    std::size_t size() const override;
private:
    std::filesystem::path path_;
    mutable std::mutex mutex_;
    MemoryTrainingLearningEvidenceStore memory_;
};

} // namespace chess_coach::training_result
