# Training content builder

`training_content_build` turns a readable authoring file into a canonical `TC1`
catalog and refuses to write it if any exercise fails a check.

```sh
cmake --build build/core --target training_content_build
build/core/training_content_build content/training/foundation-core.authoring.txt \
    content/training/foundation-core.tc1
```

`ctest` runs the same builder with `--check`, which fails when the shipped `.tc1`
no longer matches its authoring source.

## What it checks

- The FEN and every solution and acceptable move are legal (ChessCore validation).
- Every legal first move is scored by a material-and-mate search
  (`verify-depth` plies plus a capture-only quiescence search).
- The solution is the best move found, and every move scoring as well as it is
  listed as acceptable. `accept: auto` fills the list from the search.
  `tolerance: N` treats moves within N centipawns as equal.
- In a `calculate-sequence` exercise, every scripted opponent reply is that
  side's best defence, so the line the app plays for the opponent is not a
  straw man.
- `positional: yes` is for exercises a material search cannot judge (for
  example development). Only legality and "the solution does not lose
  material" are enforced, and the author owns the acceptable list.

The search is a safety net, not a chess review. Coach review of the wording
and the positional choices is still required before production use.

## Exercise text

The instruction, the reason it matters, the hints and the explanation are stored
in the record's metadata (`instruction`, `why`, `hint.1`…, `explanation`), so the
app shows text that belongs to that exact exercise. Because metadata is part of
the content ID, editing text produces a new content ID, and results already
recorded keep the snapshot the player actually saw.
