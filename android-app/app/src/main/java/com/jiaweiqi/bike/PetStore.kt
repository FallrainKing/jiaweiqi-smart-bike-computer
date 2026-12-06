package com.jiaweiqi.bike

import android.content.SharedPreferences
import kotlin.math.floor

/**
 * App-side mirror of the firmware pet model. The firmware evolves the pet at
 * Lv.3 and Lv.6, using 10 km of lifetime distance per level. Keeping the same
 * thresholds here means the phone page and the bike screen show the same stage.
 */
object PetStore {
    private const val KEY_MOOD = "pet_mood"

    fun mood(prefs: SharedPreferences): Int = prefs.getInt(KEY_MOOD, 70).coerceIn(0, 100)

    fun feed(prefs: SharedPreferences): Int = setMood(prefs, mood(prefs) + 10)

    fun play(prefs: SharedPreferences): Int = setMood(prefs, mood(prefs) + 5)

    fun decay(prefs: SharedPreferences, amount: Int): Int = setMood(prefs, mood(prefs) - amount)

    fun setMood(prefs: SharedPreferences, value: Int): Int {
        val bounded = value.coerceIn(0, 100)
        prefs.edit().putInt(KEY_MOOD, bounded).apply()
        return bounded
    }

    fun level(totalKm: Double): Int = floor(totalKm / 10.0).toInt() + 1

    fun stage(level: Int): Int = when {
        level >= 6 -> 2
        level >= 3 -> 1
        else -> 0
    }

    fun stageName(stage: Int): String = when (stage) {
        2 -> "完全体 · 风仔"
        1 -> "成长期 · 风仔"
        else -> "幼年期 · 苗苗"
    }

    fun emoji(stage: Int): String = when (stage) {
        2 -> "🐉"
        1 -> "🐣"
        else -> "🫧"
    }
}