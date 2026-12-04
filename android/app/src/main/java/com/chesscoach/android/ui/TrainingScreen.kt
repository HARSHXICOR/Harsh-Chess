package com.chesscoach.android.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material3.AssistChip
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ElevatedCard
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.chesscoach.android.core.ChessPosition
import com.chesscoach.android.core.GameStatus
import com.chesscoach.android.core.LegalMove
import com.chesscoach.android.core.NativeCoach
import com.chesscoach.android.core.PlayedMove
import com.chesscoach.android.core.computerReply
import com.chesscoach.android.core.playMove
import com.chesscoach.android.training.ExerciseStatus
import com.chesscoach.android.training.MobileExercise
import com.chesscoach.android.training.TaskType
import com.chesscoach.android.training.TrainingRepository
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONObject

sealed interface TrainingPhase {
    data object Solving : TrainingPhase
    data object ReadyToCheck : TrainingPhase
    data class Finished(val solved: Boolean) : TrainingPhase
}

class TrainingViewModel(
    private val repository: TrainingRepository,
    val exercises: List<MobileExercise>
) : ViewModel() {
    var index by mutableStateOf(0); private set
    var position by mutableStateOf(ChessPosition.load(exercises.first().fen)); private set
    var line by mutableStateOf(listOf<PlayedMove>()); private set
    var selected by mutableStateOf<String?>(null); private set
    var hintsShown by mutableStateOf(0); private set
    var phase by mutableStateOf<TrainingPhase>(TrainingPhase.Solving); private set
    var promotionChoices by mutableStateOf<List<LegalMove>?>(null); private set
    var busy by mutableStateOf(false); private set
    var showSolution by mutableStateOf(false); private set
    var error by mutableStateOf<String?>(null); private set
    var statuses by mutableStateOf(repository.exerciseStatus()); private set
    private var startedAt = System.currentTimeMillis()
    private var generation = 0 // bumps when the board is reset, so late replies are dropped

    val exercise: MobileExercise get() = exercises[index]
    val playerIsWhite: Boolean get() = com.chesscoach.android.core.whiteToMove(exercise.fen)
    private val playerMovesMade: Int get() = (line.size + 1) / 2

    /** The solution played out, for display after an attempt is recorded. */
    val solutionLine: List<PlayedMove> get() {
        var fen = exercise.fen
        return exercise.solution.mapNotNull { uci -> playMove(fen, uci)?.also { fen = it.fenAfter } }
    }

    fun open(next: Int) {
        generation++
        index = next
        position = ChessPosition.load(exercise.fen)
        line = emptyList(); selected = null; hintsShown = 0; promotionChoices = null
        phase = TrainingPhase.Solving; showSolution = false; error = null
        startedAt = System.currentTimeMillis()
    }

    fun openNext() {
        val order = (1..exercises.size).map { (index + it) % exercises.size }
        open(order.firstOrNull { statuses[exercises[it].contentId]?.solved != true } ?: order.first())
    }

    fun tap(square: String) {
        if (phase != TrainingPhase.Solving || busy) return
        when (val result = resolveTap(position, selected, square)) {
            is TapResult.Select -> selected = result.square
            TapResult.Clear -> selected = null
            is TapResult.Move -> {
                selected = null
                if (result.candidates.size > 1) promotionChoices = result.candidates else play(result.candidates.single())
            }
        }
    }

    fun choosePromotion(move: LegalMove?) {
        promotionChoices = null
        if (move != null) play(move)
    }

    private fun play(move: LegalMove) {
        val played = playMove(position.fen, move.uci) ?: return
        line = line + played
        position = ChessPosition.load(played.fenAfter)
        if (playerMovesMade >= exercise.playerMoveCount || played.status != GameStatus.Ongoing) {
            phase = TrainingPhase.ReadyToCheck
            return
        }
        // Calculation line: the defender replies. Follow the authored line while the
        // player does; after a deviation, answer with the computer so nothing is revealed.
        busy = true
        val started = generation
        viewModelScope.launch {
            val followsSolution = line.map { it.uci } == exercise.solution.take(line.size)
            val reply = withContext(Dispatchers.Default) {
                val scripted = exercise.solution.getOrNull(line.size)
                if (followsSolution && scripted != null) playMove(position.fen, scripted) else computerReply(position.fen, 2)
            }
            if (started != generation) return@launch
            busy = false
            if (reply == null) { phase = TrainingPhase.ReadyToCheck; return@launch }
            line = line + reply
            position = ChessPosition.load(reply.fenAfter)
            if (reply.status != GameStatus.Ongoing) phase = TrainingPhase.ReadyToCheck
        }
    }

    fun undo() {
        if (phase is TrainingPhase.Finished || busy) return
        position = ChessPosition.load(exercise.fen)
        line = emptyList(); selected = null; phase = TrainingPhase.Solving
    }

    fun revealHint() { if (phase !is TrainingPhase.Finished && hintsShown < exercise.hints.size) hintsShown++ }

    fun toggleSolution() { showSolution = !showSolution }

    /** Sends the whole attempt to the core for judging and stores the evidence it returns. */
    fun check() {
        if (phase != TrainingPhase.ReadyToCheck || busy) return
        busy = true
        val exercise = exercise
        val moves = line.joinToString(",") { it.uci }
        val hints = hintsShown
        viewModelScope.launch {
            val outcome = withContext(Dispatchers.Default) {
                runCatching {
                    val response = NativeCoach.evaluateTrainingAttempt(exercise.record, repository.playerId,
                        repository.clientId, startedAt, System.currentTimeMillis(), hints, moves)
                    val json = JSONObject(response)
                    require(json.optBoolean("ok")) { json.optString("error", "evaluation failed") }
                    repository.save(response, exercise)
                    json.getBoolean("solved")
                }
            }
            busy = false
            outcome.onSuccess { solved ->
                phase = TrainingPhase.Finished(solved)
                statuses = repository.exerciseStatus()
            }.onFailure { error = "Could not save this attempt: ${it.message}" }
        }
    }

    fun refreshStatuses() { statuses = repository.exerciseStatus() }
}

