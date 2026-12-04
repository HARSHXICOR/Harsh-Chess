package com.chesscoach.android.training

import android.content.Context
import com.chesscoach.android.calibration.CalibrationExportDataSource
import com.chesscoach.android.calibration.CompletedTrainingSession
import org.json.JSONArray
import org.json.JSONObject

/** Bundled catalog the app trains from. The older starter catalog stays in
 * content/ for the provenance of evidence already exported from it. */
const val TRAINING_CATALOG = "training/foundation-core.tc1"

enum class TaskType(val label: String) {
    FindBestMove("Find the best move"),
    FindWinningCapture("Find the winning capture"),
    IdentifyThreat("Spot the threat"),
    FindDefensiveMove("Find the defence"),
    CalculateSequence("Calculate the line")
}

data class MobileExercise(
    val record: String,
    val contentId: String,
    val fen: String,
    val skillKey: String,
    val skill: String,
    val task: TaskType,
    val difficultyLevel: Int,
    val solution: List<String>,
    val acceptable: List<String>,
    val instruction: String,
    val why: String,
    val hints: List<String>,
    val explanation: String
) {
    val difficulty: String get() = DIFFICULTIES.getOrElse(difficultyLevel) { "" }
    /** Moves the player makes; the scripted replies in between are played by the app. */
    val playerMoveCount: Int get() = if (task == TaskType.CalculateSequence) (solution.size + 1) / 2 else 1
}

private val SKILLS = listOf(
    "threat-recognition" to "Threat recognition", "tactical-vision" to "Tactical vision",
    "tactical-awareness" to "Tactical awareness", "material-safety" to "Material safety",
    "calculation" to "Calculation", "king-safety" to "King safety",
    "development" to "Development", "pawn-structure" to "Pawn structure")
private val DIFFICULTIES = listOf("", "Foundation", "Developing", "Intermediate", "Advanced", "Expert")

fun skillName(key: String) = SKILLS.firstOrNull { it.first == key }?.second ?: key
val skillKeys: List<String> get() = SKILLS.map { it.first }

fun loadExercises(context: Context, asset: String = TRAINING_CATALOG): List<MobileExercise> =
    context.assets.open(asset).bufferedReader().useLines { lines ->
        lines.filter { it.isNotBlank() }.map(::decodeExercise).toList()
    }

/** Decodes a canonical TC1 record (hex-encoded UTF-8 fields). The core re-validates
 * the record when an attempt is evaluated, so this only needs to read it. */
fun decodeExercise(record: String): MobileExercise {
    val parts = record.split('|')
    require(parts.first() == "TC1") { "not a TC1 record" }
    var cursor = 1
    fun next(): String {
        val hex = parts[cursor++]
        return String(ByteArray(hex.length / 2) { hex.substring(it * 2, it * 2 + 2).toInt(16).toByte() }, Charsets.UTF_8)
    }
    val id = next(); next() // content version
    val fen = next()
    val skill = next().toInt()
    val task = next().toInt()
    val difficulty = next().toInt()
    val solution = List(next().toInt()) { next() }
    val acceptable = List(next().toInt()) { next() }
    next(); next(); next(); next() // explanation reference, source kind, source id, source version
    val metadata = buildMap { repeat(next().toInt()) { put(next(), next()) } }
    val hints = generateSequence(1) { it + 1 }.map { metadata["hint.$it"] }.takeWhile { it != null }.filterNotNull().toList()
    val (skillKey, skillLabel) = SKILLS.getOrElse(skill) { "skill-$skill" to "Skill $skill" }
    return MobileExercise(
        record, id, fen, skillKey, skillLabel, TaskType.entries.getOrElse(task) { TaskType.FindBestMove },
        difficulty, solution, acceptable,
        metadata["instruction"] ?: "Find the best move.",
        metadata["why"] ?: "",
        hints,
        metadata["explanation"] ?: "The solution is ${solution.joinToString(" ")}.")
}

data class ExerciseStatus(val attempts: Int, val solved: Boolean)
data class SkillSummary(val skillKey: String, val attempts: Int, val solved: Int)

class TrainingRepository(context: Context) : CalibrationExportDataSource {
    private val preferences = context.getSharedPreferences("training-evidence-v1", Context.MODE_PRIVATE)

    val playerId: String get() = preferences.getString("player-id", "local-player") ?: "local-player"
    val clientId: String
        get() = preferences.getString("client-id", null)
            ?: java.util.UUID.randomUUID().toString().also { preferences.edit().putString("client-id", it).apply() }

    fun setPlayerId(value: String) {
        require(value.matches(Regex("[a-z0-9][a-z0-9_-]{2,39}"))) { "Use 3–40 lowercase letters, numbers, - or _." }
        preferences.edit().putString("player-id", value).apply()
    }

    /** Saves a game, replacing an earlier save of the same game so a game is never exported twice. */
    fun saveGame(gameId: String, pgn: String) {
        val stored = JSONArray(preferences.getString("games", "[]"))
        val kept = JSONArray()
        for (index in 0 until stored.length()) {
            val value = stored.get(index)
            if (value is JSONObject && value.optString("gameId") == gameId) continue
            kept.put(value)
        }
        kept.put(JSONObject().put("profileId", playerId).put("gameId", gameId).put("pgn", pgn))
        preferences.edit().putString("games", kept.toString()).apply()
    }

    fun games(): List<String> {
        val rows = JSONArray(preferences.getString("games", "[]"))
        return (0 until rows.length()).mapNotNull { index ->
            when (val value = rows.get(index)) {
                is JSONObject -> if (value.optString("profileId") == playerId) value.getString("pgn") else null
                else -> if (playerId == "local-player") value.toString() else null
            }
        }
    }

    /** Stores one evaluated attempt exactly as the core produced it. */
    fun save(nativeJson: String, exercise: MobileExercise) {
        val value = JSONObject(nativeJson)
        require(value.optBoolean("ok")) { value.optString("error", "evaluation failed") }
        value.put("profileId", playerId).put("contentId", exercise.contentId).put("skill", exercise.skillKey)
        val stored = JSONArray(preferences.getString("completed", "[]"))
        stored.put(value)
        preferences.edit().putString("completed", stored.toString()).apply()
    }

    private fun currentRows(): List<JSONObject> {
        val rows = JSONArray(preferences.getString("completed", "[]"))
        return (0 until rows.length()).map { rows.getJSONObject(it) }
            .filter { it.optString("profileId", "local-player") == playerId }
    }

    fun count(): Int = currentRows().size
    fun solvedCount(): Int = currentRows().count { it.optBoolean("solved") }

    fun exerciseStatus(): Map<String, ExerciseStatus> = currentRows()
        .filter { it.has("contentId") }
        .groupBy { it.getString("contentId") }
        .mapValues { (_, rows) -> ExerciseStatus(rows.size, rows.any { it.optBoolean("solved") }) }

    fun skillSummaries(): List<SkillSummary> {
        val rows = currentRows().filter { it.has("skill") }.groupBy { it.getString("skill") }
        return skillKeys.map { key ->
            val skillRows = rows[key].orEmpty()
            SkillSummary(key, skillRows.size, skillRows.count { it.optBoolean("solved") })
        }
    }

    override fun completedSessions(): List<CompletedTrainingSession> = currentRows().map {
        CompletedTrainingSession(it.getString("sessionId"), it.getString("session"),
            listOf(it.getString("attempt")), listOf(it.getString("result")), listOf(it.getString("evidence")))
    }
}
