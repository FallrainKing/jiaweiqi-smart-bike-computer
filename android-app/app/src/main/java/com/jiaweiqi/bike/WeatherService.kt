package com.jiaweiqi.bike

import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

data class WeatherNow(
    val tempC: Double,
    val windKmh: Double,
    val code: Int,
    val description: String,
    val precipitationProbability: Int,
    val severe: Boolean
)

object WeatherService {

    fun fetch(lat: Double, lon: Double): WeatherNow? {
        val url = "https://api.open-meteo.com/v1/forecast?latitude=$lat&longitude=$lon" +
            "&current=temperature_2m,weather_code,wind_speed_10m" +
            "&hourly=precipitation_probability,weather_code&forecast_days=1&timezone=auto"
        val text = httpGet(url) ?: return null
        return try {
            val root = JSONObject(text)
            val current = root.getJSONObject("current")
            val temp = current.getDouble("temperature_2m")
            val wind = current.getDouble("wind_speed_10m")
            val code = current.getInt("weather_code")

            var probability = 0
            var worstCode = code
            val hourly = root.optJSONObject("hourly")
            val times = hourly?.optJSONArray("time")
            val probs = hourly?.optJSONArray("precipitation_probability")
            val codes = hourly?.optJSONArray("weather_code")
            if (times != null && probs != null) {
                val fmt = SimpleDateFormat("yyyy-MM-dd'T'HH:mm", Locale.US)
                val now = System.currentTimeMillis()
                val end = now + 3 * 60 * 60 * 1000L
                for (i in 0 until times.length()) {
                    val t = try { fmt.parse(times.getString(i))?.time ?: continue } catch (_: Exception) { continue }
                    if (t < now - 30 * 60 * 1000L || t > end) continue
                    probability = maxOf(probability, probs.optInt(i, 0))
                    if (codes != null) {
                        val c = codes.optInt(i, code)
                        if (severityRank(c) > severityRank(worstCode)) worstCode = c
                    }
                }
            }

            val description = weatherText(code)
            val severe = probability >= 55 || isSevereCode(code) || isSevereCode(worstCode) ||
                temp >= 35.0 || temp <= 0.0 || wind >= 40.0
            WeatherNow(temp, wind, code, description, probability, severe)
        } catch (_: Exception) {
            null
        }
    }

    fun weatherText(code: Int): String = when (code) {
        0 -> "晴"
        in 1..3 -> "多云"
        45, 48 -> "有雾"
        in 51..67 -> "有雨"
        in 71..77 -> "有雪"
        in 80..82 -> "有阵雨"
        in 95..99 -> "有雷雨"
        else -> "天气多变"
    }

    private fun isSevereCode(code: Int): Boolean =
        code in 51..67 || code in 71..77 || code in 80..82 || code in 95..99

    private fun severityRank(code: Int): Int = when (code) {
        in 95..99 -> 5
        in 80..82 -> 4
        in 71..77 -> 3
        in 51..67 -> 2
        45, 48 -> 1
        else -> 0
    }

    private fun httpGet(urlText: String): String? {
        var conn: HttpURLConnection? = null
        return try {
            conn = URL(urlText).openConnection() as HttpURLConnection
            conn.requestMethod = "GET"
            conn.connectTimeout = 8000
            conn.readTimeout = 12000
            conn.setRequestProperty("User-Agent", "JiaweiqiBike/2.0 (Android)")
            conn.setRequestProperty("Accept", "application/json")
            val code = conn.responseCode
            val stream = if (code in 200..299) conn.inputStream else conn.errorStream
            val body = stream?.bufferedReader(Charsets.UTF_8)?.use { it.readText() }
            if (code in 200..299) body else null
        } catch (_: Exception) {
            null
        } finally {
            conn?.disconnect()
        }
    }
}
