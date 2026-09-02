# Player Model Human Calibration 1.0

This tool reproduces a PM1.1 snapshot from a frozen real-player dataset and
compares it with a blind human assessment. It is deliberately unable to modify
Player Model configuration or optimize weights.

## Dataset

A dataset directory contains:

```text
manifest.json
games.tsv
games/*.pgn
game-evidence.pe1
training-evidence.tle1
assessment.ha1
```

`manifest.json` follows `schema/manifest.schema.json`. All input paths must be
relative to the manifest directory and cannot contain `..` components.

`games.tsv` contains exactly three tab-separated fields per non-empty line:

```text
game-id<TAB>game-timestamp-ms<TAB>relative-pgn-path
```

The runner parses every PGN, rejects duplicate game IDs and duplicate canonical
games, and verifies that every `PE1` observation matches its listed game hash,
is not timestamped before the indexed game, and matches the player, engine
identity/configuration, and analyzer version. The
evidence file must be produced beforehand by the versioned Game Analysis → Chess
Diagnosis → Evidence Adapter pipeline. This keeps expensive engine execution out
of the read-only comparison run while retaining its exact provenance.

`training-evidence.tle1` contains one canonical `TLE1` record per line.

## Prepare game evidence

Run the fixed, version-pinned analysis pipeline before the read-only calibration
comparison. This writes sorted canonical `PE1` records and never changes PM1.1
weights or snapshots.

```sh
./build/core/player_model_calibration_prepare \
  --games-index calibration/private/player-001/games.tsv \
  --output calibration/private/player-001/game-evidence.pe1 \
  --stockfish /absolute/path/to/stockfish \
  --player-id player-001 \
  --engine-identity 'stockfish/18|macos-arm64|sha256:<verified-release-sha256>' \
  --depth 15
```

Use `Threads=1`, fixed depth, and a recorded executable release digest for a
repeatable pilot. The configured engine identity/configuration is embedded in
each PE1 record and must exactly match the calibration manifest.

## Blind human assessment

The assessment must be completed before its author sees the model comparison.
Its first line is:

```text
HA1<TAB>player-id<TAB>assessor-pseudonym<TAB>assessed-at-ms<TAB>BLIND
```

Exactly one row for each of the eight skills follows:

```text
skill-key<TAB>estimate-or-NA<TAB>confidence-or-NA<TAB>SUPPORTED|NOT_SUPPORTED|UNKNOWN<TAB>comma-separated-game-ids<TAB>hex-encoded-notes
```

Use `NA` rather than inventing a judgment. Human supporting game IDs must exist
in `games.tsv`. See `schema/assessment-template.ha1`.

## Run

```sh
cmake -S core -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --target player_model_calibration
./build/core/player_model_calibration \
  --manifest calibration/private/player-001/manifest.json \
  --output calibration/private/player-001/report
```

The production CLI enforces at least 20 distinct canonical games and at least one
training observation. It writes:

- `summary.md`: human-readable source comparison
- `results.json`: deterministic machine-readable findings and evidence IDs
- `snapshot.pm1`: canonical fused PM1.1 snapshot

Every skill includes game-only, training-only, and fused estimates; fused
confidence; source-specific effective weights and weighted signals; human
judgment; and supporting provenance. The source ledger must reconcile the fused
production estimate within `1e-12`.

Agreement bands (`≤0.10`, `≤0.20`, `>0.20`) are report triage aids, not calibrated
truth and not model inputs. The output cannot authorize Adaptive Training. Human
review and a separately approved PM1.1 acceptance or PM1.2 proposal remain
required.
