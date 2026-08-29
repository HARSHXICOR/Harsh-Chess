# Coaching Decision Engine 1.0 contract

## Responsibility

The Coaching Decision Engine answers one question: given a versioned Player Model
snapshot, recent priority activity, and the skills for which curriculum exists,
what skill should a future coach prioritize next?

```text
ModelSnapshot + AvailableCurriculum + RecentPriorityActivity
                              ↓
                    CoachingDecision
```

It selects objectives. It does not select exercises, generate lessons, execute a
curriculum, adapt difficulty, produce user-facing language, or invoke an LLM.

## Explicit unknown

The engine never forces a priority. A skill is ineligible when its evidence count,
independent-game count, or model confidence is below the versioned policy minimum.
If no available skill is eligible, the result is `InsufficientEvidence`. If no
curriculum is available, the result is `NoAvailableCurriculum`.

## Explainable scoring

Every candidate exposes the factors used in its deterministic score:

```text
weakness signal × model confidence × evidence recency × trend factor
× curriculum value × prerequisite readiness × recent-activity factor
× dependency value
```

The policy never interprets this score as a fact. It is only a ranking coordinate.
Repeated evidence is already correlation-capped by Player Model; the decision
engine consumes the resulting state without re-diagnosing games.

Recent priority activity reduces a candidate during a fixed cooldown. It does not
claim that training occurred or that the skill improved. Improving trends reduce
urgency; declining trends increase it. Old evidence decays priority without being
deleted.

## Prerequisites

Policy `coaching-policy/1.0` owns an explicit acyclic prerequisite graph. Advanced
skills are blocked when a prerequisite is unknown, insufficiently supported,
below its readiness level, or declining. A blocked dependent can increase the
priority of its eligible prerequisite, with the dependency factor recorded.

The 1.0 graph is deliberately small:

- Tactical Vision requires Threat Recognition
- Tactical Awareness requires Threat Recognition
- Calculation requires Threat Recognition and Tactical Vision

Other mapped skills have no prerequisites in this version. Policy changes require
a new version.

## Auditability

A decision retains the player ID, all evaluated candidates, eligibility and rationale codes,
every numeric score component, selected primary and secondary skills, sorted
supporting evidence IDs, constraints, source snapshot identity, and all model,
mapping, taxonomy, policy, configuration, and schema versions.

`CD1` serialization is lossless. Decision IDs are deterministic over the complete
semantic payload. Malformed, non-canonical, tampered, or incompatible decisions
are rejected or invalidated.

## Stop boundary

The output is a structured priority decision. The downstream Training Engine may
select authored exercises for it but cannot move selection into this subsystem.
Sessions, feedback, natural-language coaching, UI, bots, personality models, and
adaptive difficulty are not part of the decision engine.

## Verified acceptance cases

- Empty or under-supported model states produce `InsufficientEvidence`
- Missing curriculum produces `NoAvailableCurriculum`; supported high states can produce `NoPriorityNeeded`
- Curriculum and prerequisite input order do not change a decision
- Recent priority activity reduces urgency without claiming that training occurred
- Low or unknown prerequisites block dependent skills and raise eligible foundations
- Ready prerequisites permit advanced candidates
- Recency, trend, curriculum value, cooldown, and dependency components remain observable
- Ranking deterministically produces a primary and bounded secondary list
- Selected evidence is the sorted union of evidence supporting selected candidates
- Decision serialization is lossless and rejects tampering or trailing data
- Numeric policy, prerequisite graph, model, taxonomy, and mapping changes invalidate decisions
- Duplicate curriculum, invalid activity, cyclic prerequisites, and tampered model snapshots are rejected
