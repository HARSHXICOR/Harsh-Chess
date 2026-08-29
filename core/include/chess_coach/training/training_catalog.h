#pragma once

#include "chess_coach/training/training_content.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training {

class TrainingContentCatalog {
public:
    virtual ~TrainingContentCatalog()=default;
    virtual const std::string& version() const=0;
    virtual bool valid() const=0;
    virtual const std::string& error() const=0;
    virtual std::vector<TrainingContent> all() const=0;
    virtual std::vector<TrainingContent> for_skill(player::SkillId skill) const=0;
    virtual std::optional<TrainingContent> find(std::string_view content_id) const=0;
};

class MemoryTrainingContentCatalog final : public TrainingContentCatalog {
public:
    explicit MemoryTrainingContentCatalog(
        std::vector<TrainingContent> content,
        std::string version="training-catalog/1.0",
        std::string initial_error={});

    const std::string& version() const override { return version_; }
    bool valid() const override { return error_.empty(); }
    const std::string& error() const override { return error_; }
    std::vector<TrainingContent> all() const override;
    std::vector<TrainingContent> for_skill(player::SkillId skill) const override;
    std::optional<TrainingContent> find(std::string_view content_id) const override;

private:
    std::string version_;
    std::vector<TrainingContent> content_;
    std::string error_;
};

class FileTrainingContentCatalog final : public TrainingContentCatalog {
public:
    explicit FileTrainingContentCatalog(const std::filesystem::path& path,
                                        std::string version="training-catalog/1.0");

    const std::string& version() const override { return memory_.version(); }
    bool valid() const override { return memory_.valid(); }
    const std::string& error() const override { return memory_.error(); }
    std::vector<TrainingContent> all() const override { return memory_.all(); }
    std::vector<TrainingContent> for_skill(player::SkillId skill) const override {
        return memory_.for_skill(skill);
    }
    std::optional<TrainingContent> find(std::string_view content_id) const override {
        return memory_.find(content_id);
    }

private:
    static MemoryTrainingContentCatalog load(const std::filesystem::path& path,
                                             std::string version);
    MemoryTrainingContentCatalog memory_;
};

} // namespace chess_coach::training
