package com.chesscoach.android.training

import android.content.Context
import com.chesscoach.android.calibration.CalibrationExportDataSource
import com.chesscoach.android.calibration.CompletedTrainingSession
import org.json.JSONArray
import org.json.JSONObject

data class MobileExercise(val record:String,val contentId:String,val fen:String,val skill:String,
    val task:String,val difficulty:String,val solution:List<String>,val instruction:String,
    val why:String,val hints:List<String>,val solutionExplanation:String)

fun loadExercises(context: Context): List<MobileExercise> = context.assets.open("training/foundation-starter.tc1")
    .bufferedReader().useLines { lines -> lines.filter { it.isNotBlank() }.map(::decodeExercise).toList() }

private fun decodeExercise(record: String): MobileExercise {
    val parts=record.split('|'); require(parts.first()=="TC1")
    fun text(index:Int)=parts[index].chunked(2).map { it.toInt(16).toChar() }.joinToString("")
    var cursor=1;val id=text(cursor++);cursor++ // schema
    val fen=text(cursor++);val skill=text(cursor++).toInt();val task=text(cursor++).toInt()
    val difficulty=text(cursor++).toInt()
    val solutionCount=text(cursor++).toInt();val solution=(0 until solutionCount).map { text(cursor++) }
    val acceptableCount=text(cursor++).toInt();repeat(acceptableCount){text(cursor++)}
    val names=listOf("Threat recognition","Tactical vision","Tactical awareness","Material safety","Calculation","King safety","Development","Pawn structure")
    val tasks=listOf("Find the best move","Find the winning capture","Identify the threat","Find the defensive move","Calculate the forcing sequence")
    val difficulties=listOf("","Foundation","Developing","Intermediate","Advanced","Expert")
    val guides=listOf(
        Triple("Your queen is attacked. Find a safe square that also creates a threat.","Threat recognition helps you notice what the opponent attacks before choosing your own plan.",listOf("Locate the black knight on f2.","List every square that knight attacks, including your queen's square.","Move the queen with tempo: look for a check along the fourth rank.")),
        Triple("Find the knight jump that attacks the king and queen at the same time.","Fork patterns win material when one piece attacks two targets that cannot both escape.",listOf("Start from the knight on b5.","Look for a checking move.","On c7 the knight checks the king and attacks the queen on a8.")),
        Triple("Black to move can finish the game immediately. Find the checkmating move.","Tactical awareness means checking forcing threats before making a routine move.",listOf("Examine White's exposed king.","The diagonal toward h4 is open.","Move the black queen from d8 to h4.")),
        Triple("Save the attacked queen while gaining time against the king.","Material safety prevents avoidable losses and turns defense into active play.",listOf("The knight on f2 attacks d1.","Do not merely retreat—look for a forcing queen move.","Qa4+ saves the queen with check.")),
        Triple("Calculate White's forcing continuation and enter the first move.","Calculation trains you to compare checks and captures before committing.",listOf("Begin with checks.","The queen and bishop both target f7.","Qxf7+ is the forcing move.")),
        Triple("Prevent Black's queen from invading on h4.","King safety is often improved by stopping an attack before it becomes a check.",listOf("Trace the queen's diagonal from d8 to h4.","White can control h4 with a pawn.","Move the g-pawn one square.")),
        Triple("Develop a kingside piece toward the center.","Development brings pieces into play, supports castling, and reduces early vulnerability.",listOf("Choose a knight before moving the same pawn again.","The g1 knight has a natural central square.","Nf3 develops and controls e5 and d4.")),
        Triple("Build a healthy central pawn structure.","Strong pawn structure controls key squares and gives pieces space without creating needless weaknesses.",listOf("Use the pawn that can claim two central squares.","The e-pawn can advance two squares.","e4 controls d5 and f5.")))
    val guide=guides[skill]
    return MobileExercise(record,id,fen,names[skill],tasks[task],difficulties[difficulty],solution,
        guide.first,guide.second,guide.third,"${solution.joinToString(" ")} — ${guide.third.last()}")
}

class TrainingRepository(context: Context) : CalibrationExportDataSource {
    private val preferences=context.getSharedPreferences("training-evidence-v1",Context.MODE_PRIVATE)
    val playerId: String get()=preferences.getString("player-id","local-player") ?: "local-player"
    val clientId: String get()=preferences.getString("client-id",null) ?: java.util.UUID.randomUUID().toString().also { preferences.edit().putString("client-id",it).apply() }
    fun setPlayerId(value:String){require(value.matches(Regex("[a-z0-9][a-z0-9_-]{2,39}"))){"Use 3–40 lowercase letters, numbers, - or _."};preferences.edit().putString("player-id",value).apply()}
    fun saveGame(pgn:String){val games=JSONArray(preferences.getString("games","[]"));games.put(JSONObject().put("profileId",playerId).put("pgn",pgn));preferences.edit().putString("games",games.toString()).apply()}
    fun games():List<String>{val rows=JSONArray(preferences.getString("games","[]"));return (0 until rows.length()).mapNotNull{index->val value=rows.get(index);if(value is JSONObject){if(value.optString("profileId")==playerId)value.getString("pgn")else null}else if(playerId=="local-player")value.toString()else null}}

    fun save(nativeJson: String) {
        val value=JSONObject(nativeJson);require(value.optBoolean("ok")){value.optString("error","evaluation failed")};value.put("profileId",playerId)
        val stored=JSONArray(preferences.getString("completed","[]"));stored.put(value)
        preferences.edit().putString("completed",stored.toString()).apply()
    }

    private fun currentRows():List<JSONObject>{val rows=JSONArray(preferences.getString("completed","[]"));return (0 until rows.length()).map{rows.getJSONObject(it)}.filter{it.optString("profileId","local-player")==playerId}}
    fun count(): Int=currentRows().size
    fun solvedCount(): Int=currentRows().count{it.optBoolean("solved")}
    override fun completedSessions(): List<CompletedTrainingSession> {
        return currentRows().map {
            CompletedTrainingSession(it.getString("sessionId"),it.getString("session"),listOf(it.getString("attempt")),listOf(it.getString("result")),listOf(it.getString("evidence")))
        }
    }
}
