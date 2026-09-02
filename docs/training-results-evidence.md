# Training Results & Learning Evidence 1.0 contract

## Responsibility

This subsystem records what a player submitted during a generated training
session, evaluates the complete attempt trajectory against the immutable exercise,
and converts the result into separate append-only learning evidence.

```text
TrainingSession + TrainingAttempt[]
                 ↓
       deterministic evaluation
                 ↓
          TrainingResult
                 ↓
      TrainingLearningEvidence
```

It does not update Player Model, infer a weakness, alter Coaching Decision,
select another exercise, adapt difficulty, schedule review, estimate retention,
teach, or invoke an LLM.

## Attempt boundary

An attempt is an immutable client event containing canonical identity, player,
session, exercise, zero-based attempt index, start/end timestamps, the complete
submitted UCI move sequence, cumulative hints used before submission, client
provenance, and schema version.

Attempts do not claim correctness. Malformed or illegal submitted moves remain
valid recorded attempts and are classified by the evaluator rather than discarded.
`TA1` serialization is lossless and append-only stores reject conflicting IDs.

## Deterministic evaluation

The evaluator validates the canonical session, exact player/exercise coordinates,
ordered non-overlapping attempt timeline, nondecreasing hints, and completion time.
It replays every submitted sequence through ChessCore and emits one typed judgment:

- Exact solution
- Accepted alternative first move
- Incorrect legal response
- Illegal move sequence
- Malformed response

Calculation tasks require the complete authored solution line. Other 1.0 tasks
accept one legal authored first move. A result distinguishes first-attempt success,
success after retries, completed-unsolved, and abandonment. Attempts after a solved
response are invalid. Active time and elapsed time remain separate.

## Result boundary

`TrainingResult` embeds the complete immutable attempts, typed judgments, outcome,
authored expected solution, skill/difficulty/task coordinates, content identity,
session/decision/model/policy/catalog/engine provenance, evaluator version, and
result schema. Stable IDs and `TR1` serialization cover the complete semantic
payload. Memory and persistent file stores are append-only and idempotent.

## Learning evidence boundary

`TrainingLearningEvidence` is not game diagnosis evidence. It records a controlled
isolated-training observation with capability type (recognition, calculation, or
decision execution), outcome, attempts, hints, timing, exactness, task/difficulty,
supporting attempt IDs, result ID, and complete source versions.

The adapter is one-result-to-one-observation and performs no aggregation. Stable
`TLE1` IDs, lossless serialization, and append-only memory/file stores preserve
the audit chain independently of `PlayerEvidence`.

## Stop boundary

This subsystem still does not update Player Model itself. Player Model 1.1 now
consumes its immutable output through a separate versioned interpretation policy.
Retention inference, transfer measurement, adaptive difficulty, exercise spacing,
curriculum execution, and AI coaching remain future milestones.
