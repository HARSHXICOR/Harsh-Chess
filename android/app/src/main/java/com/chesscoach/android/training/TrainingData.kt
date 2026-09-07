package com.chesscoach.android.training

import android.content.Context
import com.chesscoach.android.calibration.CalibrationExportDataSource
import com.chesscoach.android.calibration.CompletedTrainingSession
import org.json.JSONArray
import org.json.JSONObject

data class MobileExercise(val record: String, val contentId: String, val fen: String,
    val skill: String, val solution: List<String>, val explanation: String)

fun loadExercises(context: Context): List<MobileExercise> = context.assets.open("training/foundation-starter.tc1")
    .bufferedReader().useLines { lines -> lines.filter { it.isNotBlank() }.map(::decodeExercise).toList() }

private fun decodeExercise(record: String): MobileExercise {
    val parts=record.split('|'); require(parts.first()=="TC1")
    fun text(index:Int)=parts[index].chunked(2).map { it.toInt(16).toChar() }.joinToString("")
    var cursor=1;val id=text(cursor++);cursor++ // schema
    val fen=text(cursor++);val skill=text(cursor++).toInt();cursor++ // task
    cursor++ // difficulty
    val solutionCount=text(cursor++).toInt();val solution=(0 until solutionCount).map { text(cursor++) }
    val acceptableCount=text(cursor++).toInt();repeat(acceptableCount){text(cursor++)}
    val explanation=text(cursor)
    val names=listOf("Threat recognition","Tactical vision","Tactical awareness","Material safety","Calculation","King safety","Development","Pawn structure")
    return MobileExercise(record,id,fen,names[skill],solution,explanation)
}

class TrainingRepository(context: Context) : CalibrationExportDataSource {
    private val preferences=context.getSharedPreferences("training-evidence-v1",Context.MODE_PRIVATE)
    val playerId: String get()=preferences.getString("player-id","local-player") ?: "local-player"
    val clientId: String get()=preferences.getString("client-id",null) ?: java.util.UUID.randomUUID().toString().also { preferences.edit().putString("client-id",it).apply() }

    fun save(nativeJson: String) {
        val value=JSONObject(nativeJson);require(value.optBoolean("ok")){value.optString("error","evaluation failed")}
        val stored=JSONArray(preferences.getString("completed","[]"));stored.put(value)
        preferences.edit().putString("completed",stored.toString()).apply()
    }

    fun count(): Int=JSONArray(preferences.getString("completed","[]")).length()
    fun solvedCount(): Int { val rows=JSONArray(preferences.getString("completed","[]"));return (0 until rows.length()).count { rows.getJSONObject(it).optBoolean("solved") } }
    override fun completedSessions(): List<CompletedTrainingSession> {
        val rows=JSONArray(preferences.getString("completed","[]"));return (0 until rows.length()).map { rows.getJSONObject(it) }.map {
            CompletedTrainingSession(it.getString("sessionId"),it.getString("session"),listOf(it.getString("attempt")),listOf(it.getString("result")),listOf(it.getString("evidence")))
        }
    }
}
