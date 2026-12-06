package com.jiaweiqi.bike

import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.sqrt

data class LatLon(val lat: Double, val lon: Double)

data class NearbyPlace(
    val name: String,
    val lat: Double,
    val lon: Double,
    val distanceM: Double
)

data class RouteStep(
    val location: LatLon,
    val type: String,
    val modifier: String,
    val road: String,
    val instruction: String,
    val action: String,
    var alongM: Double = 0.0
)

data class NavRoute(
    val distanceM: Double,
    val durationS: Double,
    val geometry: List<LatLon>,
    val steps: List<RouteStep>
)

data class NavGuidance(
    val instruction: String,
    val action: String,
    val road: String,
    val distanceM: Double,
    val remainM: Double,
    val arrived: Boolean
)

object NavService {

    private const val FOSSGIS_CYCLING =
        "https://routing.openstreetmap.de/routed-bike/route/v1/driving/"
    private const val OSRM_FALLBACK = "https://router.project-osrm.org/route/v1/driving/"
    private const val OVERPASS = "https://overpass-api.de/api/interpreter"
    private const val OVERPASS_FALLBACK = "https://overpass.kumi.systems/api/interpreter"

    fun searchNearby(
        lat: Double,
        lon: Double,
        radiusM: Int = 3000,
        sheltersOnly: Boolean = false
    ): NearbyPlace? {
        val query = """
            [out:json][timeout:15];
            (
              node["amenity"~"cafe|restaurant|fast_food"](around:$radiusM,$lat,$lon);
              way["amenity"~"cafe|restaurant|fast_food"](around:$radiusM,$lat,$lon);
              node["amenity"="shelter"](around:$radiusM,$lat,$lon);
              way["amenity"="shelter"](around:$radiusM,$lat,$lon);
              node["shelter"="yes"](around:$radiusM,$lat,$lon);
              node["highway"="bus_stop"]["shelter"="yes"](around:$radiusM,$lat,$lon);
              node["shop"="bicycle"](around:$radiusM,$lat,$lon);
              way["shop"="bicycle"](around:$radiusM,$lat,$lon);
            );
            out center 40;
        """.trimIndent()
        val body = "data=" + URLEncoder.encode(query, "UTF-8")
        val response = fetchOverpass(body) ?: return null

        return try {
            val elements = JSONObject(response).optJSONArray("elements") ?: return null
            val places = mutableListOf<NearbyPlace>()
            for (i in 0 until elements.length()) {
                val element = elements.optJSONObject(i) ?: continue
                val center = element.optJSONObject("center")
                val pLat = element.optDouble(
                    "lat",
                    center?.optDouble("lat", Double.NaN) ?: Double.NaN
                )
                val pLon = element.optDouble(
                    "lon",
                    center?.optDouble("lon", Double.NaN) ?: Double.NaN
                )
                if (pLat.isNaN() || pLon.isNaN()) continue
                val tags = element.optJSONObject("tags")
                val isShelter = tags?.optString("amenity") == "shelter" ||
                    tags?.optString("shelter") == "yes"
                if (sheltersOnly && !isShelter) continue
                val rawName = tags?.optString("name")?.takeIf { it.isNotBlank() }
                val name = rawName ?: placeFallbackName(tags)
                places.add(NearbyPlace(name, pLat, pLon, haversine(lat, lon, pLat, pLon)))
            }
            places.sortedBy { it.distanceM }.firstOrNull()
        } catch (_: Exception) {
            null
        }
    }

    fun searchShelter(lat: Double, lon: Double, radiusM: Int = 5000): NearbyPlace? =
        searchNearby(lat, lon, radiusM, sheltersOnly = true)

    fun fetchRoute(
        fromLat: Double,
        fromLon: Double,
        toLat: Double,
        toLon: Double
    ): NavRoute? {
        val coordinates = "$fromLon,$fromLat;$toLon,$toLat"
        val query = "?overview=full&geometries=geojson&steps=true&annotations=false"
        for (base in listOf(FOSSGIS_CYCLING, OSRM_FALLBACK)) {
            fetchRouteFrom("$base$coordinates$query")?.let { return it }
        }
        return null
    }

