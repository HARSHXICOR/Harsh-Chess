# Player Model 1.1 Validation 1.0

This is a validation harness, not a production subsystem and not an estimator
tuning tool. It tests whether PM1.1 behaves in the intended direction before
Adaptive Training is allowed to begin.

## Automated boundary scenarios

`player_model_validation` evaluates:

1. Diagnosis-to-skill mapping without unrelated-skill movement
2. Separation pressure between controlled training success and game failures
3. Adversarial repetition of one content identity across many sessions
4. Directional difficulty sensitivity
5. The human-calibration gate, which always remains pending without real data

Build and run:

```sh
cmake -S core -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --target player_model_validation
./build/core/player_model_validation
./build/core/player_model_validation --json
./build/core/player_model_validation --output validation-report.md
```

The training/game separation threshold is a validation alarm, not a scientifically
calibrated constant. A suspicious result must be investigated and entered in the
disagreement log; it must not trigger arbitrary parameter optimization.

## Source Separation Investigation 1.0

`player_model_source_investigation` independently reconstructs PM1.1 aggregation,
reconciles its ledger against production within `1e-12`, verifies reordered-input
equivalence, and runs the seven locked counterfactuals:

```sh
cmake --build build/core --target player_model_source_investigation
./build/core/player_model_source_investigation
ctest --test-dir build/core -R player_model_source_investigation --output-on-failure
```

The investigation found no implementation defect. It classifies the semantic
question as `INCONCLUSIVE — REQUIRES HUMAN DATA`, makes no production change, and
records current constants only as calibration candidates. See
`expected/source-separation-investigation-1.0.md` for the complete audit.

## Real-data protocol

The empirical gate requires 20–50 genuine games from a known player plus their
controlled training records:

1. Place original PGNs in `games/`. Do not rewrite outcomes to fit expectations.
2. Analyze them through the versioned Game Analysis and Diagnosis pipeline.
3. Export canonical `PlayerEvidence` records with exact engine/config provenance.
4. Place canonical `TLE1` training evidence in `training/`.
5. Record a pre-model human assessment using `disagreements/TEMPLATE.md`.
6. Rebuild PM1.1 from the complete evidence set at one fixed as-of timestamp.
7. Compare every skill, source count, confidence, trend, and supporting ID.
8. Record agreements and disagreements before considering configuration changes.

Real PGNs and assessments are intentionally not fabricated or checked in by this
milestone. Sensitive player data should remain local unless explicit consent and
repository policy permit it.

## Advancement gate

Adaptive Training Foundation 1.0 may start only after:

- Automated directional gates are acceptable
- Training/game separation has an explicit resolution
- At least one 20–50-game human calibration report is complete
- Every disagreement is retained, not silently edited away
- A full Release test run remains green
