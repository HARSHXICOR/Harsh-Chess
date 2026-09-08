package com.chesscoach.android

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.chesscoach.android.calibration.CalibrationExportWriter
import com.chesscoach.android.core.NativeCoach
import com.chesscoach.android.training.MobileExercise
import com.chesscoach.android.training.TrainingRepository
import com.chesscoach.android.training.loadExercises
import org.json.JSONObject
import java.time.LocalDate

private const val START_FEN="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

class MainActivity : ComponentActivity() {
    private lateinit var repository: TrainingRepository
    private val exportStatus=mutableStateOf("Your data stays on this device until you export it.")
    private val exporter=registerForActivityResult(ActivityResultContracts.CreateDocument("application/zip")){uri->
        if(uri!=null)try{val summary=CalibrationExportWriter(contentResolver).write(uri,repository.playerId,repository.completedSessions(),repository.games());exportStatus.value="Exported ${summary.learningEvidence} evidence records and ${repository.games().size} games."}
        catch(error:Exception){exportStatus.value=error.message?:"Export failed."}
    }
    override fun onCreate(savedInstanceState:Bundle?)=super.onCreate(savedInstanceState).also{
        repository=TrainingRepository(this);setContent{ChessCoachApp(repository,exportStatus.value){exporter.launch("ChessCoach-calibration-${LocalDate.now()}.zip")}}
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable private fun ChessCoachApp(repository:TrainingRepository,exportStatus:String,onExport:()->Unit){
    var page by remember{mutableIntStateOf(0)}
    MaterialTheme{Scaffold(topBar={TopAppBar(title={Text("Chess Coach")})},bottomBar={NavigationBar{
        listOf("Train","Play","Data").forEachIndexed{i,label->NavigationBarItem(selected=page==i,onClick={page=i},icon={Text(listOf("♟","♜","▣")[i])},label={Text(label)})}
    }}){padding->Box(Modifier.fillMaxSize().padding(padding).padding(14.dp)){when(page){0->TrainingScreen(repository);1->PlayScreen(repository);else->DataScreen(repository,exportStatus,onExport)}}}}
}

@Composable private fun TrainingScreen(repository:TrainingRepository){
    val context=androidx.compose.ui.platform.LocalContext.current
    val exercises=remember{loadExercises(context)};var index by remember{mutableIntStateOf(0)};var selected by remember{mutableStateOf<String?>(null)}
    var move by remember{mutableStateOf("")};var hints by remember{mutableIntStateOf(0)};var feedback by remember{mutableStateOf("Tap a piece, then its destination.")}
    var completed by remember{mutableStateOf(false)};var started by remember{mutableLongStateOf(System.currentTimeMillis())};val exercise=exercises[index]
    fun choose(next:Int){index=next;selected=null;move="";hints=0;feedback="Tap a piece, then its destination.";completed=false;started=System.currentTimeMillis()}
    fun submit(){if(move.length !in 4..5||completed)return;val response=NativeCoach.evaluateTrainingAttempt(exercise.record,repository.playerId,repository.clientId,started,System.currentTimeMillis(),hints,move)
        try{val json=JSONObject(response);if(json.optBoolean("ok")){repository.save(response);completed=true;feedback=if(json.optBoolean("solved"))"Correct! ${exercise.solutionExplanation}" else "That move does not solve the task. The attempt was saved honestly; review the explanation after trying again in a future session."}else feedback=json.optString("error")}
        catch(error:Exception){feedback="Could not save attempt: ${error.message}"}}
    LazyColumn(verticalArrangement=Arrangement.spacedBy(10.dp)){
        item{Text("Training session",style=MaterialTheme.typography.headlineMedium);Text("Exercise ${index+1} of ${exercises.size} • ${exercise.skill}");Text("${exercise.task} • ${exercise.difficulty}",color=MaterialTheme.colorScheme.primary,fontWeight=FontWeight.Bold)}
        item{LinearProgressIndicator(progress={(index+1f)/exercises.size},modifier=Modifier.fillMaxWidth())}
        item{ElevatedCard(Modifier.fillMaxWidth()){Column(Modifier.padding(14.dp),verticalArrangement=Arrangement.spacedBy(6.dp)){Text("What to do",fontWeight=FontWeight.Bold);Text(exercise.instruction);Text("Why this matters",fontWeight=FontWeight.Bold);Text(exercise.why)}}}
        item{ChessBoard(exercise.fen,selected){square->if(!completed){if(selected==null)selected=square else{move=selected+square;selected=null}}}}
        item{Text("Your move: ${move.ifBlank{"—"}}",fontWeight=FontWeight.Bold);Text(feedback)}
        item{Row(horizontalArrangement=Arrangement.spacedBy(8.dp)){Button(onClick={submit()},enabled=move.isNotBlank()&&!completed){Text("Submit")};OutlinedButton(onClick={if(hints<exercise.hints.size){feedback="Hint ${hints+1}: ${exercise.hints[hints]}";hints++}},enabled=!completed&&hints<exercise.hints.size){Text("Hint ${hints+1}")};if(completed)Button(onClick={choose((index+1)%exercises.size)}){Text("Next")}}}
        item{Text("Choose exercise",style=MaterialTheme.typography.titleMedium)}
        itemsIndexed(exercises){i,item->ListItem(headlineContent={Text(item.skill)},supportingContent={Text("${item.task} • ${item.difficulty}")},modifier=Modifier.clickable{choose(i)});HorizontalDivider()}
    }
}

@Composable private fun PlayScreen(repository:TrainingRepository){var fen by remember{mutableStateOf(START_FEN)};var selected by remember{mutableStateOf<String?>(null)};var message by remember{mutableStateOf("You are White. Tap a piece, then a destination.")};var moves by remember{mutableStateOf(listOf<String>())};var finished by remember{mutableStateOf(false)}
    fun pgn():String{val body=moves.chunked(2).mapIndexed{i,pair->"${i+1}. ${pair.joinToString(" ")}"}.joinToString(" ");return "[Event \"Chess Coach Computer Game\"]\n[White \"${repository.playerId}\"]\n[Black \"Chess Coach Computer\"]\n[Result \"*\"]\n\n$body *"}
    Column(verticalArrangement=Arrangement.spacedBy(12.dp)){Text("Play computer",style=MaterialTheme.typography.headlineMedium);Text("${repository.playerId} • White",color=MaterialTheme.colorScheme.primary)
        ChessBoard(fen,selected){square->if(!finished){if(selected==null)selected=square else{val uci=selected+square;selected=null;val human=JSONObject(NativeCoach.validateMove(fen,uci));if(human.optBoolean("ok")){fen=human.getString("fen");moves=moves+human.getString("san");if(human.getInt("status")!=0){finished=true;message="Game over."}else{message="Computer thinking…";val computer=JSONObject(NativeCoach.computerMove(fen,2));if(computer.optBoolean("ok")){fen=computer.getString("fen");moves=moves+computer.getString("san");message="Computer played ${computer.getString("san")}";if(computer.getInt("status")!=0)finished=true}}}else message=human.optString("error","Illegal move")}}}
        Text(message);Row(horizontalArrangement=Arrangement.spacedBy(8.dp)){Button(onClick={repository.saveGame(pgn());message="Game saved for export."},enabled=moves.isNotEmpty()){Text("Save game")};OutlinedButton(onClick={fen=START_FEN;selected=null;moves=emptyList();finished=false;message="New game. You are White."}){Text("New game")}}
        Text(moves.chunked(2).mapIndexed{i,pair->"${i+1}. ${pair.joinToString(" ")}"}.joinToString("  "),style=MaterialTheme.typography.bodySmall)}
}

@Composable private fun DataScreen(repository:TrainingRepository,status:String,onExport:()->Unit){var refresh by remember{mutableIntStateOf(0)};val total=remember(refresh){repository.count()};val solved=remember(refresh){repository.solvedCount()};var player by remember{mutableStateOf(repository.playerId)};var profileMessage by remember{mutableStateOf("")}
    Column(verticalArrangement=Arrangement.spacedBy(14.dp)){Text("Player & data",style=MaterialTheme.typography.headlineMedium);OutlinedTextField(player,{player=it.lowercase().trim()},label={Text("Stable player ID")},modifier=Modifier.fillMaxWidth());Button(onClick={try{repository.setPlayerId(player);refresh++;profileMessage="Active player: $player"}catch(error:Exception){profileMessage=error.message?:"Invalid ID"}}){Text("Switch player")};Text(profileMessage)
        ElevatedCard(Modifier.fillMaxWidth()){Column(Modifier.padding(16.dp)){Text("$total completed exercises",style=MaterialTheme.typography.titleLarge);Text("$solved solved • ${total-solved} unsolved • ${repository.games().size} saved games")}}
        Button(onClick={onExport();refresh++},enabled=total>0||repository.games().isNotEmpty()){Text("Export model data")};Text(status);Text("The ZIP contains canonical TS1, TA1, TR1, TLE1 and raw PGN games. PGNs receive fixed Stockfish analysis on desktop. Nothing uploads automatically.",style=MaterialTheme.typography.bodySmall)}
}

@Composable private fun ChessBoard(fen:String,selected:String?,onSquare:(String)->Unit){val rows=remember(fen){decodeBoard(fen)};Column(Modifier.fillMaxWidth().aspectRatio(1f).border(1.dp,Color.DarkGray)){rows.forEachIndexed{rank,row->Row(Modifier.weight(1f)){row.forEachIndexed{file,piece->val square="${('a'.code+file).toChar()}${8-rank}";Box(Modifier.weight(1f).fillMaxHeight().background(if(square==selected)Color(0xFFF6F669) else if((rank+file)%2==0)Color(0xFFF0D9B5) else Color(0xFFB58863)).clickable{onSquare(square)},contentAlignment=Alignment.Center){Text(pieceSymbol(piece),fontSize=34.sp)}}}}}}
private fun decodeBoard(fen:String)=fen.substringBefore(' ').split('/').map{rank->buildList{rank.forEach{c->if(c.isDigit())repeat(c.digitToInt()){add(' ')}else add(c)}}}
private fun pieceSymbol(piece:Char)=mapOf('K' to "♔",'Q' to "♕",'R' to "♖",'B' to "♗",'N' to "♘",'P' to "♙",'k' to "♚",'q' to "♛",'r' to "♜",'b' to "♝",'n' to "♞",'p' to "♟")[piece]?:""
