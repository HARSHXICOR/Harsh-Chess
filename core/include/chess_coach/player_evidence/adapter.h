#pragma once

#include "chess_coach/player_evidence/evidence.h"

namespace chess_coach::player_evidence {

struct EvidenceAdapterInput {
    std::string player_id;
    std::string game_id;
    std::int64_t game_timestamp_ms{0};
    // Empty uses game_timestamp_ms for every move; otherwise must match game move count.
    std::vector<std::int64_t> move_timestamps_ms;
};

class EvidenceAdapter {
public:
    std::vector<PlayerEvidence> adapt(const EvidenceAdapterInput& input,
                                      const Game& game,
                                      const diagnosis::GameDiagnosisReport& diagnoses,
                                      std::string* error = nullptr) const;
};

} // namespace chess_coach::player_evidence
