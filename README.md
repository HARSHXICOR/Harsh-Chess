# Chess Coach

Android-first chess coaching platform. Chess truth, diagnosis, evidence, player estimates, and structured coaching priorities live in the portable C++20 core; the Android application is a Kotlin/Compose client over a small C ABI.

## Current milestones

### ChessCore 1.0 candidate

- Deterministic FEN parser/serializer and legal move generator (including castling, en passant and promotion)
- Known-position perft verification through depth 4, including Kiwipete and an en-passant endgame
- Checkmate, stalemate, fifty-move, threefold-repetition, and insufficient-material detection
- SAN generation/parsing and PGN import/export over a platform-neutral game representation
- Position signals: material, king safety, development, pawn-structure and immediate threats
- Stable JSON C API (including PGN and perft), JNI bridge, and Android Compose shell

### Chess Intelligence 1.0 candidate

- Platform-neutral asynchronous `ChessEngine` contract with request IDs
- Structured depth/nodes/time/MultiPV limits, scores, PVs, progress, and terminal results
- Transport-independent UCI protocol parser/client
- POSIX process transport with no shell command execution
- Asynchronous Stockfish adapter with latest-request cancellation
- Deterministic cancellable `MockEngine` for CI and coaching tests
- Engine-evidence-only move analysis with side-to-move score normalization
- Fake UCI executable for end-to-end adapter tests without Stockfish

### Game Analysis 1.0 candidate

- Asynchronous serial job scheduler and batch queue over `ChessEngine`
- Position-by-position engine analysis with cancellation and progress
- Complete pre/post engine evidence retained for every played move
- Versioned position cache keys covering engine build, options, limits, and analyzer version
- Thread-safe memory cache and append-oriented persistent file cache
- Cross-game position reuse with game-level report fingerprints
- Deterministic move-quality summaries kept separate from chess diagnosis

### Chess Diagnosis 1.0 candidate

- Explicit proven-engine, proven-board, and inferred-diagnosis provenance
- Material, best-line capture, hanging-piece, fork, absolute-pin, check, and mate evidence
- High-confidence king-zone, development, doubled-pawn, and piece-activity signals
- Deterministic mistake classifier with configurable thresholds, depth-aware confidence, and severity
- Whole-game diagnosis reports and diagnosis counts
- No player-history, weakness, training, or LLM decisions in the diagnosis layer

### Player Evidence 1.0 candidate

- Truly immutable observation objects with no mutation API
- Deterministic version-aware evidence IDs
- One append-only observation per primary or secondary diagnosis
- Player, game, move, timestamp, severity, confidence, context, and source provenance
- Lossless versioned serialization with canonical-ID validation
- Idempotent memory and persistent file stores with conflict rejection
- No aggregation, skill estimate, weakness label, curriculum, training, or LLM dependency

### Player Model 1.1 candidate

- Versioned eight-skill taxonomy with category-only graph nodes
- Explicit versioned diagnosis-to-skill mappings with weights and directions
- Neutral-prior bounded estimates, confidence, and independent-game accounting
- Recency decay, recent/historical windows, and evidence-gated trend detection
- Per-game contribution caps so repeated events in one game do not imitate exposure
- Separate fusion of canonical game evidence and controlled training-learning evidence
- Versioned interpretation of capability, difficulty, attempts, hints, exactness, outcome, and engagement
- Per-session and per-content caps so puzzle repetition cannot imitate diverse practice
- Separate game/training/capability counts, source digests, policy provenance, and supporting IDs
- Sorted supporting evidence IDs and deterministic, lossless model snapshots
- Model/taxonomy/mapping/config invalidation coordinates
- Backward-readable PM1.0 snapshots; retention remains unknown; no recommendations, curriculum, Elo, psychology, or LLM

### Coaching Decision Engine 1.0 candidate

- Explicit candidate generation for every modeled skill
- Minimum evidence, independent-game, and confidence eligibility gates
- Observable weakness, confidence, recency, trend, curriculum, readiness, cooldown, and dependency factors
- Versioned acyclic prerequisite policy that blocks unready advanced skills
- Deterministic primary and secondary priority ranking with explicit unknown outcomes
- Complete rationale codes, selected evidence IDs, and source-model provenance
- Lossless `CD1` decision serialization with canonical-ID validation
- Policy/config/prerequisite/model/taxonomy/mapping invalidation
- No exercises, lessons, curriculum execution, language generation, adaptive difficulty, UI, or LLM

