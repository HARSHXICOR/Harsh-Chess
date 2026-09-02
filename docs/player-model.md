# Player Model 1.1 design contract

## Responsibility

Player Model fuses immutable game `PlayerEvidence` with immutable
`TrainingLearningEvidence` into deterministic, auditable skill estimates.
An estimate is an interpretation of evidence, never a chess fact and never a
coaching decision.

```text
GameEvidence[] + TrainingLearningEvidence[]
        -> separate versioned mappings
        -> deterministic estimator
        -> ModelSnapshot
```

The model does not recommend training, select curriculum, generate language,
infer personality, predict Elo, adapt difficulty, or schedule review.

## Epistemic boundary

Game diagnoses record observed problems, not every opportunity. Training
evidence records controlled task performance, not over-the-board application.
The streams remain typed and independently attributable throughout fusion.

Training interpretation preserves recognition, calculation, and decision
execution as distinct evidence capabilities. Difficulty changes information
weight; retries, hints, accepted alternatives, abandonment, exactness, and active
engagement change reliability. Timing does not create a speed claim because 1.1
has no calibrated per-task time baseline.

The model starts each skill at a neutral prior. Estimated level and confidence
remain separate: more evidence can raise confidence without raising skill.

## Correlation protection

Game signals are capped per game. Training signals are capped per session and
again per content identity across sessions. Qualified independent training
support is bounded by both distinct sessions and distinct content. Consequently,
repeating one puzzle cannot imitate exposure to many independent positions.

```text
same content across many sessions -> one bounded content contribution
many sessions + many content IDs   -> stronger independent support
```

## Versioned interpretation

Game diagnoses use `skill-mapping/1.0`. Training observations use the separate
`training-evidence-policy/1.0`, whose complete configuration fingerprint is
stored in every PM1.1 snapshot. Player Model configuration independently versions
recency, priors, confidence, trend gates, and game/session/content caps.

Changing taxonomy, either mapping, or estimator configuration invalidates a
snapshot. The training policy never changes the original immutable evidence.

## Deterministic estimator

Every mapped observation becomes a reliability-weighted support or challenge
signal. Current estimates apply exponential recency decay and bounded correlated
contributions before combining signals with the neutral prior.

Confidence is a saturating function of effective evidence and qualified
independent game/training coverage. Recent and historical windows are interpreted
with the same caps. Trends are emitted only when both windows meet the configured
observation gate and their difference crosses the versioned threshold.

Retention is always `Unknown` in 1.1. Neither ordinary game mistakes nor
same-session training attempts are delayed, comparable retention measurements.

## Auditability and snapshots

Each skill retains:

- Total, game, and training contribution counts
- Independent-game, qualified-session, and distinct-content counts
- Recognition, calculation, and execution evidence counts
- Estimated level, confidence, recent/historical performance, and gated trend
- Sorted supporting evidence IDs and last-observed time
- Model and game-mapping versions

The snapshot retains separate and combined source-evidence digests, unique source
counts, taxonomy/model/config versions, and training-policy version/fingerprint.
Its stable identity covers the complete semantic payload.

`PM1` serialization adds a backward-readable PM1.1 extension. Existing PM1.0
records still deserialize, while PM1.1 compatibility rejects them. Malformed,
tampered, non-canonical, or internally inconsistent provenance is rejected.
Identical inputs in any order produce byte-for-byte equivalent snapshots.

## Stop boundary

Player Model ends at evidence-backed estimates. Coaching Decision may interpret
those estimates downstream. Adaptive selection, retention, spacing, curriculum,
and AI coaching remain outside PM1.1.

## Verified acceptance cases

- Empty evidence yields neutral estimates, zero confidence, and unknown trend/retention
- Game-only behavior remains deterministic and correlation-capped
- Game and training evidence rebuild into one reproducible snapshot
- First-try, assisted, accepted-alternative, failed, and difficulty-varying outcomes differ
- Recognition, calculation, and execution remain separately auditable
- Same-content repetition cannot imitate diverse independent practice
- Duplicate observations are idempotent and conflicting identities are rejected
- Input order does not affect estimates, digests, serialization, or snapshot identity
- Training-policy/config/taxonomy/mapping changes invalidate compatibility
- PM1.0 snapshots remain readable but are not accepted as PM1.1