    private fun fetchOverpass(body: String): String? {
        for (endpoint in listOf(OVERPASS, OVERPASS_FALLBACK)) {
            val response = http(
                endpoint,
                "POST",
                body,
                "application/x-www-form-urlencoded; charset=UTF-8",
                readTimeoutMs = 7000
            )
            if (!response.isNullOrBlank()) return response
        }
        return null
    }

    private fun fetchRouteFrom(url: String): NavRoute? {
        val response = http(url, "GET", null, null) ?: return null
        return try {
            val root = JSONObject(response)
            if (root.optString("code") != "Ok") return null
            val route = root.optJSONArray("routes")?.optJSONObject(0) ?: return null
            val coordinates = route.optJSONObject("geometry")
                ?.optJSONArray("coordinates") ?: return null
            val geometry = (0 until coordinates.length()).map { i ->
                val pair = coordinates.getJSONArray(i)
                LatLon(pair.getDouble(1), pair.getDouble(0))
            }
            if (geometry.size < 2) return null

            val steps = mutableListOf<RouteStep>()
            val jsonSteps = route.optJSONArray("legs")
                ?.optJSONObject(0)?.optJSONArray("steps")
            if (jsonSteps != null) {
                for (i in 0 until jsonSteps.length()) {
                    val step = jsonSteps.optJSONObject(i) ?: continue
                    val maneuver = step.optJSONObject("maneuver") ?: continue
                    val location = maneuver.optJSONArray("location") ?: continue
                    val type = maneuver.optString("type")
                    val modifier = maneuver.optString("modifier")
                    val road = step.optString("name")
                    val instruction = instructionFor(type, modifier)
                    steps.add(
                        RouteStep(
                            LatLon(location.getDouble(1), location.getDouble(0)),
                            type,
                            modifier,
                            road,
                            instruction.first,
                            instruction.second
                        )
                    )
                }
            }

            val result = NavRoute(
                route.optDouble("distance", 0.0),
                route.optDouble("duration", 0.0),
                geometry,
                steps
            )
            for (step in result.steps) {
                step.alongM = pointAlong(result.geometry, step.location).first
            }
            result
        } catch (_: Exception) {
            null
        }
    }

    fun guidance(route: NavRoute, lat: Double, lon: Double): NavGuidance {
        val projection = pointAlong(route.geometry, LatLon(lat, lon))
        val traveled = projection.first
        val remain = max(0.0, route.distanceM - traveled)
        val next = route.steps.firstOrNull { it.type != "arrive" && it.alongM > traveled + 8.0 }
            ?: route.steps.lastOrNull { it.type == "arrive" }
            ?: route.steps.lastOrNull()

        if (remain < 20.0 || next == null) {
            return NavGuidance("到达目的地", "arrive", "", 0.0, remain, true)
        }
        val distance = max(0.0, next.alongM - traveled)
        if (next.type == "arrive" && distance > 15.0) {
            return NavGuidance("继续直行", "straight", next.road, distance, remain, false)
        }
        if (next.type == "arrive" && distance < 12.0) {
            return NavGuidance("到达目的地", "arrive", "", 0.0, remain, true)
        }
        return NavGuidance(
            next.instruction,
            next.action,
            next.road,
            distance,
            remain,
            false
        )
    }

    fun distanceText(meters: Double): String = when {
        meters >= 1000.0 -> String.format(java.util.Locale.US, "%.1f km", meters / 1000.0)
        else -> "${meters.toInt().coerceAtLeast(0)} m"
    }

    fun shortDistanceText(meters: Double): String = when {
        meters >= 1000.0 -> String.format(java.util.Locale.US, "%.1fkm", meters / 1000.0)
        else -> "${meters.toInt().coerceAtLeast(0)}m"
    }

