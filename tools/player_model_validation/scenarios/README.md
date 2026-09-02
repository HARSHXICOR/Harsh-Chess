# Scenario definitions

The executable currently owns four fixed deterministic scenarios:

- `skill_mapping`: hanging-piece evidence challenges Threat Recognition but not King Safety
- `training_game_separation`: 100 diverse training successes versus 10 independent game failures
- `repetition_resistance`: 50 repetitions of one content identity versus 50 distinct identities
- `difficulty_sensitivity`: success across increasing difficulty versus failures at higher difficulty

Scenario thresholds are alarms for qualitative behavior. They are versioned in
the harness source and must not be changed merely to make a report green.
