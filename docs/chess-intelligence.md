# Chess Intelligence correctness and threading contract

## Dependency boundary

```text
Move/Game analysis → ChessEngine
                         ├── MockEngine
                         └── StockfishEngine → UciClient → ProcessTransport → executable
```

No coaching, player-model, Android, or chess-rule code depends on Stockfish types or UCI strings. `ChessEngine` accepts a `Position` and structured `AnalysisLimits`; it emits structured `AnalysisResult` values.

## Result semantics

- Every request receives a monotonically increasing `request_id`.
- `analyze` returns immediately.
- Zero or more `Progress` results may precede exactly one `Completed`, `Cancelled`, or `Failed` result.
- Consumers must discard results whose request ID no longer matches their current position.
- UCI centipawn and mate scores retain side-to-move perspective at the engine boundary.
- `MoveAnalysis` converts exact centipawn scores to White's perspective before measuring mover loss.
- Mate and bounded scores are not silently flattened into arbitrary centipawn values.
- Principal variations and `bestmove` are checked against ChessCore legality before they become engine evidence.

Callbacks execute on engine-managed background threads. A callback must marshal into the platform UI dispatcher before mutating Compose or SwiftUI state. Callbacks should be short, non-throwing, and must not destroy the engine from inside the callback.

## Cancellation

`StockfishEngine` maintains one active analysis and one latest pending request. A newer request marks active work cancelled and supersedes older pending work. `UciClient` sends `stop`; if the process does not acknowledge it with `bestmove` within two seconds, the transport is closed and a terminal cancellation is returned.

`MockEngine` follows the same request-ID and terminal-result behavior, allowing analysis and coaching pipelines to be tested without Stockfish or a process.

## UCI responsibilities

The UCI layer exclusively owns:

- `uci`, `setoption`, `isready`, `position fen`, `go`, `stop`, and `quit`
- Parsing `id`, `info`, score bounds, depth, nodes, NPS, time, MultiPV, PV, and `bestmove`
- UCI initialization timeouts and stop acknowledgement

The process transport takes an explicit executable path and invokes it directly without a shell.

## Stockfish distribution gate

This repository contains an adapter but no Stockfish source or binary. Before a production/mobile binary is bundled, the project must document the selected Stockfish version, build flags, complete corresponding source delivery, notices, and the application's distribution model under GPLv3. This is a release/legal review gate, not a runtime concern for `ChessEngine` consumers.

## Automated verification

- UCI info, mate, bounds, MultiPV, go-command, handshake, progress, bestmove, and stop tests
- Mock asynchronous completion and cancellation tests
- Missing-executable failure test
- Full Stockfish-adapter test against a compiled fake UCI executable
- White and Black mover centipawn-loss tests
- Mate-score non-coercion test
- Existing ChessCore perft and rule suite remains a required dependency

## Open gates

- Exercise the adapter against the exact Stockfish build intended for Android
- Benchmark device-specific depth/time defaults; none are hard-coded in the core
- Add an Android coroutine/JNI lifecycle adapter that marshals callbacks safely
- Add game-level analysis orchestration and persistent analysis cache
- Expand mate-aware move evidence without collapsing it into centipawn thresholds
