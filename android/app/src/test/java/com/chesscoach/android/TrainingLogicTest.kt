package com.chesscoach.android

import com.chesscoach.android.core.ChessPosition
import com.chesscoach.android.core.GameStatus
import com.chesscoach.android.core.LegalMove
import com.chesscoach.android.training.TaskType
import com.chesscoach.android.training.decodeExercise
import com.chesscoach.android.ui.TapResult
import com.chesscoach.android.ui.formatLine
import com.chesscoach.android.ui.resolveTap
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class TrainingLogicTest {
    private val catalog = generateSequence(File("").absoluteFile) { it.parentFile }
        .map { File(it, "content/training/foundation-core.tc1") }.first { it.exists() }

    @Test fun decodesEveryShippedExerciseWithItsOwnText() {
        val exercises = catalog.readLines().filter { it.isNotBlank() }.map(::decodeExercise)
        assertEquals(16, exercises.size)
        assertEquals(exercises.size, exercises.map { it.contentId }.toSet().size)
        assertEquals(exercises.size, exercises.map { it.instruction }.toSet().size)
        exercises.forEach {
            assertTrue(it.contentId, it.hints.size in 1..5)
            assertTrue(it.contentId, it.explanation.isNotBlank() && it.why.isNotBlank())
            assertTrue(it.contentId, it.solution.first() in it.acceptable)
        }
        val sequence = exercises.first { it.task == TaskType.CalculateSequence }
        assertEquals(listOf("d4d8", "a8d8", "d1d8"), sequence.solution)
        assertEquals(2, sequence.playerMoveCount)
    }

    @Test fun decodesNonAsciiTextAsUtf8() {
        fun hex(text: String) = text.toByteArray(Charsets.UTF_8).joinToString("") { "%02x".format(it) }
        val parts = catalog.readLines().first().split('|').toMutableList()
        val key = parts.indexOf(hex("instruction"))
        parts[key + 1] = hex("Spot the threat — ♞ on f2…")
        assertEquals("Spot the threat — ♞ on f2…", decodeExercise(parts.joinToString("|")).instruction)
    }

    @Test fun formatsMoveLinesForEitherSideToMove() {
        assertEquals("1. Qd8+ Rxd8 2. Rxd8#", formatLine("r5k1/5ppp/8/8/3Q4/8/5PPP/3R2K1 w - - 0 1", listOf("Qd8+", "Rxd8", "Rxd8#")))
        assertEquals("2... Qh4#", formatLine("rnbqkbnr/pppp1ppp/8/4p3/6P1/5P2/PPPPP2P/RNBQKBNR b KQkq g3 0 2", listOf("Qh4#")))
        assertEquals("2... Qh4 3. g3", formatLine("x b - - 0 2", listOf("Qh4", "g3")))
    }

    private val start = ChessPosition(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", true, false, GameStatus.Ongoing,
        listOf(LegalMove("g1f3", "Nf3"), LegalMove("g1h3", "Nh3"), LegalMove("e2e4", "e4"))
    )

    @Test fun tapSelectsMovesAndReselects() {
        assertEquals(TapResult.Select("g1"), resolveTap(start, null, "g1"))
        assertEquals(TapResult.Clear, resolveTap(start, null, "g8"))            // opponent piece
        assertEquals(TapResult.Clear, resolveTap(start, null, "a1"))            // own piece, no moves
        assertEquals(TapResult.Move(listOf(LegalMove("g1f3", "Nf3"))), resolveTap(start, "g1", "f3"))
        assertEquals(TapResult.Select("e2"), resolveTap(start, "g1", "e2"))     // switch piece
        assertEquals(TapResult.Clear, resolveTap(start, "g1", "g1"))            // tap again to deselect
    }

    @Test fun promotionOffersEveryPiece() {
        val position = ChessPosition("4k3/P7/8/8/8/8/8/4K3 w - - 0 1", true, false, GameStatus.Ongoing,
            "qrbn".map { LegalMove("a7a8$it", "a8=${it.uppercaseChar()}") })
        val result = resolveTap(position, "a7", "a8") as TapResult.Move
        assertEquals(4, result.candidates.size)
        assertEquals("e1", position.kingSquare(true))
    }
}
