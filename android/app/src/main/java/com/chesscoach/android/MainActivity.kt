package com.chesscoach.android

import android.os.Bundle
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.chesscoach.android.core.NativeCoach
import com.chesscoach.android.calibration.CalibrationExportWriter
import com.chesscoach.android.calibration.EmptyCalibrationExportDataSource
import java.time.LocalDate

private const val START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

class MainActivity : ComponentActivity() {
    private val calibrationData = EmptyCalibrationExportDataSource
    private val exportCalibration = registerForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) { uri ->
        if (uri == null) return@registerForActivityResult
        try {
            val summary = CalibrationExportWriter(contentResolver).write(uri, "local-player", calibrationData.completedSessions())
            exportStatus.value = "Exported ${summary.learningEvidence} learning-evidence records from ${summary.sessions} sessions."
        } catch (error: IllegalArgumentException) {
            exportStatus.value = error.message ?: "Calibration export failed."
        } catch (error: IllegalStateException) {
            exportStatus.value = error.message ?: "Calibration export failed."
        }
    }
    private val exportStatus = mutableStateOf("Complete training sessions to enable a private calibration export.")
    override fun onCreate(savedInstanceState: Bundle?) = super.onCreate(savedInstanceState).also {
        setContent { ChessCoachApp(exportStatus.value, calibrationData.completedSessions().isNotEmpty()) {
            exportCalibration.launch("ChessCoach-calibration-${LocalDate.now()}.zip")
        } }
    }
}

@Composable
@OptIn(ExperimentalMaterial3Api::class)
private fun ChessCoachApp(exportStatus: String, canExportCalibration: Boolean, onExportCalibration: () -> Unit) {
    var output by remember { mutableStateOf("Ready. Analyze the starting position with the shared chess core.") }
    MaterialTheme {
        Scaffold(topBar = { TopAppBar(title = { Text("Chess Coach") }) }) { padding ->
            Column(Modifier.padding(padding).padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text("Chess intelligence foundation", style = MaterialTheme.typography.titleLarge)
                Text("Chess truth and evidence-backed systems run locally in the shared C++ core.")
                Button(onClick = { output = NativeCoach.analyzePosition(START_FEN) }) { Text("Analyze position") }
                HorizontalDivider()
                Text("Calibration data", style = MaterialTheme.typography.titleMedium)
                Text("Exports are private, user-directed ZIP bundles. Training evidence is never fabricated or uploaded automatically.")
                Button(onClick = onExportCalibration, enabled = canExportCalibration) { Text("Export calibration data") }
                Text(exportStatus, style = MaterialTheme.typography.bodySmall)
                HorizontalDivider()
                Text(output, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
}
