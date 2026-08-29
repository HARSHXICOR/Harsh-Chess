# Player Model 1.0 design contract

## Responsibility

Player Model converts immutable `PlayerEvidence` observations into deterministic,
auditable skill estimates. An estimate is an interpretation of evidence, never a
chess fact and never a coaching decision.

```text
PlayerEvidence[] -> versioned mapping -> deterministic estimator -> ModelSnapshot
```

The model does not recommend training, select curriculum, generate coaching
language, infer personality or psychology, predict Elo, or produce categorical
"bad at" labels.

## Epistemic boundary

Game-diagnosis evidence records observed problems. It does not record every
opportunity or a controlled success/failure trial. Player Model 1.0 therefore
cannot estimate a literal error rate. It starts every skill at a neutral `0.5`
prior and adjusts a bounded demonstrated-skill estimate using mapped diagnostic
signals. Confidence describes support for that estimate; it is not the estimate.

More evidence can increase confidence without increasing skill. Repeated signals
inside one game are capped so that one unusual game cannot dominate the model.
Independent games increase confidence more than repeated observations from the
same game. Presentation labels such as Emerging or Strong are outside the core.

## Versioned skill graph

Taxonomy `skill-taxonomy/1.0` contains only skill leaves with explicit evidence
mappings:

- Threat Recognition, Tactical Vision, Tactical Awareness, and Material Safety
- Calculation
- King Safety, Development, and Pawn Structure

The graph also contains non-estimated category nodes for navigation. Categories
do not receive synthetic scores from their children.

Mapping `skill-mapping/1.0` explicitly records diagnosis type, target skill,
weight, direction, and evidence type. A diagnosis may map to more than one skill.
Changing taxonomy, mappings, or estimator semantics requires a new version and
invalidates snapshots built with the old coordinate set.

## Deterministic estimator

For each mapped observation, reliability is derived from mapping weight,
diagnosis confidence, severity, and primary/secondary role. Current estimates
also apply exponential time decay using a configured half-life. Contributions
are capped per game and combined with the neutral prior.

Confidence is a saturating function of effective evidence and independent-game
coverage. It rises with support but is kept separate from the estimated level.
Missing skills remain at the neutral prior with zero confidence and no fabricated
last-observed time.

Recent performance uses a fixed lookback window. Historical performance uses the
older evidence outside that window. Trend is only emitted when both windows have
enough observations and their difference clears a deterministic threshold;
otherwise it is `Unknown` or `Stable`.

Retention is always `Unknown` in 1.0. Ordinary game mistakes are not controlled,
comparable retention measurements.

## Auditability and snapshots

Every skill state retains sorted supporting evidence IDs, observation and game
counts, recent/historical estimates when measurable, trend, uncertainty,
last-observed time, and the relevant version coordinates. A snapshot records the
player, as-of time, source-evidence digest, and deterministic snapshot ID.

`PM1` serialization round-trips every semantic field and rejects malformed,
tampered, non-canonical, or version-incompatible data. Rebuilding from the same
evidence, configuration, versions, and as-of time produces the same snapshot.

## Stop boundary

Player Model ends at evidence-backed estimates. The downstream Coaching Decision
Engine may rank those estimates but cannot move policy into this layer. Exercises
and scheduling belong to the future Training Planner and Adaptive Curriculum.

## Verified acceptance cases

- Every estimated skill has at least one explicit mapping; category nodes have no score
- Missing evidence yields a neutral estimate, zero confidence, unknown trend, and unknown retention
- One diagnosis can support multiple independently auditable skill states
- Repetition inside one game is capped and does not imitate independent exposure
- Confidence rises with independent evidence without becoming the estimated level
- Old evidence decays only in current interpretation and remains in provenance
- Recent and historical windows produce improving, declining, stable, or unknown trends only when gated
- Input order and identical retries do not change snapshot identity
- Snapshot serialization is lossless and tampered identities are rejected
- Evidence/player/time/schema/provenance conflicts are rejected
- Model, taxonomy, mapping, or configuration changes invalidate old snapshots
