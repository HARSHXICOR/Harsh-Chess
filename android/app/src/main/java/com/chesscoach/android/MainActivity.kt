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
    var output by remember { mutableStateOf("Ready. Analyze the starting position with the shared chess core.") }
    MaterialTheme {
        Scaffold(topBar = { TopAppBar(title = { Text("Chess Coach") }) }) { padding ->
            Column(Modifier.padding(padding).padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text("Chess intelligence foundation", style = MaterialTheme.typography.titleLarge)
                Text("Chess truth and evidence-backed systems run locally in the shared C++ core.")
                Button(onClick = { output = NativeCoach.analyzePosition(START_FEN) }) { Text("Analyze position") }
                HorizontalDivider()
                Text(output, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
}
