#pragma once

#include "chess_coach/player_evidence/evidence.h"

namespace chess_coach::player_evidence {

std::string serialize(const PlayerEvidence& evidence);
std::optional<PlayerEvidence> deserialize(std::string_view serialized,
                                          std::string* error = nullptr);

} // namespace chess_coach::player_evidence
