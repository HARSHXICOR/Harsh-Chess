# Training Engine 1.0 contract

## Responsibility

Training Engine converts an already-selected `CoachingDecision` into a concrete,
offline-capable session of validated chess interactions.

```text
CoachingDecision + TrainingContentCatalog + SessionRequest
                                      ↓
                               TrainingSession
```

It does not infer weaknesses, reprioritize skills, execute curriculum, adapt
difficulty, evaluate player attempts, create training evidence, teach in natural
language, or invoke an LLM.

## Content boundary

`TrainingContent` is a versioned, source-attributed chess interaction containing:

- Canonical content ID and content version
- Legal FEN position
- One mapped skill and a typed task
- Fixed difficulty band
- Legal solution line and sorted acceptable first moves
- Explanation reference, source coordinates, and string metadata

Content validation uses ChessCore. Every move in the solution must be legal in
sequence, every acceptable move must be legal in the initial position, and the
solution's first move must be accepted. Content has no player inference or
generated teaching prose.

`TC1` serialization is lossless and line-safe. Memory and read-only file catalogs
index validated content by skill and return it in deterministic difficulty/ID
order. This format can scale independently of the selector and can later contain
bundled, curated, generated, or player-derived content without changing session
generation.

## Deterministic selection

The engine accepts only a canonical `PrioritiesSelected` coaching decision. It
never substitutes another objective. Requested duration determines a bounded
exercise count using a versioned fixed seconds-per-exercise policy. A fixed
primary allocation is filled first; remaining slots are shared deterministically
across the decision's secondary objectives. Content is never repeated within a
session, and missing secondary content cannot displace the primary objective.

Difficulty is the authored content difficulty. Training Engine 1.0 does not
change it from player performance.

## Session and auditability

A `TrainingSession` retains player, decision, objective, secondary objectives,
target duration, generated time, selected self-contained exercises, model/policy
coordinates, catalog version, engine configuration fingerprint, and schema
version. Exercise and session IDs are deterministic over their semantic payloads.

`TS1` serialization embeds lossless content snapshots, verifies all chess content,
and rejects malformed, duplicate, tampered, non-canonical, or incompatible data.

## Stop boundary

Training Engine 1.0 still owns no attempt evaluation or feedback behavior. The
downstream `TrainingAttempt`, `TrainingResult`, and training-learning-evidence
contracts now exist as the separate Training Results & Learning Evidence 1.0
subsystem. Retention updates, Player Model ingestion, adaptive selection, lesson
generation, puzzle generation, training games, cloud services, social features,
and UI remain outside this boundary.
