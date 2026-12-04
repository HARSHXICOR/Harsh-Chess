package com.chesscoach.android.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.chesscoach.android.core.ChessPosition
import com.chesscoach.android.core.LegalMove

private val LightSquare = Color(0xFFEEDDBB)
private val DarkSquare = Color(0xFFB0835A)
private val SelectedTint = Color(0x9969A84F)
private val LastMoveTint = Color(0x66F2D04A)
private val HintDot = Color(0x5520331A)

/**
 * Tap-to-move board. Tap a piece to see its legal moves, tap a highlighted square to
 * play. Every square is a labelled button for TalkBack ("e4, white knight").
 * The board never judges moves: legality comes from [ChessPosition], scoring from the core.
 */
@Composable
fun ChessBoard(
    position: ChessPosition,
    whiteAtBottom: Boolean,
    selected: String?,
    lastMove: Pair<String, String>?,
    enabled: Boolean,
    onSquareTap: (String) -> Unit,
    modifier: Modifier = Modifier,
    markedSquares: Set<String> = emptySet()
) {
    val targets = selected?.let { square -> position.movesFrom(square).map { it.to }.toSet() }.orEmpty()
    val checkedKing = if (position.inCheck) position.kingSquare(position.whiteToMove) else null
    BoxWithConstraints(
        modifier
            .widthIn(max = 520.dp)
            .fillMaxWidth()
            .aspectRatio(1f)
            .clip(RoundedCornerShape(6.dp))
            .border(1.dp, Color(0xFF5B4632), RoundedCornerShape(6.dp))
    ) {
        val squareSize = maxWidth / 8
        Column(Modifier.fillMaxSize()) {
            for (row in 0 until 8) {
                Row(Modifier.weight(1f)) {
                    for (column in 0 until 8) {
                        val file = if (whiteAtBottom) column else 7 - column
                        val rank = if (whiteAtBottom) 8 - row else row + 1
                        val square = "${'a' + file}$rank"
                        Square(
                            square = square,
                            piece = position.pieceAt(square),
                            light = (file + rank) % 2 == 0, // a1 is dark
                            size = squareSize,
                            isSelected = square == selected,
                            isTarget = square in targets,
                            isLastMove = lastMove != null && (square == lastMove.first || square == lastMove.second),
                            isChecked = square == checkedKing,
                            isMarked = square in markedSquares,
                            fileLabel = if (row == 7) ('a' + file).toString() else null,
                            rankLabel = if (column == 0) rank.toString() else null,
                            enabled = enabled,
                            onTap = { onSquareTap(square) },
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun Square(
    square: String, piece: Char, light: Boolean, size: Dp, isSelected: Boolean, isTarget: Boolean,
    isLastMove: Boolean, isChecked: Boolean, isMarked: Boolean, fileLabel: String?, rankLabel: String?,
    enabled: Boolean, onTap: () -> Unit, modifier: Modifier
) {
    val base = if (light) LightSquare else DarkSquare
    val labelColor = if (light) DarkSquare else LightSquare
    val density = LocalDensity.current
    // Sizes come from the square, not the font scale, so large text never breaks the board.
    val pieceSize = with(density) { (size * 0.8f).toSp() }
    val labelSize = with(density) { (size * 0.2f).toSp() }
    val state = buildList {
        if (isSelected) add("selected")
        if (isTarget) add("legal move")
        if (isLastMove) add("last move")
        if (isChecked) add("in check")
        if (isMarked) add("solution")
    }.joinToString(", ")
    Box(
        modifier
            .fillMaxSize()
            .background(base)
            .then(if (isLastMove || isMarked) Modifier.background(LastMoveTint) else Modifier)
            .then(if (isSelected) Modifier.background(SelectedTint) else Modifier)
            .then(
                if (isChecked) Modifier.background(
                    Brush.radialGradient(listOf(Color(0xCCE53935), Color(0x00E53935)))
                ) else Modifier
            )
            .clickable(enabled = enabled, onClick = onTap)
            .semantics {
                role = Role.Button
                contentDescription = "$square, ${pieceName(piece)}"
                selected = isSelected
                if (state.isNotEmpty()) stateDescription = state
            },
        contentAlignment = Alignment.Center
    ) {
        if (piece != ' ') {
            val glyph = pieceGlyph(piece)
            val white = piece.isUpperCase()
            Text(glyph, style = TextStyle(fontSize = pieceSize, color = if (white) Color.White else Color(0xFF1E1E1E)))
            Text(glyph, style = TextStyle(fontSize = pieceSize, color = Color(0xFF1E1E1E), drawStyle = Stroke(width = 2.5f)))
        }
        if (isTarget) {
            if (piece == ' ') Box(Modifier.size(size * 0.3f).clip(CircleShape).background(HintDot))
            else Box(Modifier.fillMaxSize().padding(2.dp).border(size * 0.08f, HintDot, CircleShape))
        }
        if (rankLabel != null) Text(rankLabel, Modifier.align(Alignment.TopStart).padding(start = 2.dp),
            style = TextStyle(fontSize = labelSize, color = labelColor, fontWeight = FontWeight.Bold))
        if (fileLabel != null) Text(fileLabel, Modifier.align(Alignment.BottomEnd).padding(end = 2.dp),
            style = TextStyle(fontSize = labelSize, color = labelColor, fontWeight = FontWeight.Bold))
    }
}

/** Filled glyphs for both colours (white ones are outlined), with the text presentation selector. */
private fun pieceGlyph(piece: Char) = when (piece.lowercaseChar()) {
    'k' -> "♚"; 'q' -> "♛"; 'r' -> "♜"; 'b' -> "♝"; 'n' -> "♞"; else -> "♟"
} + "︎"

fun pieceName(piece: Char): String {
    if (piece == ' ') return "empty"
    val colour = if (piece.isUpperCase()) "white" else "black"
    val name = when (piece.lowercaseChar()) {
        'k' -> "king"; 'q' -> "queen"; 'r' -> "rook"; 'b' -> "bishop"; 'n' -> "knight"; else -> "pawn"
    }
    return "$colour $name"
}

/** Lets the player choose a promotion piece when a pawn reaches the last rank. */
@Composable
fun PromotionDialog(options: List<LegalMove>, onChoose: (LegalMove) -> Unit, onDismiss: () -> Unit) {
    val order = "qrbn"
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Promote to") },
        text = {
            Column {
                options.sortedBy { order.indexOf(it.promotion ?: 'q') }.forEach { move ->
                    TextButton(onClick = { onChoose(move) }, modifier = Modifier.fillMaxWidth()) {
                        Text(pieceName(move.promotion ?: 'q').removePrefix("black ").replaceFirstChar { it.uppercase() })
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

/**
 * Shared tap logic: first tap selects one of the mover's pieces, second tap plays a
 * legal move or reselects. Returns the moves matching the tap (several for promotion).
 */
fun resolveTap(position: ChessPosition, selected: String?, square: String): TapResult {
    val piece = position.pieceAt(square)
    val ownPiece = piece != ' ' && piece.isUpperCase() == position.whiteToMove
    if (selected == null) return if (ownPiece && position.movesFrom(square).isNotEmpty()) TapResult.Select(square) else TapResult.Clear
    if (square == selected) return TapResult.Clear
    val moves = position.movesFrom(selected).filter { it.to == square }
    return when {
        moves.isNotEmpty() -> TapResult.Move(moves)
        ownPiece && position.movesFrom(square).isNotEmpty() -> TapResult.Select(square)
        else -> TapResult.Clear
    }
}

sealed interface TapResult {
    data class Select(val square: String) : TapResult
    data class Move(val candidates: List<LegalMove>) : TapResult
    data object Clear : TapResult
}
