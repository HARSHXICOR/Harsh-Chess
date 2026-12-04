package com.chesscoach.android.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ElevatedCard
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.layout.padding
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.chesscoach.android.core.ChessPosition
import com.chesscoach.android.core.GameStatus
import com.chesscoach.android.core.LegalMove
import com.chesscoach.android.core.PlayedMove
import com.chesscoach.android.core.computerReply
import com.chesscoach.android.core.playMove
import com.chesscoach.android.training.TrainingRepository
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.time.LocalDate
import java.time.format.DateTimeFormatter

private const val START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

enum class ComputerLevel(val label: String, val depth: Int) { Easy("Easy", 1), Normal("Normal", 2), Hard("Hard", 3) }

class PlayViewModel(private val repository: TrainingRepository) : ViewModel() {
    var playerWhite by mutableStateOf(true); private set
    var level by mutableStateOf(ComputerLevel.Normal); private set
    var position by mutableStateOf(ChessPosition.load(START_FEN)); private set
    var history by mutableStateOf(listOf<PlayedMove>()); private set
    var selected by mutableStateOf<String?>(null); private set
    var promotionChoices by mutableStateOf<List<LegalMove>?>(null); private set
    var thinking by mutableStateOf(false); private set
    var result by mutableStateOf<String?>(null); private set
    var resultText by mutableStateOf<String?>(null); private set
    var savedAtPly by mutableStateOf(-1); private set
    var gameId by mutableStateOf(newGameId()); private set
    private var generation = 0

    val playersTurn: Boolean get() = result == null && !thinking && position.whiteToMove == playerWhite

    fun newGame(white: Boolean = playerWhite, newLevel: ComputerLevel = level) {
        generation++
        playerWhite = white; level = newLevel
        position = ChessPosition.load(START_FEN)
        history = emptyList(); selected = null; promotionChoices = null; thinking = false
        result = null; resultText = null; savedAtPly = -1; gameId = newGameId()
        if (!white) computerMove()
    }

    fun tap(square: String) {
        if (!playersTurn) return
        when (val tap = resolveTap(position, selected, square)) {
            is TapResult.Select -> selected = tap.square
            TapResult.Clear -> selected = null
            is TapResult.Move -> {
                selected = null
                if (tap.candidates.size > 1) promotionChoices = tap.candidates else play(tap.candidates.single())
            }
        }
    }

    fun choosePromotion(move: LegalMove?) {
        promotionChoices = null
        if (move != null) play(move)
    }

    private fun play(move: LegalMove) {
        val played = playMove(position.fen, move.uci) ?: return
        record(played)
        if (result == null) computerMove()
    }

    private fun record(played: PlayedMove) {
        history = history + played
        position = ChessPosition.load(played.fenAfter)
        val moverWhite = history.size % 2 == 1
        when (played.status) {
            GameStatus.Ongoing -> {}
            GameStatus.Checkmate -> finish(if (moverWhite) "1-0" else "0-1",
                if (moverWhite == playerWhite) "Checkmate. You win!" else "Checkmate. The computer wins.")
            GameStatus.Stalemate -> finish("1/2-1/2", "Stalemate. Draw.")
            GameStatus.DrawFiftyMove -> finish("1/2-1/2", "Draw by the fifty-move rule.")
            GameStatus.DrawThreefold -> finish("1/2-1/2", "Draw by repetition.")
            GameStatus.DrawInsufficientMaterial -> finish("1/2-1/2", "Draw: neither side can mate.")
        }
    }

    private fun finish(score: String, text: String) { result = score; resultText = text }

    private fun computerMove() {
        thinking = true
        val fen = position.fen
        val depth = level.depth
        val started = generation
        viewModelScope.launch {
            val reply = withContext(Dispatchers.Default) { computerReply(fen, depth) }
            if (started != generation) return@launch // a new game started meanwhile
            thinking = false
            if (reply != null) record(reply)
        }
    }

