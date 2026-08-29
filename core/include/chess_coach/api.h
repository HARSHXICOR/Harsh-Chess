#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Caller owns returned buffers and must call cc_free_string.
const char* cc_validate_move_json(const char* fen, const char* uci);
const char* cc_analyze_position_json(const char* fen);
const char* cc_perft_json(const char* fen, int depth);
const char* cc_parse_pgn_json(const char* pgn);
const char* cc_demo_training_plan_json(int available_minutes);
void cc_free_string(const char* value);
const char* cc_core_version(void);

#ifdef __cplusplus
}
#endif
