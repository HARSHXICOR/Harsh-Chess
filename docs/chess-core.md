# ChessCore correctness contract

## Implemented rule surface

- Strict six-field FEN parsing and canonical serialization
- Legal moves filtered against self-check
- Castling rights, occupied paths, attacked transit squares, and required rooks
- En passant, including pinned-pawn illegality
- All four promotion choices
- Checkmate and stalemate
- Fifty-move counter and capture reset
- Threefold repetition using board, active color, castling rights, and only legally available en-passant rights
- Insufficient material for king-only, single-minor, and same-color-bishop dead positions
- SAN generation/parsing with capture, disambiguation, castling, promotion, check, and mate
- Mainline PGN tags and movetext, with comments, NAGs, and side variations ignored safely
- Game snapshots: initial position, move/SAN list, every resulting position, optional clocks, result, and metadata

## Automated reference checks

| Position | Depths | Exact nodes |
|---|---:|---:|
| Initial position | 1–4 | 20, 400, 8,902, 197,281 |
| Kiwipete | 1–3 | 48, 2,039, 97,862 |
| Perft endgame position | 1–3 | 14, 191, 2,812 |

Regression tests also cover castling through check, missing castling rooks, legal and pinned en passant, underpromotion, mate, stalemate, fifty-move draw, repetition, SAN, PGN, custom-FEN black-to-move PGN, and the C ABI.

## Release gates still open

- Add larger public perft corpus and deeper CI runs
- Property/fuzz tests for malformed FEN, SAN, and PGN
- Decide claimable-versus-automatic draw API semantics (threefold/50 versus fivefold/75)
- Add Chess960 only if product scope requires it

Stockfish integration begins behind a `ChessEngine` interface only after these gates are accepted. Stockfish source/binaries are not included in this repository yet.
