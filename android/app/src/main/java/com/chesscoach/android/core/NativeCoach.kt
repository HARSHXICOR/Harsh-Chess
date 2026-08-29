package com.chesscoach.android.core

/** Thin transport only: all chess/coaching decisions come from the C++ core. */
object NativeCoach {
    init { System.loadLibrary("chesscoach") }
    external fun analyzePosition(fen: String): String
    external fun validateMove(fen: String, uci: String): String
    external fun perft(fen: String, depth: Int): String
    external fun parsePgn(pgn: String): String
    external fun demoTrainingPlan(minutes: Int): String
}