    private fun instructionFor(type: String, modifier: String): Pair<String, String> {
        val m = modifier.lowercase()
        return when (type) {
            "arrive" -> "到达目的地" to "arrive"
            "depart" -> "出发" to "straight"
            "roundabout", "rotary" -> "进入环岛" to "roundabout"
            else -> when {
                m == "uturn" -> "掉头" to "uturn"
                m.contains("sharp left") -> "向左急转" to "left"
                m.contains("sharp right") -> "向右急转" to "right"
                m.contains("slight left") -> "稍向左" to "left"
                m.contains("slight right") -> "稍向右" to "right"
                m.contains("left") -> "左转" to "left"
                m.contains("right") -> "右转" to "right"
                type == "fork" || type == "end of road" || type == "merge" ->
                    "继续直行" to "straight"
                else -> "直行" to "straight"
            }
        }
    }

    private fun placeFallbackName(tags: JSONObject?): String = when {
        tags?.optString("shelter") == "yes" -> "避雨点"
        tags?.optString("shop") == "bicycle" -> "自行车店"
        tags?.optString("amenity") == "cafe" -> "咖啡店"
        tags?.optString("amenity") == "shelter" -> "避雨点"
        else -> "补给点"
    }

    private fun pointAlong(geometry: List<LatLon>, point: LatLon): Pair<Double, Double> {
        if (geometry.size < 2) return 0.0 to 0.0
        var cumulative = 0.0
        var bestTravel = 0.0
        var bestDistanceSq = Double.MAX_VALUE
        val latRad = Math.toRadians(point.lat)
        for (i in 1 until geometry.size) {
            val a = geometry[i - 1]
            val b = geometry[i]
            val segmentLength = haversine(a.lat, a.lon, b.lat, b.lon)
            val dx = (b.lon - a.lon) * 111320.0 * cos(latRad)
            val dy = (b.lat - a.lat) * 110540.0
            val px = (point.lon - a.lon) * 111320.0 * cos(latRad)
            val py = (point.lat - a.lat) * 110540.0
            val denominator = dx * dx + dy * dy
            val t = if (denominator > 0.0) {
                ((px * dx + py * dy) / denominator).coerceIn(0.0, 1.0)
            } else {
                0.0
            }
            val ex = px - t * dx
            val ey = py - t * dy
            val distanceSq = ex * ex + ey * ey
            if (distanceSq < bestDistanceSq) {
                bestDistanceSq = distanceSq
                bestTravel = cumulative + t * segmentLength
            }
            cumulative += segmentLength
        }
        return bestTravel to sqrt(bestDistanceSq)
    }

    private fun haversine(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
        val earthRadius = 6371000.0
        val dLat = Math.toRadians(lat2 - lat1)
        val dLon = Math.toRadians(lon2 - lon1)
        val a = kotlin.math.sin(dLat / 2) * kotlin.math.sin(dLat / 2) +
            cos(Math.toRadians(lat1)) * cos(Math.toRadians(lat2)) *
            kotlin.math.sin(dLon / 2) * kotlin.math.sin(dLon / 2)
        return earthRadius * 2 * kotlin.math.atan2(sqrt(a), sqrt(1 - a))
    }

    private fun http(
        urlText: String,
        method: String,
        body: String?,
        contentType: String?,
        readTimeoutMs: Int = 18000
    ): String? {
        var conn: HttpURLConnection? = null
        return try {
            conn = URL(urlText).openConnection() as HttpURLConnection
            conn.requestMethod = method
            conn.connectTimeout = 8000
            conn.readTimeout = readTimeoutMs
            conn.setRequestProperty("User-Agent", "JiaweiqiBike/2.0 (Android)")
            conn.setRequestProperty("Accept", "application/json")
            if (body != null) {
                conn.doOutput = true
                conn.setRequestProperty(
                    "Content-Type",
                    contentType ?: "application/json; charset=utf-8"
                )
                conn.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            }
            val code = conn.responseCode
            val stream = if (code in 200..299) conn.inputStream else conn.errorStream
            val text = stream?.bufferedReader(Charsets.UTF_8)?.use { it.readText() }
            if (code in 200..299) text else null
        } catch (_: Exception) {
            null
        } finally {
            conn?.disconnect()
        }
    }
}
