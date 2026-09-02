# PM1.1 Source Separation Investigation 1.0

## Baseline

- Training observations: 100
- Independent game failures: 10
- Threat Recognition: `0.83879726`
- Confidence: `0.89275981`
- Transfer: `Unknown`

## Counterfactuals

| Case | Estimate | Confidence |
|---|---:|---:|
| Game evidence only | 0.14946861 | 0.53009331 |
| Training evidence only | 0.96732996 | 0.87733478 |
| 50 game failures / 50 training successes | 0.38495809 | 0.90420626 |
| 10 game failures / 100 training successes | 0.83879726 | 0.89275981 |
| 100 game failures / 10 training successes | 0.07458589 | 0.92560159 |
| 50 training successes, identical content | 0.62500000 | 0.09167633 |
| 50 training successes, independent content/sessions | 0.93866739 | 0.78147496 |

## Contribution ledger

| Input | Game | Training |
|---|---:|---:|
| Raw observations | 10 | 100 |
| Qualified independent units | 10 | 100 |
| Distinct sessions | n/a | 100 |
| Distinct content identities | n/a | 100 |
| Effective weight | 7.03555197 | 42.91362066 |
| Weighted signal numerator | 0.00000000 | 42.91362066 |
| Source-only confidence | 0.53009331 | 0.87733478 |
| Shapley confidence attribution | 0.27275917 | 0.62000064 |

The estimate calculation is:

```text
prior numerator       =  1.50000000
game numerator        =  0.00000000
training numerator    = 42.91362066
final numerator       = 44.41362066

prior denominator     =  3.00000000
game weight           =  7.03555197
training weight       = 42.91362066
final denominator     = 52.94917263

estimate              = 44.41362066 / 52.94917263
                      = 0.83879726
```

Confidence is not an estimate input. It is independently computed from total
effective weight and qualified independence. The Shapley values above are an
audit attribution of that nonlinear result; they are not production inputs.

## Adjustments and caps

Each game failure has raw reliability:

```text
mapping weight 1.0 × confidence 0.9 × major severity 0.8
× primary-role factor 1.0 = 0.72
```

Each training success has raw reliability:

```text
base 0.8 × recognition 0.85 × intermediate difficulty 0.775
× exactness 1.0 × solved outcome 1.0 × engagement 0.83333333
÷ (1 + retry 0.0 + hint 0.0) = 0.43916667
```

Representative game and training recency factors are approximately
`0.97715999` and `0.97716023`, respectively. The configured caps are:

| Cap | Value | Baseline applied scale |
|---|---:|---:|
| Per game | 1.5 | 1.0 |
| Per training session | 1.25 | 1.0 |
| Per training content identity | 1.0 | 1.0 |

Every baseline observation has a distinct game, session, and content identity,
so no correlation cap activates. In the identical-content counterfactual, the
content cap reduces all 50 observations to a combined effective weight of 1.0;
that produces estimate `0.62500000` and confidence `0.09167633`.

## Determinism and provenance

The executable independently reconstructs every aggregation input and requires
the resulting estimate and confidence to match production within `1e-12`. Every
counterfactual also requires the complete snapshot to remain object-equivalent
after both source inputs are reversed.

- Model: `player-model/1.1`
- Taxonomy: `skill-taxonomy/1.0`
- Mapping: `skill-mapping/1.0`
- Training policy: `training-evidence-policy/1.0`
- Policy fingerprint: `version=training-evidence-policy/1.0;base=0.80000000000000004;recognition=0.84999999999999998;calculation=1;execution=0.90000000000000002;accepted=0.84999999999999998;retry=0.20000000000000001;hint=0.29999999999999999;abandoned=0.29999999999999999`

## Root cause

Classification: **INCONCLUSIVE — REQUIRES HUMAN DATA**

No implementation defect or unintended aggregation interaction was found. The
observed number is the expected mathematical behavior of the current policy:
`42.91362066` positive training weight competes with `7.03555197` negative game
weight. The synthetic validation deliberately supplies ten times as many diverse,
independent training observations as game observations.

That does not prove training evidence is too influential. It shows that the
current policy treats both sources as evidence for one fused latent skill while
correctly leaving transfer `Unknown`. Whether that is the right semantic meaning
requires paired human judgments and real player data.

## Production change

None. The implementation and all weighting constants remain unchanged.

The following are calibration candidates only: source-specific performance
estimates, cross-source balance caps, capability-specific latent estimates, and
explicit transfer semantics.

## Remaining question

What relationship between controlled recognition performance and over-the-board
Threat Recognition should PM1.1 represent?
