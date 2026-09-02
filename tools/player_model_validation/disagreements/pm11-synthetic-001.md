# Disagreement PM11-SYNTHETIC-001

Gate: Training/game separation
Status: Investigated — human calibration unresolved; blocks Adaptive Training

## Observation

One hundred correct, diverse, intermediate training observations combined with
ten independent hanging-piece game failures produce:

- Threat Recognition estimate: `0.8388`
- Confidence: `0.8928`
- Game evidence: `10`
- Training evidence: `100`
- Transfer: `Unknown`

## Expected behavior

The snapshot must preserve source separation, keep transfer `Unknown`, apply all
correlation caps deterministically, and reproduce the current policy's exact
mathematical result. A high fused estimate must not be interpreted as demonstrated
over-the-board transfer.

## Investigation data

The independent contribution ledger reconciles production within `1e-12`:

- Game effective weight: `7.03555197`
- Training effective weight: `42.91362066`
- Prior numerator/denominator: `1.5 / 3.0`
- Final numerator/denominator: `44.41362066 / 52.94917263`
- Reconstructed estimate: `0.83879726`
- Reconstructed confidence: `0.89275981`
- Reordered input: byte/object-equivalent snapshot

All seven counterfactuals and the complete ledger are recorded in
`expected/source-separation-investigation-1.0.md`.

## Root cause

Classification: **INCONCLUSIVE — REQUIRES HUMAN DATA**

The implementation matches the current policy. The large estimate follows from
the synthetic source-volume imbalance: 100 uncapped positive training signals
contribute substantially more effective weight than 10 negative game signals.
Confidence is calculated separately and is not conflated with the estimate.

The implementation is not demonstrated to be wrong. The original expectation
that ten game failures should outweigh one hundred independent training successes
was not encoded in the policy and is not yet supported by human calibration.

## Calibration question

- Should snapshots expose separate game and controlled-training performance estimates?
- Should cross-source fusion have an explicit source-balance cap?
- Should capability-specific estimates remain separate until transfer is observed?
- How should Coaching Decision treat a high fused estimate with weak game application?

## Action

No production change. The current constants are explicitly calibration candidates,
not defects. Collect 20–50 real games, matching training records, and blind human
assessments before resolving the semantic source-separation question. Adaptive
Training Foundation 1.0 remains blocked.
