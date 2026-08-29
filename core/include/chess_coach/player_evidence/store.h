#pragma once

#include "chess_coach/player_evidence/serialization.h"

#include <filesystem>
#include <mutex>
#include <unordered_map>

namespace chess_coach::player_evidence {

class PlayerEvidenceStore {
public:
    virtual ~PlayerEvidenceStore() = default;
    // Idempotent for an identical existing observation; rejects conflicting IDs.
    virtual bool append(const PlayerEvidence& evidence, std::string* error = nullptr) = 0;
    virtual std::optional<PlayerEvidence> get(std::string_view evidence_id) const = 0;
    virtual std::vector<PlayerEvidence> for_player(std::string_view player_id) const = 0;
};

class MemoryPlayerEvidenceStore final : public PlayerEvidenceStore {
public:
    bool append(const PlayerEvidence& evidence, std::string* error = nullptr) override;
    std::optional<PlayerEvidence> get(std::string_view evidence_id) const override;
    std::vector<PlayerEvidence> for_player(std::string_view player_id) const override;
    std::size_t size() const;
private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, PlayerEvidence> entries_;
};

class FilePlayerEvidenceStore final : public PlayerEvidenceStore {
public:
    explicit FilePlayerEvidenceStore(std::filesystem::path path, std::string* error = nullptr);
    bool append(const PlayerEvidence& evidence, std::string* error = nullptr) override;
    std::optional<PlayerEvidence> get(std::string_view evidence_id) const override;
    std::vector<PlayerEvidence> for_player(std::string_view player_id) const override;
    std::size_t size() const;
private:
    void load(std::string* error);
    std::filesystem::path path_;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, PlayerEvidence> entries_;
};

} // namespace chess_coach::player_evidence
