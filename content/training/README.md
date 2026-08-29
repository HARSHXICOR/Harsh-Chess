# Training content

Catalog files contain one canonical `TC1` record per line. The shared C++ content
validator checks every FEN, acceptable response, and solution line through
ChessCore before a catalog can be used.

`foundation-starter.tc1` is a deliberately small format/vertical-slice catalog
with one legal authored interaction for each Player Model 1.0 skill. It proves
the offline content path; it is not a complete curriculum. Production content
must be chess-reviewed, source-attributed, versioned, and expanded independently
of Training Engine code.
