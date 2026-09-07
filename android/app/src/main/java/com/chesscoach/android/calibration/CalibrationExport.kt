package com.chesscoach.android.calibration

import android.content.ContentResolver
import android.net.Uri
import java.security.MessageDigest
import java.time.Instant
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/**
 * Immutable, canonical records ready for a user-directed calibration export.
 * The training screen supplies these only after evaluation has completed; this
 * exporter never invents attempts, results, or learning evidence.
 */
data class CompletedTrainingSession(
    val sessionId: String,
    val serializedSession: String,
    val serializedAttempts: List<String>,
    val serializedResults: List<String>,
    val serializedLearningEvidence: List<String>
)

interface CalibrationExportDataSource {
    fun completedSessions(): List<CompletedTrainingSession>
}

/** Placeholder until the local training repository is connected. */
object EmptyCalibrationExportDataSource : CalibrationExportDataSource {
    override fun completedSessions(): List<CompletedTrainingSession> = emptyList()
}

class CalibrationExportWriter(private val contentResolver: ContentResolver) {
    fun write(destination: Uri, playerId: String, sessions: List<CompletedTrainingSession>, games:List<String> = emptyList()): ExportSummary {
        require(playerId.isNotBlank()) { "player ID is required" }
        require(sessions.isNotEmpty() || games.isNotEmpty()) { "complete training or save a game first" }
        require(sessions.all { it.sessionId.isNotBlank() && it.serializedLearningEvidence.isNotEmpty() }) {
            "each exported session must have evaluated learning evidence"
        }
        val attempts = sessions.flatMap { it.serializedAttempts }.sorted()
        val results = sessions.flatMap { it.serializedResults }.sorted()
        val evidence = sessions.flatMap { it.serializedLearningEvidence }.sorted()
        val sessionRecords = sessions.sortedBy { it.sessionId }.joinToString(separator = "\n") { it.serializedSession }
        contentResolver.openOutputStream(destination)?.use { raw ->
            ZipOutputStream(raw).use { zip ->
                put(zip, "training-attempts.ta1", attempts.joinToString("\n", postfix = "\n"))
                put(zip, "training-results.tr1", results.joinToString("\n", postfix = "\n"))
                put(zip, "training-evidence.tle1", evidence.joinToString("\n", postfix = "\n"))
                put(zip, "sessions.ts1", "$sessionRecords\n")
                put(zip,"played-games.pgn",games.joinToString("\n\n"))
                val manifest = """{
                  |  "schema": "chess-coach-calibration-export/1.0",
                  |  "player_id": "${json(playerId)}",
                  |  "exported_at": "${Instant.now()}",
                  |  "session_count": ${sessions.size},
                  |  "attempt_count": ${attempts.size},
                  |  "result_count": ${results.size},
                  |  "learning_evidence_count": ${evidence.size},
                  |  "played_game_count": ${games.size},
                  |  "learning_evidence_sha256": "${sha256(evidence.joinToString("\n"))}",
                  |  "privacy": "user-directed-export; no-automatic-upload"
                  |}
                """.trimMargin() + "\n"
                put(zip, "manifest.json", manifest)
            }
        } ?: error("cannot open selected export location")
        return ExportSummary(sessions.size, attempts.size, results.size, evidence.size)
    }

    private fun put(zip: ZipOutputStream, name: String, content: String) {
        zip.putNextEntry(ZipEntry(name)); zip.write(content.toByteArray(Charsets.UTF_8)); zip.closeEntry()
    }

    private fun sha256(value: String): String = MessageDigest.getInstance("SHA-256")
        .digest(value.toByteArray(Charsets.UTF_8)).joinToString("") { "%02x".format(it) }

    private fun json(value: String): String = value.replace("\\", "\\\\").replace("\"", "\\\"")
}

data class ExportSummary(val sessions: Int, val attempts: Int, val results: Int, val learningEvidence: Int)
