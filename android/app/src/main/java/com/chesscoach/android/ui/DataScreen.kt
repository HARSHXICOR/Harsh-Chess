package com.chesscoach.android.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ElevatedCard
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.unit.dp
import com.chesscoach.android.training.TrainingRepository
import com.chesscoach.android.training.skillName

@Composable
fun DataScreen(repository: TrainingRepository, exportStatus: String, onExport: () -> Unit, onPlayerChanged: () -> Unit) {
    var refresh by remember { mutableIntStateOf(0) }
    val total = remember(refresh) { repository.count() }
    val solved = remember(refresh) { repository.solvedCount() }
    val games = remember(refresh) { repository.games().size }
    val skills = remember(refresh) { repository.skillSummaries() }
    var player by remember { mutableStateOf(repository.playerId) }
    var profileMessage by remember { mutableStateOf<String?>(null) }

    Column(verticalArrangement = Arrangement.spacedBy(16.dp), modifier = Modifier.verticalScroll(rememberScrollState())) {
        Text("Your progress", style = MaterialTheme.typography.headlineSmall, modifier = Modifier.semantics { heading() })
        ElevatedCard(Modifier.fillMaxWidth()) {
            Row(Modifier.padding(16.dp).fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Stat("$total", "attempts")
                Stat("$solved", "solved")
                Stat("$games", "saved games")
            }
        }
        ElevatedCard(Modifier.fillMaxWidth()) {
            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text("By skill", style = MaterialTheme.typography.titleMedium, modifier = Modifier.semantics { heading() })
                skills.forEach { summary ->
                    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                            Text(skillName(summary.skillKey))
                            Text(if (summary.attempts == 0) "not started" else "${summary.solved}/${summary.attempts} solved",
                                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        }
                        LinearProgressIndicator(
                            progress = { if (summary.attempts == 0) 0f else summary.solved.toFloat() / summary.attempts },
                            modifier = Modifier.fillMaxWidth())
                    }
                }
                Text("Counts attempts made since this app version. This is a record of practice, not a rating.",
                    style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }

        Text("Player", style = MaterialTheme.typography.titleMedium, modifier = Modifier.semantics { heading() })
        OutlinedTextField(
            value = player,
            onValueChange = { player = it.lowercase().trim() },
            label = { Text("Stable player ID") },
            supportingText = { Text(profileMessage ?: "3–40 lowercase letters, numbers, - or _. Each ID keeps its own data.") },
            isError = profileMessage?.startsWith("Use") == true,
            singleLine = true,
            keyboardOptions = KeyboardOptions(capitalization = KeyboardCapitalization.None, imeAction = ImeAction.Done),
            modifier = Modifier.fillMaxWidth()
        )
        OutlinedButton(
            onClick = {
                profileMessage = try {
                    repository.setPlayerId(player); refresh++; onPlayerChanged(); "Active player: $player"
                } catch (error: Exception) { error.message ?: "Invalid ID" }
            },
            enabled = player != repository.playerId,
            modifier = Modifier.heightIn(min = 48.dp)
        ) { Text("Switch player") }

        Text("Export", style = MaterialTheme.typography.titleMedium, modifier = Modifier.semantics { heading() })
        Button(onClick = { onExport(); refresh++ }, enabled = total > 0 || games > 0, modifier = Modifier.heightIn(min = 48.dp)) {
            Text("Export calibration data")
        }
        Text(exportStatus)
        Text("The ZIP holds your training sessions, attempts, results and learning evidence, plus your saved games as PGN. " +
            "Games are analysed on desktop. Nothing is uploaded automatically.",
            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

@Composable
private fun Stat(value: String, label: String) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Text(value, style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold)
        Text(label, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}