    fun resign() {
        if (result != null || history.isEmpty()) return
        finish(if (playerWhite) "0-1" else "1-0", "You resigned.")
    }

    /** Saves (or re-saves) this game. One game is stored once, however often it is saved. */
    fun save() {
        repository.saveGame(gameId, pgn())
        savedAtPly = history.size
    }

    fun pgn(): String {
        val me = repository.playerId
        val computer = "Chess Coach Computer (${level.label})"
        val score = result ?: "*"
        val date = LocalDate.now().format(DateTimeFormatter.ofPattern("yyyy.MM.dd"))
        return buildString {
            append("[Event \"Chess Coach Computer Game\"]\n")
            append("[Date \"$date\"]\n")
            append("[White \"${if (playerWhite) me else computer}\"]\n")
            append("[Black \"${if (playerWhite) computer else me}\"]\n")
            append("[Result \"$score\"]\n\n")
            append(formatLine(START_FEN, history.map { it.san }))
            append(" $score")
        }
    }

    private fun newGameId() = java.util.UUID.randomUUID().toString()
}

@Composable
fun PlayScreen(model: PlayViewModel) {
    val status = when {
        model.resultText != null -> model.resultText!!
        model.thinking -> "Computer is thinking…"
        model.position.inCheck -> "Check! Your move."
        model.playersTurn -> "Your move."
        else -> ""
    }
    Column(
        verticalArrangement = Arrangement.spacedBy(12.dp),
        modifier = Modifier.verticalScroll(rememberScrollState())
    ) {
        Text("Play the computer", style = MaterialTheme.typography.headlineSmall, modifier = Modifier.semantics { heading() })
        ElevatedCard(Modifier.fillMaxWidth()) {
            Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("Next game", style = MaterialTheme.typography.labelLarge)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(selected = model.playerWhite, onClick = { model.newGame(white = true) },
                        label = { Text("Play White") })
                    FilterChip(selected = !model.playerWhite, onClick = { model.newGame(white = false) },
                        label = { Text("Play Black") })
                }
                SingleChoiceSegmentedButtonRow(Modifier.fillMaxWidth()) {
                    ComputerLevel.entries.forEachIndexed { i, level ->
                        SegmentedButton(
                            selected = model.level == level,
                            onClick = { model.newGame(newLevel = level) },
                            shape = SegmentedButtonDefaults.itemShape(i, ComputerLevel.entries.size)
                        ) { Text(level.label) }
                    }
                }
                Text("Changing side or level starts a new game.", style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
        Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
            ChessBoard(
                position = model.position,
                whiteAtBottom = model.playerWhite,
                selected = model.selected,
                lastMove = model.history.lastOrNull()?.let { it.uci.substring(0, 2) to it.uci.substring(2, 4) },
                enabled = model.playersTurn,
                onSquareTap = model::tap
            )
        }
        Text(status, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold,
            modifier = Modifier.semantics { liveRegion = LiveRegionMode.Polite })
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            val saved = model.savedAtPly == model.history.size
            Button(onClick = model::save, enabled = model.history.isNotEmpty() && !saved,
                modifier = Modifier.heightIn(min = 48.dp)) {
                Text(if (saved) "Saved" else if (model.savedAtPly >= 0) "Update save" else "Save game")
            }
            OutlinedButton(onClick = { model.newGame() }, modifier = Modifier.heightIn(min = 48.dp)) { Text("New game") }
            TextButton(onClick = model::resign, enabled = model.result == null && model.history.isNotEmpty(),
                modifier = Modifier.heightIn(min = 48.dp)) { Text("Resign") }
        }
        if (model.history.isNotEmpty()) Text(formatLine(START_FEN, model.history.map { it.san }),
            style = MaterialTheme.typography.bodyMedium)
        Text("Saved games are exported from the Data tab and analysed on desktop. Saving again updates the same game.",
            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
    model.promotionChoices?.let { options ->
        PromotionDialog(options, onChoose = { model.choosePromotion(it) }, onDismiss = { model.choosePromotion(null) })
    }
}