### Training Engine 1.0 candidate

- Versioned `TrainingContent` format with source provenance and typed chess tasks
- ChessCore validation of canonical FENs, legal acceptable moves, and legal solution lines
- Deterministic memory and read-only file catalogs ordered by skill, difficulty, and content ID
- Fixed-policy duration and primary/secondary objective allocation
- Self-contained exercises with stable content, exercise, and session identities
- Lossless `TC1` content and `TS1` session serialization with tamper rejection
- Player/decision/model/policy/catalog/engine provenance and invalidation
- No attempt scoring, results, training evidence, adaptation, content generation, teaching, UI, or LLM

### Training Results & Learning Evidence 1.0 candidate

- Immutable raw attempts that preserve complete submitted UCI trajectories, timing, hints, and client provenance
- Deterministic replay against the exact session exercise with typed exact, accepted, incorrect, illegal, and malformed judgments
- Explicit first-attempt success, retry success, completed-unsolved, and abandoned outcomes
- Separate active and elapsed timing with strict ordered, non-overlapping attempt validation
- Immutable results embedding content snapshots plus session/decision/model/policy/catalog/engine provenance
- One-result-to-one-observation learning-evidence adapter with recognition, calculation, and decision-execution capabilities
- Lossless `TA1`, `TR1`, and `TLE1` serialization and idempotent append-only memory/file stores
- Training evidence remains separate from game evidence; PM1.1 interprets it through a versioned policy, with no adaptation, retention inference, curriculum, UI, or LLM

### Player Model 1.1 Validation and Source Separation Investigation

- Deterministic validation harness for skill mapping, source separation, repetition resistance, and difficulty direction
- Machine-readable JSON and human-readable Markdown reports
- Real PGN/training intake protocol and structured human disagreement log
- Mapping, repetition, and difficulty scenarios currently pass
- The `0.8388` source-separation result is fully reconciled by an independent contribution ledger and seven counterfactuals
- Classification is `INCONCLUSIVE — REQUIRES HUMAN DATA`; no implementation bug was found and no production constants were changed
- Human calibration on 20–50 genuine games is pending; Adaptive Training remains blocked

### Human Calibration Tooling 1.0

- Strict versioned manifest and blind `HA1` assessment contracts
- Canonical PGN, game-evidence, and training-evidence provenance validation
- Hard production gate requiring at least 20 distinct games
- Deterministic game-only, training-only, and fused PM1.1 rebuilds
- Independently reconciled source weights and weighted-signal ledgers
- Reproducible Markdown, JSON, and canonical snapshot outputs
- Private calibration datasets excluded from Git by default
- No automatic tuning, transfer inference, PM1.1 policy changes, or Adaptive Training

### Foundation Core training set and Android 0.4

- 16 engine-checked exercises (two per skill), each with its own instruction, hints and explanation
- Authoring tool that validates positions, acceptable moves and scripted replies before writing `TC1`
- Multi-move calculation exercises: the app plays the authored defence, or a computer reply after a deviation
- `cc_legal_moves_json` C API so the board shows legal moves without judging answers itself
- Board with coordinates, legal-move markers, last-move and check highlights, orientation for the side to move, promotion choice and TalkBack labels
- Play as White or Black at three levels; computer thinks off the main thread; games saved once with their real result
- Per-skill progress on the Progress tab; learning-evidence export format unchanged

## Repository layout

- `core/` shared C++20 chess-intelligence systems
- `android/` Android application and JNI bridge
- `content/` versioned concepts/curriculum content
- `docs/` architectural decisions and API contracts
- `calibration/private/` ignored location for consented player calibration data

## Build the core locally

The core has no third-party dependencies. With CMake installed:

```sh
cmake -S core -B build/core
cmake --build build/core
ctest --test-dir build/core --output-on-failure
```

Android builds require Android Studio/JDK 17 plus the Android SDK/NDK. The repository deliberately does not vendor Stockfish; distribution and source-availability obligations must be reviewed before a real binary is added.

See the `docs/` directory for milestone contracts and the complete system flow. The PM1.1 validation harness and current disagreement are under `tools/player_model_validation/`.
