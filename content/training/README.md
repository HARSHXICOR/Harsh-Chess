# Training content

Catalog files contain one canonical `TC1` record per line. The shared C++ content
validator checks every FEN, acceptable response, and solution line through
ChessCore before a catalog can be used.

`foundation-starter.tc1` is a deliberately small format/vertical-slice catalog
with one legal authored interaction for each Player Model 1.0 skill. It proves
the offline content path; it is not a complete curriculum. Production content
must be chess-reviewed, source-attributed, versioned, and expanded independently
of Training Engine code.

`foundation-core.tc1` is the set the Android app trains from: 16 exercises, two
per skill, built from `foundation-core.authoring.txt` by
`tools/training_content/build_catalog.cpp`. Each exercise carries its own
instruction, reasons, hints and explanation in metadata. Every position is
checked by ChessCore and a material/mate search before the catalog is written,
and `ctest` fails if the catalog drifts from its source. The set still needs a
chess coach's review of its wording and of the two positional (development)
exercises before it is used beyond calibration pilots.

`foundation-starter.tc1` is no longer shown in the app. It stays here because
evidence already exported from it refers to its content IDs.
