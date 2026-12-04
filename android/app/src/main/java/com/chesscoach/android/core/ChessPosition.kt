package com.chesscoach.android.core

import org.json.JSONObject

/** Game status codes as reported by the C++ core (`chess_coach::GameStatus`). */
enum class GameStatus { Ongoing, Checkmate, Stalemate, DrawFiftyMove, DrawThreefold, DrawInsufficientMaterial;
    companion object { fun of(code: Int) = entries.getOrElse(code) { Ongoing } }
}

data class LegalMove(val uci: String, val san: String) {
    val from: String get() = uci.substring(0, 2)
    val to: String get() = uci.substring(2, 4)
    val promotion: Char? get() = uci.getOrNull(4)
}

/** A position plus every legal move in it. All chess facts come from the core. */
data class ChessPosition(
    val fen: String,
    val whiteToMove: Boolean,
    val inCheck: Boolean,
    val status: GameStatus,
    val moves: List<LegalMove>
) {
    val board: List<List<Char>> by lazy { decodeBoard(fen) }

    fun movesFrom(square: String) = moves.filter { it.from == square }
    fun pieceAt(square: String): Char {
        val file = square[0] - 'a'
        val rank = square[1].digitToInt()
        return board[8 - rank][file]
    }
    fun kingSquare(white: Boolean): String? {
        val king = if (white) 'K' else 'k'
        board.forEachIndexed { row, rank -> rank.forEachIndexed { file, piece ->
            if (piece == king) return "${'a' + file}${8 - row}"
        } }
        return null
    }

    companion object {
        fun load(fen: String): ChessPosition {
            val json = JSONObject(NativeCoach.legalMoves(fen))
            require(json.optBoolean("ok")) { json.optString("error", "invalid position") }
            val array = json.getJSONArray("moves")
            val moves = (0 until array.length()).map { index ->
                val move = array.getJSONObject(index)
                LegalMove(move.getString("uci"), move.getString("san"))
            }
            return ChessPosition(fen, json.getString("sideToMove") == "w", json.getBoolean("inCheck"),
                GameStatus.of(json.getInt("status")), moves)
        }
    }
}

/** Result of playing one move through the core. */
data class PlayedMove(val uci: String, val san: String, val fenAfter: String, val status: GameStatus)

fun playMove(fen: String, uci: String): PlayedMove? {
    val json = JSONObject(NativeCoach.validateMove(fen, uci))
    if (!json.optBoolean("ok")) return null
    return PlayedMove(uci, json.getString("san"), json.getString("fen"), GameStatus.of(json.getInt("status")))
}

fun computerReply(fen: String, depth: Int): PlayedMove? {
    val json = JSONObject(NativeCoach.computerMove(fen, depth))
    if (!json.optBoolean("ok")) return null
    return PlayedMove(json.getString("uci"), json.getString("san"), json.getString("fen"), GameStatus.of(json.getInt("status")))
}

fun decodeBoard(fen: String): List<List<Char>> = fen.substringBefore(' ').split('/').map { rank ->
    buildList { rank.forEach { c -> if (c.isDigit()) repeat(c.digitToInt()) { add(' ') } else add(c) } }
}

fun whiteToMove(fen: String) = fen.split(' ').getOrNull(1) != "b"
