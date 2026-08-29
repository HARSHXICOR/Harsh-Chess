# Architecture decisions

## Authority flow

`Chess rules / engine facts → analysis → coaching evidence → player model → training decision → optional LLM explanation`

The Android app never derives chess or coaching truth. Its JNI calls return structured JSON from `core/`. This makes the future iOS bridge consume exactly the same decisions.

## Current scope

The repository contains the first proven seams of the complete system: verified chess rules and games, structured position signals, engine analysis boundaries, player evidence, and recommendations. Persistence, sync, game-level analysis orchestration, and an LLM gateway remain separate subsequent increments; none are faked in the UI.

ChessCore now also supports SAN/PGN and complete game snapshots. Chess Intelligence adds a platform-neutral asynchronous `ChessEngine`; Stockfish is one adapter behind UCI/process boundaries, while deterministic tests use `MockEngine`. Move analysis remains engine evidence and does not directly update coaching diagnoses.

Game Analysis sequences whole games through that interface, caches versioned position evidence, and produces aligned pre/post evidence for every move. Cache storage is injected, so desktop/server can use the file implementation while Android can later use Room without changing the analyzer.

Chess Diagnosis consumes those aligned results and adds deterministic board evidence plus explicitly marked chess inferences. It remains player-agnostic: recurring behavior and skill hypotheses are downstream responsibilities.

Player Evidence attaches immutable occurrence and source provenance to each diagnosis. It is append-only and performs no aggregation, allowing future player-model algorithms to be recalculated without rewriting historical observations.

## Native API rules

- C functions return heap-allocated UTF-8 JSON, released only with `cc_free_string`.
- JSON is a transport boundary; domain state remains C++ types.
- Android JNI never contains chess/coaching logic.
- Add API fields compatibly. Version behavioural changes in the response and coaching logic.
