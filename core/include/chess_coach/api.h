#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Caller owns returned buffers and must call cc_free_string.
const char* cc_validate_move_json(const char* fen, const char* uci);
const char* cc_analyze_position_json(const char* fen);
// Every legal move in the position, with SAN, plus side to move, check and status.
const char* cc_legal_moves_json(const char* fen);
const char* cc_computer_move_json(const char* fen, int depth);
const char* cc_perft_json(const char* fen, int depth);
const char* cc_parse_pgn_json(const char* pgn);
const char* cc_evaluate_training_attempt_json(const char* content_record,
    const char* player_id, const char* client_instance_id,
    long long started_at_ms, long long completed_at_ms,
    int hints_used, const char* submitted_moves_csv);
void cc_free_string(const char* value);
const char* cc_core_version(void);

#ifdef __cplusplus
}
#endif
