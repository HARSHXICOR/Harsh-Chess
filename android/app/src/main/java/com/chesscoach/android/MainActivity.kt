package com.chesscoach.android

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

private data class Exercise(val title: String, val skill: String, val fen: String, val solution: String, val hint: String)
private val exercises = listOf(
    Exercise("Find the fork", "Tactical vision", "q3k3/2p5/8/1N6/8/8/8/4K3 w - - 0 1", "b5c7", "Which knight move attacks two valuable targets?"),
    Exercise("Calculate the line", "Calculation", "r1bqkbnr/pppp1ppp/2n5/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 2 3", "h5f7", "Check forcing moves first."),
    Exercise("Keep the king safe", "King safety", "rnbqkbnr/pppp1ppp/8/4p3/5P2/8/PPPPP1PP/RNBQKBNR w KQkq - 0 2", "g2g3", "Consider the king's long-term safety."),
)

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) = super.onCreate(savedInstanceState).also { setContent { ChessCoachApp() } }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable private fun ChessCoachApp() {
    var exerciseIndex by remember { mutableIntStateOf(0) }
    var move by remember { mutableStateOf("") }
    var feedback by remember { mutableStateOf("Enter your move in UCI notation, for example b5c7.") }
    var showHint by remember { mutableStateOf(false) }
    val exercise = exercises[exerciseIndex]
    MaterialTheme { Scaffold(topBar = { TopAppBar(title = { Text("Chess Coach") }) }) { padding ->
        Column(Modifier.fillMaxSize().padding(padding).padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text("Training", style = MaterialTheme.typography.headlineMedium)
            Text("Starter training exercises")
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) { exercises.forEachIndexed { index, item ->
                AssistChip(onClick = { exerciseIndex = index; move = ""; feedback = "New exercise selected."; showHint = false }, label = { Text(item.skill) })
            } }
            Text(exercise.title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
            ChessBoard(exercise.fen)
            Text("Find the best move for White.")
            OutlinedTextField(move, { move = it.lowercase().trim() }, label = { Text("Your move (e.g. b5c7)") }, singleLine = true, modifier = Modifier.fillMaxWidth())
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = { feedback = when { move == exercise.solution -> "Correct — ${exercise.solution} is the solution."; move.length !in 4..5 -> "Use UCI notation: from-square then to-square."; else -> "Not quite. Review the position and try again." } }) { Text("Submit move") }
                OutlinedButton(onClick = { showHint = true }) { Text("Hint") }
            }
            if (showHint) Text(exercise.hint, color = MaterialTheme.colorScheme.primary)
            Text(feedback, style = MaterialTheme.typography.bodyLarge)
            HorizontalDivider()
            Text("Calibration export", style = MaterialTheme.typography.titleMedium)
            Text("Attempt export activates after the immutable session recorder is connected. These starter exercises currently provide training UI only; they do not fabricate calibration evidence.", style = MaterialTheme.typography.bodySmall)
        }
    } }
}

@Composable private fun ChessBoard(fen: String) {
    val rows = remember(fen) { fen.substringBefore(' ').split('/').map { rank -> buildString { rank.forEach { character -> if (character.isDigit()) repeat(character.digitToInt()) { append(' ') } else append(character) } } } }
    Column(Modifier.fillMaxWidth().aspectRatio(1f).border(1.dp, MaterialTheme.colorScheme.outline)) { rows.forEachIndexed { rank, row ->
        Row(Modifier.weight(1f)) { row.forEachIndexed { file, piece ->
            Box(Modifier.weight(1f).fillMaxHeight().background(if ((rank + file) % 2 == 0) Color(0xFFF0D9B5) else Color(0xFFB58863)), contentAlignment = Alignment.Center) {
                Text(if (piece == ' ') "" else piece.toString(), fontSize = 28.sp, color = if (piece.isUpperCase()) Color.White else Color.Black)
            }
        } }
    } }
}
