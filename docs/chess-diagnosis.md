# Chess Diagnosis 1.0 contract

## Responsibility

Chess Diagnosis answers: “What happened in this position?” It has no player identity, history, rating, skill state, curriculum, training recommendation, or language-model dependency.

```text
Position + played move + pre/post engine evidence
                         ↓
              deterministic board comparison
                         ↓
                    ChessEvidence
                         ↓
                 MistakeClassifier
                         ↓
                    ChessDiagnosis
```

## Epistemic boundary

Every evidence item carries one of three explicit certainty classes:

- `ProvenEngine`: supplied by completed, legality-validated engine analysis, such as an exact evaluation, best move, PV, or forced-mate score.
- `ProvenBoard`: reproducible directly from ChessCore, such as a legal capture, material count, attack relation, absolute pin, fork relation, check, or pawn-structure change.
- `Inferred`: the classifier’s explanation of those facts, such as `HANGING_PIECE` or `MISSED_CAPTURE`.

Facts and inferences are stored in separate arrays. A diagnosis never emits a player weakness hypothesis. Repeated-pattern interpretation belongs to Player Evidence and the Player Model.

## Initial evidence surface

Engine:

- Played and best moves
- Exact White-normalized pre/post centipawn evaluations and mover loss
- Native mate scores
- Depth and pre/post principal variations

Material and tactical:

- Material before the move, after the move, and after the supplied legal engine line
- Best-reply captures and whether the moved piece is captured
- Valuable multi-target attacks created by the best reply
- Absolute slider pins against a king
- Best-reply checks
- Forced-mate ownership before and after the move

King and positional:

- Change in attacked squares in the mover king’s immediate zone
- Developed-piece-count change
- Added and removed doubled-pawn features
- Geometric attacked-square-count change for the moved piece

The activity measure is geometric reach, not a strategic piece-quality judgment. Space, weak squares, sacrifices, relative pins, skewers, overload, deflection, clearance, and multi-stage combinations remain future evidence detectors.

## Classifier priority

The deterministic classifier currently considers, in order:

1. Allowed forced mate
2. Missed forced mate
3. Best-line capture of the moved piece
4. Best-reply fork
5. Newly created absolute pin
6. Proven material loss in the engine line
7. Missed engine-best capture
8. Measurable king-zone exposure
9. Added pawn-structure defect
10. Lost development
11. Low-confidence unspecified tactical oversight

Centipawn loss is a significance gate, not the diagnosis itself. Specific diagnoses require matching engine and/or board evidence. If a large loss has no proven supported motif, it is labeled only as a lower-confidence generic tactical oversight.

Confidence combines deterministic motif strength with engine depth. Proven board facts retain confidence `1.0`; inferred diagnosis confidence decreases for shallow analysis. Thresholds and minimum reliable depth are versioned through `DiagnosisPolicy` and the diagnosis version.

Mate and bounded scores are never converted into invented centipawn values.

## Whole-game output

`classify_game` requires a completed, move-aligned `GameAnalysisReport`. It produces one diagnosis per move, a stable game hash, and primary-diagnosis counts. Cancelled, failed, or misaligned analysis is rejected.

## Verified positive and negative cases

- Moved queen captured by the legal engine-best reply → hanging piece
- Attacked queen without best-line capture or evaluation loss → no hanging-piece diagnosis
- Best-reply knight fork of king and rook → fork
- Quiet reply in the same board setup → no fork
- Absolute rook/knight/king alignment → pin relation
- Broken alignment → no pin
- Exact post-move mate score → allowed forced mate
- Exact pre-move mate lost → missed forced mate
- Engine-best legal capture omitted → missed capture
- Developed knight returned to its home rank with significant loss → development loss
- Pawn capture creating doubled pawns → proven pawn-structure change
- Identical hanging-piece facts at shallow and deep depth → same diagnosis, lower shallow confidence
- Facts never appear as inferred; classifier conclusions never appear as proven facts
- Completed game analysis aligns to one diagnosis per move; cancelled analysis is rejected

## Next milestone

Player Evidence converts diagnoses into immutable observations with game ID, move index, timestamp, severity, confidence, context, and source version. It does not aggregate occurrences or label weaknesses; both responsibilities belong to the future Player Model.
