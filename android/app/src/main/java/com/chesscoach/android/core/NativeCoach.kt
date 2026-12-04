package com.chesscoach.android.core

/** Thin transport only: chess facts come from the shared C++ core. */
object NativeCoach {
    init { System.loadLibrary("chesscoach") }
    external fun analyzePosition(fen: String): String
    external fun legalMoves(fen: String): String
    external fun computerMove(fen: String, depth: Int): String
    external fun validateMove(fen: String, uci: String): String
    external fun perft(fen: String, depth: Int): String
    external fun parsePgn(pgn: String): String
    external fun evaluateTrainingAttempt(content: String, playerId: String, clientId: String,
        startedAtMs: Long, completedAtMs: Long, hints: Int, movesCsv: String): String
}
