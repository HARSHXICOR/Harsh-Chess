# PM1.1 synthetic validation baseline

Core version: `0.10.0`
Validation schema: `pm-validation/1.0`

| Gate | Status | Primary | Comparison |
|---|---:|---:|---:|
| skill_mapping | PASS | 0.4050 | 0.5000 |
| training_game_separation | SUSPICIOUS | 0.8388 | 0.8928 |
| repetition_resistance | PASS | 0.6250 | 0.9387 |
| difficulty_sensitivity | PASS | 0.6551 | 0.4539 |
| human_calibration | PENDING | — | — |

## Current conclusion

PM1.1 resists repeated-content inflation and behaves in the intended direction
for mapping and difficulty. It does not yet demonstrate adequate separation when
large amounts of diverse training success conflict with repeated game failures.

This is a recorded validation disagreement. Source Separation Investigation 1.0
reconciled the current mathematics without finding an implementation defect, but
the semantics remain inconclusive pending human data. Adaptive Training is not ready.
Constants have not been retuned in response.
