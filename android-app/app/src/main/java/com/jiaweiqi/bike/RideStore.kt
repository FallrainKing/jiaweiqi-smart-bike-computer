package com.jiaweiqi.bike

import android.location.Location
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

// Ride persistence: one JSON file per ride (full track) + an index file with
// summaries for the history list. Everything lives under <app-external>/rides.
object RideStore {

    data class Summary(
        val id: String,
        val startTs: Long,
        val distanceM: Double,
        val durationS: Long,
        val avgKmh: Double,
        val maxKmh: Double,
        val points: Int
    )

    fun ridesDir(base: File): File = File(base, "rides").apply { mkdirs() }

    private fun indexFile(base: File): File = File(ridesDir(base), "index.json")

    fun list(base: File): List<Summary> {
        val f = indexFile(base)
        if (!f.exists()) return emptyList()
        return try {
            val arr = JSONArray(f.readText())
            (0 until arr.length()).map { i ->
                val o = arr.getJSONObject(i)
                Summary(
                    o.getString("id"),
                    o.getLong("startTs"),
                    o.getDouble("distanceM"),
                    o.getLong("durationS"),
                    o.getDouble("avgKmh"),
                    o.getDouble("maxKmh"),
                    o.getInt("points")
                )
            }.sortedByDescending { it.startTs }
        } catch (e: Exception) {
            emptyList()
        }
    }

    fun saveRide(
        base: File,
        points: List<Location>,
        startTs: Long,
        maxKmh: Double,
        distanceOverrideM: Double? = null,
        durationOverrideS: Long? = null
    ): Summary? {
        if (points.isEmpty()) return null
        val dir = ridesDir(base)
        var distanceM = 0.0
        for (i in 1 until points.size) {
            val d = points[i - 1].distanceTo(points[i]).toDouble()
            if (d < 100.0) distanceM += d
        }
        if (distanceOverrideM != null) distanceM = distanceOverrideM
        val durationS = durationOverrideS ?: ((points.last().time - points.first().time) / 1000)
        val avgKmh = if (durationS > 0) distanceM / 1000.0 / (durationS / 3600.0) else 0.0
        val id = "ride_$startTs"

        // Full track file.
        val arr = JSONArray()
        for (p in points) {
            arr.put(
                JSONObject()
                    .put("t", p.time)
                    .put("lat", p.latitude)
                    .put("lon", p.longitude)
                    .put("ele", p.altitude)
                    .put("spd", p.speed)
            )
        }
        File(dir, "$id.json").writeText(arr.toString())

        // Update index.
        val list = list(base).toMutableList()
        list.add(
            Summary(
                id, startTs, distanceM, durationS, avgKmh, maxKmh, points.size
            )
        )
        val idx = JSONArray()
        for (s in list) {
            idx.put(
                JSONObject()
                    .put("id", s.id)
                    .put("startTs", s.startTs)
                    .put("distanceM", s.distanceM)
                    .put("durationS", s.durationS)
                    .put("avgKmh", s.avgKmh)
                    .put("maxKmh", s.maxKmh)
                    .put("points", s.points)
            )
        }
        indexFile(base).writeText(idx.toString())
        return Summary(id, startTs, distanceM, durationS, avgKmh, maxKmh, points.size)
    }

    fun delete(base: File, id: String) {
        File(ridesDir(base), "$id.json").delete()
        val list = list(base).filter { it.id != id }
        val idx = JSONArray()
        for (s in list) {
            idx.put(
                JSONObject()
                    .put("id", s.id)
                    .put("startTs", s.startTs)
                    .put("distanceM", s.distanceM)
                    .put("durationS", s.durationS)
                    .put("avgKmh", s.avgKmh)
                    .put("maxKmh", s.maxKmh)
                    .put("points", s.points)
            )
        }
        indexFile(base).writeText(idx.toString())
    }

    fun loadPoints(base: File, id: String): List<Location> {
        val f = File(ridesDir(base), "$id.json")
        if (!f.exists()) return emptyList()
        val out = mutableListOf<Location>()
        return try {
            val arr = JSONArray(f.readText())
            for (i in 0 until arr.length()) {
                val o = arr.getJSONObject(i)
                val loc = Location("replay")
                loc.latitude = o.getDouble("lat")
                loc.longitude = o.getDouble("lon")
                loc.altitude = o.getDouble("ele")
                loc.speed = o.getDouble("spd").toFloat()
                loc.time = o.getLong("t")
                out.add(loc)
            }
            out
        } catch (e: Exception) {
            emptyList()
        }
    }

    fun exportGpx(base: File, id: String, outFile: File): Boolean {
        val pts = loadPoints(base, id)
        if (pts.isEmpty()) return false
        outFile.bufferedWriter().use { w ->
            w.appendLine("""<?xml version="1.0" encoding="UTF-8"?>""")
            w.appendLine("""<gpx version="1.1" creator="JiaweiqiBike">""")
            w.appendLine("<trk><name>ride</name><trkseg>")
            for (p in pts) {
                val iso = java.text.SimpleDateFormat(
                    "yyyy-MM-dd'T'HH:mm:ss'Z'", java.util.Locale.US
                ).apply { timeZone = java.util.TimeZone.getTimeZone("UTC") }.format(java.util.Date(p.time))
                w.appendLine(
                    "<trkpt lat=\"${p.latitude}\" lon=\"${p.longitude}\">" +
                        "<ele>${p.altitude}</ele><time>$iso</time></trkpt>"
                )
            }
            w.appendLine("</trkseg></trk></gpx>")
        }
        return true
    }
}
