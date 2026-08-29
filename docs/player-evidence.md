# Player Evidence 1.0 contract

## Responsibility

Player Evidence records that a versioned chess diagnosis occurred to a particular player in a particular game and move. It is an immutable observation log—not a skill model.

```text
GameDiagnosisReport + player/game occurrence metadata
                         ↓
                   EvidenceAdapter
                         ↓
              append-only PlayerEvidence[]
```

This subsystem never emits counts, mastery, weakness, retention, trend, recommendation, curriculum, or training decisions.

## Immutable observation

Each `PlayerEvidence` contains:

- Deterministic evidence ID
- Player ID and game ID
- Zero-based move index
- Exact occurrence timestamp in milliseconds
- Diagnosis type, role, severity, and confidence
- Typed chess context
- Complete source/version coordinates
- Schema version

All fields are private and `const`; the class is copy-constructible but neither copy-assignable nor move-assignable. There are no setters. Correction or re-analysis produces another versioned observation rather than rewriting the old value.

Moves without a diagnosis produce no observation. A move with a primary and secondary diagnosis produces two distinct observations.

## Stable identity

`pe1_<128-bit-hex>` IDs are deterministically derived from length-delimited canonical identity fields:

- Schema version
- Player and game IDs
- Move index and occurrence timestamp
- Diagnosis type and primary/secondary role
- Conclusion index and diagnosis version
- Game hash, engine/build identity, engine configuration, game-analyzer version, and diagnosis-report version

Transient engine and game-analysis request IDs are preserved as provenance but excluded from identity, so retrying identical work remains idempotent. Changing a material source version/configuration produces a distinct observation. The hash is a stable non-cryptographic identifier, not a security signature.

## Provenance

The source records:

- Diagnosis and diagnosis-report versions
- Game hash and game-analysis request ID
- Engine/build identity and configuration fingerprint
- Game-analyzer version
- Conclusion index, domain, and deterministic detail code
- Supporting proven fact codes

Together with player ID, game ID, and move index, this allows a future model conclusion to trace back to the exact game occurrence and the versioned diagnosis pipeline that generated it.

## Chess-specific context

The adapter preserves only measurable chess context:

- Moved piece and from/to squares
- Captured piece when the best reply captures
- Material delta in the supplied engine line
- Exact centipawn loss when available
- Deterministic opening/middlegame/endgame phase label
- Played move, engine-best move, and best reply
- Best-reply check and pre/post forced-mate flags

It intentionally has no fields such as impulsiveness, awareness, calculation weakness, or tactical skill.

## Serialization and storage

The `PE1` serialization is single-line, versioned, string-safe, and round-trips every semantic field at full double precision. Deserialization validates enum ranges, optional fields, trailing data, confidence bounds, and canonical evidence identity.

`PlayerEvidenceStore` exposes only:

- `append`
- `get`
- `for_player`

There is no update, upsert, counter, aggregate, or delete API. Identical append retries are idempotent. Reusing an ID with a different payload is rejected. Both memory and persistent append-oriented file implementations are supplied; Android can later implement the same interface with Room.

Player queries return observations ordered by timestamp, game ID, move index, then evidence ID. The file store reloads observations without semantic loss and rejects malformed or conflicting records.

## Verified acceptance cases

- Identical diagnosis and occurrence metadata produce byte-identical evidence and IDs
- Object immutability is enforced by compile-time type traits
- Game/move provenance, timestamps, severity, and confidence are preserved exactly
- Diagnosis, engine, analyzer, report, and schema versions survive serialization
- Typed chess context survives serialization
- Primary and secondary diagnoses from one move produce distinct IDs
- Identical diagnoses in different games produce independent IDs
- Changed engine/build identity produces a distinct ID
- Invalid timestamp arrays and incomplete diagnosis reports are rejected
- No-diagnosis moves produce no observations
- Serialization is lossless and tampered identity is rejected
- Memory and file appends are idempotent
- Conflicting immutable payloads are rejected
- Persistent store reconstruction returns the original observations

## Stop boundary

Player Model is intentionally not part of this milestone. The next design question is how to aggregate many heterogeneous immutable observations into calibrated skill estimates while retaining evidence IDs and uncertainty. No such aggregation is implemented here.
