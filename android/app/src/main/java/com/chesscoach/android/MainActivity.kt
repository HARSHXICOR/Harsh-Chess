package com.chesscoach.android

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.AccountCircle
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Star
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import com.chesscoach.android.calibration.CalibrationExportWriter
import com.chesscoach.android.training.TrainingRepository
import com.chesscoach.android.training.loadExercises
import com.chesscoach.android.ui.ChessCoachTheme
import com.chesscoach.android.ui.DataScreen
import com.chesscoach.android.ui.PlayScreen
import com.chesscoach.android.ui.PlayViewModel
import com.chesscoach.android.ui.TrainingScreen
import com.chesscoach.android.ui.TrainingViewModel
import java.time.LocalDate

class MainActivity : ComponentActivity() {
    private lateinit var repository: TrainingRepository
    private val exportStatus = mutableStateOf("Your data stays on this device until you export it.")
    private val exporter = registerForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) { uri ->
        if (uri != null) try {
            val summary = CalibrationExportWriter(contentResolver)
                .write(uri, repository.playerId, repository.completedSessions(), repository.games())
            exportStatus.value = "Exported ${summary.learningEvidence} evidence records and ${repository.games().size} games."
        } catch (error: Exception) {
            exportStatus.value = error.message ?: "Export failed."
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        repository = TrainingRepository(this)
        setContent {
            ChessCoachTheme {
                ChessCoachApp(repository, exportStatus.value) {
                    exporter.launch("ChessCoach-calibration-${LocalDate.now()}.zip")
                }
            }
        }
    }
}

private enum class Tab(val label: String) { Train("Train"), Play("Play"), Data("Progress") }

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ChessCoachApp(repository: TrainingRepository, exportStatus: String, onExport: () -> Unit) {
    var tab by rememberSaveable { mutableIntStateOf(0) }
    val context = LocalContext.current
    val training = viewModel { TrainingViewModel(repository, loadExercises(context.applicationContext)) }
    val play = viewModel { PlayViewModel(repository) }
    Scaffold(
        topBar = { TopAppBar(title = { Text("Chess Coach") }) },
        bottomBar = {
            NavigationBar {
                Tab.entries.forEachIndexed { i, item ->
                    NavigationBarItem(
                        selected = tab == i,
                        onClick = { tab = i; if (item == Tab.Train) training.refreshStatuses() },
                        icon = {
                            Icon(when (item) {
                                Tab.Train -> Icons.Filled.Star
                                Tab.Play -> Icons.Filled.PlayArrow
                                Tab.Data -> Icons.Filled.AccountCircle
                            }, contentDescription = null)
                        },
                        label = { Text(item.label) }
                    )
                }
            }
        }
    ) { padding ->
        Box(Modifier.fillMaxSize().padding(padding).padding(horizontal = 16.dp, vertical = 8.dp)) {
            when (Tab.entries[tab]) {
                Tab.Train -> TrainingScreen(training)
                Tab.Play -> PlayScreen(play)
                Tab.Data -> DataScreen(repository, exportStatus, onExport, onPlayerChanged = { training.refreshStatuses() })
            }
        }
    }
}
