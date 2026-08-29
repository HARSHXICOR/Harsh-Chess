package com.chesscoach.android

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.chesscoach.android.core.NativeCoach

private const val START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) = super.onCreate(savedInstanceState).also {
        setContent { ChessCoachApp() }
    }
}

@Composable
private fun ChessCoachApp() {
    var output by remember { mutableStateOf("Ready. Analyze the starting position or request today’s deterministic training plan.") }
    MaterialTheme {
        Scaffold(topBar = { TopAppBar(title = { Text("Chess Coach") }) }) { padding ->
            Column(Modifier.padding(padding).padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text("Coaching engine vertical slice", style = MaterialTheme.typography.titleLarge)
                Text("Chess truth and training decisions run locally in the shared C++ core.")
                Button(onClick = { output = NativeCoach.analyzePosition(START_FEN) }) { Text("Analyze position") }
                Button(onClick = { output = NativeCoach.demoTrainingPlan(20) }) { Text("Generate 20-minute plan") }
                HorizontalDivider()
                Text(output, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
}