@Composable
fun TrainingScreen(model: TrainingViewModel) {
    val exercise = model.exercise
    val solvedCount = model.exercises.count { model.statuses[it.contentId]?.solved == true }
    val phase = model.phase
    val finished = phase as? TrainingPhase.Finished
    val solution = if (finished != null && model.showSolution) model.solutionLine else null
    val boardPosition = solution?.lastOrNull()?.let { ChessPosition.load(it.fenAfter) } ?: model.position
    val lastMove = (solution?.lastOrNull() ?: model.line.lastOrNull())?.let { it.uci.substring(0, 2) to it.uci.substring(2, 4) }

    LazyColumn(
        verticalArrangement = Arrangement.spacedBy(12.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        item {
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("Foundation training", style = MaterialTheme.typography.headlineSmall,
                    modifier = Modifier.semantics { heading() })
                Text("$solvedCount of ${model.exercises.size} solved · exercise ${model.index + 1}",
                    style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                LinearProgressIndicator(progress = { solvedCount.toFloat() / model.exercises.size },
                    modifier = Modifier.fillMaxWidth())
            }
        }
        item { ExerciseCard(exercise, model.playerIsWhite) }
        item {
            Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
                ChessBoard(
                    position = boardPosition,
                    whiteAtBottom = model.playerIsWhite,
                    selected = model.selected,
                    lastMove = lastMove,
                    enabled = phase == TrainingPhase.Solving && !model.busy,
                    onSquareTap = model::tap
                )
            }
        }
        item {
            MoveLine(model.line, exercise.fen, if (model.busy && finished == null) "Opponent is replying…" else null)
        }
        item {
            Controls(model, phase)
        }
        if (model.hintsShown > 0) item { Hints(exercise.hints.take(model.hintsShown)) }
        model.error?.let { message -> item { Text(message, color = MaterialTheme.colorScheme.error) } }
        if (finished != null) item { ResultCard(finished.solved, exercise, model) }
        item {
            Text("All exercises", style = MaterialTheme.typography.titleMedium,
                modifier = Modifier.padding(top = 8.dp).semantics { heading() })
        }
        itemsIndexed(model.exercises, key = { _, item -> item.contentId }) { i, item ->
            ExerciseRow(item, model.statuses[item.contentId], current = i == model.index) { model.open(i) }
            HorizontalDivider()
        }
    }
    model.promotionChoices?.let { options ->
        PromotionDialog(options, onChoose = { model.choosePromotion(it) }, onDismiss = { model.choosePromotion(null) })
    }
}

@Composable
private fun ExerciseCard(exercise: MobileExercise, playerIsWhite: Boolean) {
    ElevatedCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                AssistChip(onClick = {}, label = { Text(exercise.skill) }, enabled = false)
                AssistChip(onClick = {}, label = { Text(exercise.difficulty) }, enabled = false)
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Surface(shape = CircleShape, color = if (playerIsWhite) Color.White else Color(0xFF1E1E1E),
                    border = androidx.compose.foundation.BorderStroke(1.dp, Color.Gray), modifier = Modifier.size(14.dp)) {}
                Spacer(Modifier.width(8.dp))
                Text("${exercise.task.label} · ${if (playerIsWhite) "White" else "Black"} to move",
                    style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
            }
            Text(exercise.instruction, style = MaterialTheme.typography.bodyLarge)
            if (exercise.why.isNotBlank()) Text(exercise.why, style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant)
            if (exercise.task == TaskType.CalculateSequence) Text(
                "Play ${exercise.playerMoveCount} moves. The app answers for your opponent between them.",
                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.primary)
        }
    }
}

