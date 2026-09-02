# Architecture decisions

## Authority flow

`Chess rules / engine facts → analysis → diagnosis → game evidence → player model → coaching decision → training engine → attempt → result → separate training evidence`

The Android app never derives chess truth or player estimates. Its JNI calls return structured JSON from `core/`. This keeps future platform bridges thin.

## Current scope

The repository contains verified chess rules and games, structured engine analysis, whole-game orchestration, diagnosis, immutable game evidence, deterministic player-skill estimates, structured coaching priorities, validated chess content, deterministic training sessions, attempt evaluation, immutable results, and separate training learning evidence. Player-model feedback from training, adaptation, sync, and an LLM gateway remain subsequent increments; none are faked in the UI.

ChessCore now also supports SAN/PGN and complete game snapshots. Chess Intelligence adds a platform-neutral asynchronous `ChessEngine`; Stockfish is one adapter behind UCI/process boundaries, while deterministic tests use `MockEngine`. Move analysis remains engine evidence and does not directly update coaching diagnoses.

Game Analysis sequences whole games through that interface, caches versioned position evidence, and produces aligned pre/post evidence for every move. Cache storage is injected, so desktop/server can use the file implementation while Android can later use Room without changing the analyzer.

Chess Diagnosis consumes those aligned results and adds deterministic board evidence plus explicitly marked chess inferences. It remains player-agnostic: recurring behavior and skill hypotheses are downstream responsibilities.

Player Evidence attaches immutable occurrence and source provenance to each diagnosis. It is append-only and performs no aggregation, allowing Player Model versions to be rebuilt without rewriting historical observations.

Player Model 1.1 fuses game observations with separate controlled-training observations through independent versioned mappings. It separates estimated level from confidence, caps correlated contributions within games, sessions, and repeated content, applies recency without deleting history, exposes gated trends, and retains every supporting evidence ID and source digest. Retention remains unknown because same-session success is not a delayed retention measurement. The model emits no coaching or training decision.

The Coaching Decision Engine consumes a complete model snapshot plus available curriculum skills and recent priority activity. It gates unknown states, applies a versioned prerequisite policy, exposes every ranking factor and rationale code, and emits deterministic primary/secondary objectives. It does not select or generate training.

Training Engine consumes that decision without changing its objectives. It validates authored chess interactions through ChessCore, selects catalog content with a fixed versioned policy, and emits self-contained deterministic sessions. It does not score attempts or feed results back into Player Evidence.

Training Results records raw attempt trajectories and deterministically replays them against the exact session exercise. It emits immutable results and converts each result into one separate training-learning observation. Training evidence is not `PlayerEvidence` and remains independently stored. Player Model 1.1 consumes it through an explicit interpretation policy rather than silently treating controlled practice as an ordinary game diagnosis.

## Native API rules

- C functions return heap-allocated UTF-8 JSON, released only with `cc_free_string`.
- JSON is a transport boundary; domain state remains C++ types.
- Android JNI never contains chess-intelligence logic.
- Add API fields compatibly. Version behavioural changes in domain contracts.
