#include "chess_coach/player_evidence/evidence.h"

#include <iomanip>
#include <sstream>

namespace chess_coach::player_evidence {
namespace {

void add(std::string& canonical, std::string_view value) {
    canonical += std::to_string(value.size());
    canonical += ':';
    canonical += value;
    canonical += '|';
}

std::uint64_t fnv1a(std::string_view value, std::uint64_t seed) {
    std::uint64_t hash = seed;
    for (unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

} // namespace

PlayerEvidence::PlayerEvidence(std::string evidence_id, std::string player_id, std::string game_id,
                               std::size_t move_index, std::int64_t timestamp_ms,
                               diagnosis::DiagnosisType diagnosis_type,
                               diagnosis::DiagnosisSeverity severity, double confidence,
                               EvidenceRole role, ChessContext context, EvidenceSource source,
                               std::string schema_version)
    : evidence_id_(std::move(evidence_id)), player_id_(std::move(player_id)), game_id_(std::move(game_id)),
      move_index_(move_index), timestamp_ms_(timestamp_ms), diagnosis_type_(diagnosis_type),
      severity_(severity), confidence_(confidence), role_(role), context_(std::move(context)),
      source_(std::move(source)), schema_version_(std::move(schema_version)) {}

std::string stable_evidence_id(std::string_view schema_version, std::string_view player_id,
                               std::string_view game_id, std::size_t move_index,
                               std::int64_t timestamp_ms, diagnosis::DiagnosisType diagnosis_type,
                               EvidenceRole role, std::size_t conclusion_index,
                               std::string_view diagnosis_version,
                               std::string_view source_version_key) {
    std::string canonical;
    add(canonical, schema_version);
    add(canonical, player_id);
    add(canonical, game_id);
    add(canonical, std::to_string(move_index));
    add(canonical, std::to_string(timestamp_ms));
    add(canonical, std::to_string(static_cast<int>(diagnosis_type)));
    add(canonical, std::to_string(static_cast<int>(role)));
    add(canonical, std::to_string(conclusion_index));
    add(canonical, diagnosis_version);
    add(canonical, source_version_key);
    const std::uint64_t first = fnv1a(canonical, 1469598103934665603ULL);
    const std::uint64_t second = fnv1a(canonical, 7809847782465536322ULL) ^
                                 (first + 0x9e3779b97f4a7c15ULL + (first << 6) + (first >> 2));
    std::ostringstream output;
    output << "pe1_" << std::hex << std::setfill('0') << std::setw(16) << first << std::setw(16) << second;
    return output.str();
}

} // namespace chess_coach::player_evidence