@Composable
private fun MoveLine(line: List<PlayedMove>, startFen: String, status: String?) {
    val text = if (line.isEmpty()) "Tap a piece to see its moves, then tap where it should go."
    else formatLine(startFen, line.map { it.san })
    Column(Modifier.semantics { liveRegion = LiveRegionMode.Polite }) {
        Text(text, style = if (line.isEmpty()) MaterialTheme.typography.bodyMedium else MaterialTheme.typography.titleMedium,
            color = if (line.isEmpty()) MaterialTheme.colorScheme.onSurfaceVariant else MaterialTheme.colorScheme.onSurface)
        if (status != null) Text(status, style = MaterialTheme.typography.bodySmall)
    }
}

@Composable
private fun Controls(model: TrainingViewModel, phase: TrainingPhase) {
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
        when (phase) {
            TrainingPhase.Solving, TrainingPhase.ReadyToCheck -> {
                Button(onClick = model::check, enabled = phase == TrainingPhase.ReadyToCheck && !model.busy,
                    modifier = Modifier.heightIn(min = 48.dp)) { Text("Check answer") }
                OutlinedButton(onClick = model::undo, enabled = model.line.isNotEmpty() && !model.busy,
                    modifier = Modifier.heightIn(min = 48.dp)) { Text("Undo") }
                val remaining = model.exercise.hints.size - model.hintsShown
                TextButton(onClick = model::revealHint, enabled = remaining > 0,
                    modifier = Modifier.heightIn(min = 48.dp)) {
                    Text(if (remaining > 0) "Hint (${model.hintsShown + 1}/${model.exercise.hints.size})" else "No more hints")
                }
            }
            is TrainingPhase.Finished -> {
                Button(onClick = model::openNext, modifier = Modifier.heightIn(min = 48.dp)) {
                    Icon(Icons.Filled.PlayArrow, contentDescription = null)
                    Spacer(Modifier.width(6.dp))
                    Text("Next exercise")
                }
                OutlinedButton(onClick = model::toggleSolution, modifier = Modifier.heightIn(min = 48.dp)) {
                    Text(if (model.showSolution) "Show my move" else "Show solution")
                }
            }
        }
    }
}

@Composable
private fun Hints(hints: List<String>) {
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.secondaryContainer),
        modifier = Modifier.fillMaxWidth().semantics { liveRegion = LiveRegionMode.Polite }) {
        Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Icon(Icons.Filled.Info, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(6.dp))
                Text("Hints", fontWeight = FontWeight.Bold)
            }
            hints.forEachIndexed { i, hint -> Text("${i + 1}. $hint") }
        }
    }
}

@Composable
private fun ResultCard(solved: Boolean, exercise: MobileExercise, model: TrainingViewModel) {
    val container = if (solved) Color(0xFFDFF3E3) else Color(0xFFFDE7E4)
    val accent = if (solved) Color(0xFF1B6E33) else Color(0xFFA6302A)
    Card(colors = CardDefaults.cardColors(containerColor = container, contentColor = Color(0xFF1E1E1E)),
        modifier = Modifier.fillMaxWidth().semantics { liveRegion = LiveRegionMode.Assertive }) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(if (solved) "Correct" else "Not this time", style = MaterialTheme.typography.titleLarge,
                color = accent, fontWeight = FontWeight.Bold)
            if (!solved) Text("Solution: ${formatLine(exercise.fen, model.solutionLine.map { it.san })}",
                fontWeight = FontWeight.SemiBold)
            Text(exercise.explanation)
            if (!solved) Text("Your attempt was saved as it was played, so your training record stays honest.",
                style = MaterialTheme.typography.bodySmall)
        }
    }
}

@Composable
private fun ExerciseRow(item: MobileExercise, status: ExerciseStatus?, current: Boolean, onOpen: () -> Unit) {
    val label = when {
        status?.solved == true -> "Solved"
        status != null -> "Tried ${status.attempts}×"
        else -> "New"
    }
    ListItem(
        headlineContent = { Text(item.skill, fontWeight = if (current) FontWeight.Bold else FontWeight.Normal) },
        supportingContent = { Text("${item.task.label} · ${item.difficulty}") },
        trailingContent = {
            if (status?.solved == true) Icon(Icons.Filled.CheckCircle, contentDescription = "Solved",
                tint = Color(0xFF2E7D32))
            else Text(label, style = MaterialTheme.typography.labelMedium)
        },
        colors = if (current) ListItemDefaults.colors(containerColor = MaterialTheme.colorScheme.surfaceVariant)
            else ListItemDefaults.colors(),
        modifier = Modifier.clickable(onClickLabel = "Open exercise", onClick = onOpen).heightIn(min = 56.dp)
    )
}

/** "1. Qd8+ Rxd8 2. Rxd8#" (or "1... Qh4#" when Black moves first). */
fun formatLine(startFen: String, sans: List<String>): String {
    val fields = startFen.split(' ')
    var number = fields.getOrNull(5)?.toIntOrNull() ?: 1
    var white = fields.getOrNull(1) != "b"
    val out = StringBuilder()
    sans.forEachIndexed { i, san ->
        if (white) out.append("$number. ") else if (i == 0) out.append("$number... ")
        out.append(san).append(' ')
        if (!white) number++
        white = !white
    }
    return out.toString().trim()
}
