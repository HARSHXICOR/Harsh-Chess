package com.chesscoach.android.ui

import android.os.Build
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext

private val Light = lightColorScheme(
    primary = Color(0xFF6B4A2B), onPrimary = Color.White,
    primaryContainer = Color(0xFFF3DFC8), onPrimaryContainer = Color(0xFF2A1705),
    secondary = Color(0xFF4F6B3A), secondaryContainer = Color(0xFFDCEBC9), onSecondaryContainer = Color(0xFF14230A),
    surface = Color(0xFFFFFBF7), surfaceVariant = Color(0xFFF1E6DA), onSurfaceVariant = Color(0xFF52463B)
)

private val Dark = darkColorScheme(
    primary = Color(0xFFE5C19E), onPrimary = Color(0xFF3F2A14),
    primaryContainer = Color(0xFF574029), onPrimaryContainer = Color(0xFFF3DFC8),
    secondary = Color(0xFFB9D0A3), secondaryContainer = Color(0xFF384E28), onSecondaryContainer = Color(0xFFDCEBC9),
    surfaceVariant = Color(0xFF4A3F35), onSurfaceVariant = Color(0xFFD6C6B6)
)

/** Follows the system light/dark setting and uses wallpaper colours on Android 12+. */
@Composable
fun ChessCoachTheme(content: @Composable () -> Unit) {
    val dark = isSystemInDarkTheme()
    val context = LocalContext.current
    val colors = when {
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.S -> if (dark) dynamicDarkColorScheme(context) else dynamicLightColorScheme(context)
        dark -> Dark
        else -> Light
    }
    MaterialTheme(colorScheme = colors, content = content)
}
