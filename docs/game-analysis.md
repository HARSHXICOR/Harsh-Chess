# Game Analysis 1.0 contract

## Data flow

```text
Game positions → versioned cache lookup → ChessEngine → completed position evidence
                                                     ↓
                         adjacent pre/post evidence → MoveAnalysis[] → summary
```

The orchestrator never classifies the chess reason for a mistake. It reports engine evidence: exact evaluations, PVs, best moves, centipawn loss, depth, and a configurable loss-quality bucket. Hanging pieces, missed tactics, king exposure, and player-level hypotheses belong to later layers.

## Job model

- `analyze` returns immediately with a game-analysis ID.
- A single worker serializes jobs through one engine; `analyze_batch` preserves submission order.
- Progress reports completed positions, total positions, the current position, and cache hits.
- Cancellation propagates to the active engine request and produces one cancelled game report.
- Completion callbacks run on the analyzer worker and must be short and non-throwing.
- Every report has a stable game fingerprint derived from its initial position and UCI move sequence.

## Cache authority

Position evidence is cached independently of a game so transpositions and repeated positions can be reused across games. The game fingerprint belongs to the report rather than the position-cache key.

The cache key includes:

- Canonical board, active color, castling, and legally relevant en-passant state
- Explicit engine/version/build identity supplied by the integrator
- Engine-options/configuration fingerprint
- Depth, nodes, or move-time limit and MultiPV
- Game-analyzer version

Changing any of these fields produces a cache miss. Full move counters are excluded because they do not change engine analysis; the exact game FEN is restored onto cached evidence when building a report.

`MemoryAnalysisCache` is used for fast tests and transient sessions. `FileAnalysisCache` is thread-safe, append-oriented, and reloadable. Android can supply a Room-backed implementation through the same `AnalysisCache` interface. The file implementation intentionally has no eviction or compaction yet.

Only terminal `Completed` results are cached. Cancellation, transport failures, invalid PVs, and partial progress never become authoritative cache entries.

## Report surface

A completed report contains:

- Analysis ID, game hash, exact configuration, cache-hit count, and warnings
- One engine result for every game position
- One analyzed move for every played move
- Both pre-move and post-move engine evidence on each analyzed move
- SAN/UCI move identity, best move, White-normalized evaluations, and mover centipawn loss
- Aggregate best/excellent/good/inaccuracy/mistake/blunder/unknown counts
- Largest exact centipawn loss and its move index

Mate and bounded scores remain `unknown` in centipawn summaries rather than being coerced into invented values.

## Verified behavior

- Full game sequencing and position-level progress
- Pre/post evidence alignment
- Cold-cache engine calls and warm-cache zero-call replay
- Analyzer-version, engine-identity, and limit invalidation
- Two-game batch queuing and cross-game cache reuse
- Active/queued cancellation
- Persistent cache serialization and reconstruction

## Next layer

Chess Diagnosis 1.0 should consume `AnalyzedMove` plus deterministic position/tactical features. Its output must separately identify proven facts, inferred chess diagnoses, confidence, and any later player-model hypothesis.
