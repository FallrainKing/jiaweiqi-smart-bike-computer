package com.jiaweiqi.bike

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.app.AlertDialog
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Bundle
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import org.eclipse.paho.client.mqttv3.MqttClient
import org.eclipse.paho.client.mqttv3.MqttConnectOptions
import org.eclipse.paho.client.mqttv3.MqttMessage
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence
import org.json.JSONObject
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.max
import kotlin.math.roundToInt

class MainActivity : Activity() {

    // ---- views ----
    private lateinit var statusChip: TextView
    private lateinit var connectStateText: TextView
    private lateinit var topicEdit: EditText
    private lateinit var autoConnectCheck: CheckBox
    private lateinit var msgEdit: EditText
    private lateinit var rideSpeedText: TextView
    private lateinit var rideDistText: TextView
    private lateinit var rideAltText: TextView
    private lateinit var rideGpsText: TextView
    private lateinit var rideToggleBtn: Button
    private lateinit var historyList: LinearLayout
    private lateinit var historySummary: TextView
    private val tabs = mutableListOf<TextView>()
    private val pages = mutableListOf<View>()

    // ---- mqtt ----
    private var mqtt: MqttClient? = null

    // ---- gps / ride session ----
    private val fixes = mutableListOf<Location>()
    private var totalDistanceM = 0.0
    private var maxSpeedKmh = 0.0
    private var recording = false
    private var rideStartTs = 0L

    private val prefs by lazy { getSharedPreferences("jiaweiqi", MODE_PRIVATE) }
    private val storageDir: File by lazy { getExternalFilesDir(null) ?: filesDir }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        statusChip = findViewById(R.id.statusChip)
        connectStateText = findViewById(R.id.connectStateText)
        topicEdit = findViewById(R.id.topicEdit)
        autoConnectCheck = findViewById(R.id.autoConnectCheck)
        msgEdit = findViewById(R.id.msgEdit)
        rideSpeedText = findViewById(R.id.rideSpeedText)
        rideDistText = findViewById(R.id.rideDistText)
        rideAltText = findViewById(R.id.rideAltText)
        rideGpsText = findViewById(R.id.rideGpsText)
        rideToggleBtn = findViewById(R.id.rideToggleBtn)
        historyList = findViewById(R.id.historyList)
        historySummary = findViewById(R.id.historySummary)

        tabs.add(findViewById(R.id.tabConnect))
        tabs.add(findViewById(R.id.tabRide))
        tabs.add(findViewById(R.id.tabHistory))
        pages.add(findViewById(R.id.pageConnect))
        pages.add(findViewById(R.id.pageRide))
        pages.add(findViewById(R.id.pageHistory))

        for (i in tabs.indices) {
            tabs[i].setOnClickListener { showTab(i) }
        }
        showTab(0)

        // Restore persisted state.
        topicEdit.setText(prefs.getString("mqtt_topic", ""))
        autoConnectCheck.isChecked = prefs.getBoolean("auto_connect", true)

        findViewById<Button>(R.id.connectBtn).setOnClickListener { connectMqtt() }
        findViewById<Button>(R.id.weatherBtn).setOnClickListener { Thread { fetchWeather() }.start() }
        findViewById<Button>(R.id.sendBtn).setOnClickListener { sendNotify() }
        rideToggleBtn.setOnClickListener { toggleRide() }

        refreshHistory()

        requestPermissions(arrayOf(Manifest.permission.ACCESS_FINE_LOCATION), 1)
    }

    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray
    ) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 1 && grantResults.isNotEmpty() &&
            grantResults[0] == PackageManager.PERMISSION_GRANTED
        ) {
            startGps()
        }
    }

    // ---- tabs -------------------------------------------------------------

    private fun showTab(index: Int) {
        for (i in pages.indices) {
            pages[i].visibility = if (i == index) View.VISIBLE else View.GONE
            val active = i == index
            tabs[i].setTextColor(if (active) Color.parseColor("#4C8DFF") else Color.parseColor("#9AA7B8"))
            tabs[i].setTypeface(null, if (active) Typeface.BOLD else Typeface.NORMAL)
        }
        if (index == 2) refreshHistory()
    }

    private fun setChip(text: String, colorHex: String) {
        runOnUiThread {
            statusChip.text = text
            val bg = GradientDrawable().apply {
                setColor(Color.parseColor(colorHex))
                cornerRadius = 20f
            }
            statusChip.background = bg
            statusChip.setTextColor(Color.WHITE)
        }
    }

    // ---- mqtt -------------------------------------------------------------

    private fun connectMqtt() {
        val topic = topicEdit.text.toString().trim()
        if (topic.isEmpty()) {
            toast("先填写码表主题")
            return
        }
        prefs.edit().putString("mqtt_topic", topic)
            .putBoolean("auto_connect", autoConnectCheck.isChecked).apply()
        setChip("连接中…", "#B8860B")
        Thread {
            try {
                val client = MqttClient(
                    "tcp://broker.emqx.io:1883",
                    "jiaweiqi-app-" + System.currentTimeMillis() % 100000,
                    MemoryPersistence()
                )
                val opts = MqttConnectOptions().apply {
                    isAutomaticReconnect = true
                    keepAliveInterval = 15
                    connectionTimeout = 10
                }
                client.connect(opts)
                mqtt = client
                setChip("已连接 ✓", "#2E7D32")
                setStateText("MQTT 已连接\n码表主题: $topic")
                toast("已连接，可以推送了")
            } catch (e: Exception) {
                setChip("连接失败", "#B03A3A")
                setStateText("MQTT 连接失败: ${e.message}\n检查网络后重试")
            }
        }.start()
    }

    private fun publishJson(json: JSONObject) {
        val client = mqtt ?: return
        try {
            val message = MqttMessage(json.toString().toByteArray()).apply { qos = 1 }
            client.publish(topicEdit.text.toString().trim(), message)
        } catch (e: Exception) {
            runOnUiThread { setStateText("推送失败: ${e.message}") }
        }
    }

    private fun sendNotify() {
        val text = msgEdit.text.toString().trim()
        if (text.isEmpty()) {
            toast("先输入通知内容")
            return
        }
        publishJson(
            JSONObject()
                .put("type", "notify")
                .put("title", "码表消息")
                .put("body", text)
        )
        toast("已推送")
    }

    private fun fetchWeather() {
        val loc = fixes.lastOrNull()
        if (loc == null) {
            runOnUiThread { toast("还没有 GPS 定位") }
            return
        }
        try {
            val url = URL(
                "https://api.open-meteo.com/v1/forecast?latitude=${loc.latitude}" +
                    "&longitude=${loc.longitude}&current=temperature_2m,weather_code,wind_speed_10m"
            )
            val conn = url.openConnection() as HttpURLConnection
            conn.connectTimeout = 8000
            conn.readTimeout = 8000
            val body = conn.inputStream.bufferedReader().readText()
            conn.disconnect()
            val current = JSONObject(body).getJSONObject("current")
            val temp = current.getDouble("temperature_2m")
            val wind = current.getDouble("wind_speed_10m")
            val desc = weatherText(current.getInt("weather_code"))
            publishJson(
                JSONObject()
                    .put("type", "weather")
                    .put("line1", "气温 %.0f°C · 风速 %.0f km/h".format(temp, wind))
                    .put("line2", desc)
            )
            runOnUiThread { toast("天气已推送: $desc") }
        } catch (e: Exception) {
            runOnUiThread { toast("天气获取失败: ${e.message}") }
        }
    }

    private fun weatherText(code: Int): String = when (code) {
        0 -> "晴，适合骑行"
        in 1..3 -> "多云"
        45, 48 -> "有雾，注意安全"
        in 51..67 -> "有降雨，注意避雨"
        in 71..77 -> "有降雪"
        in 80..82 -> "阵雨，建议避雨"
        in 95..99 -> "雷雨，建议立即避雨"
        else -> "天气多变，留意路况"
    }

    // ---- gps + ride session -----------------------------------------------

    @SuppressLint("MissingPermission")
    private fun startGps() {
        val lm = getSystemService(LOCATION_SERVICE) as LocationManager
        lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 3000L, 0f, locationListener)
    }

    private val locationListener = LocationListener { loc -> onFix(loc) }

    @Synchronized
    private fun onFix(loc: Location) {
        fixes.lastOrNull()?.let { prev ->
            val d = prev.distanceTo(loc).toDouble()
            if (d < 100.0) totalDistanceM += d
        }
        fixes.add(loc)
        val speedKmh = loc.speed * 3.6
        if (recording && speedKmh > maxSpeedKmh) maxSpeedKmh = speedKmh
        val odoKm = totalDistanceM / 1000.0

        runOnUiThread {
            rideSpeedText.text = String.format(Locale.US, "%.1f", speedKmh)
            rideDistText.text = String.format(Locale.US, "%.2f km", odoKm)
            rideAltText.text = String.format(Locale.US, "%.0f m", loc.altitude)
            rideGpsText.text = String.format(
                Locale.US, "轨迹点 %d · 纬度 %.5f 经度 %.5f", fixes.size, loc.latitude, loc.longitude
            )
        }

        publishJson(
            JSONObject()
                .put("type", "ride")
                .put("speed", (speedKmh * 10).roundToInt() / 10.0)
                .put("odo", (odoKm * 10).roundToInt() / 10.0)
                .put("lat", loc.latitude)
                .put("lon", loc.longitude)
                .put("ele", loc.altitude)
        )
    }

    private fun toggleRide() {
        if (!recording) {
            if (fixes.isEmpty()) {
                toast("还没有 GPS 定位，稍等几秒")
                return
            }
            recording = true
            rideStartTs = System.currentTimeMillis()
            maxSpeedKmh = 0.0
            rideToggleBtn.text = "结束骑行"
            rideToggleBtn.backgroundTintList = android.content.res.ColorStateList.valueOf(
                Color.parseColor("#B03A3A")
            )
            window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            toast("骑行录制开始，屏幕保持常亮")
        } else {
            recording = false
            rideToggleBtn.text = "开始骑行"
            rideToggleBtn.backgroundTintList = android.content.res.ColorStateList.valueOf(
                Color.parseColor("#34C77B")
            )
            window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            val durationS = (System.currentTimeMillis() - rideStartTs) / 1000
            val distanceM = totalDistanceM
            val avg = if (durationS > 0) distanceM / 1000.0 / (durationS / 3600.0) else 0.0
            val summary = RideStore.saveRide(
                storageDir, fixes.toList(), rideStartTs, maxSpeedKmh
            )
            val text = if (summary != null) {
                String.format(
                    Locale.US,
                    "骑行结束\n里程 %.2f km\n用时 %02d:%02d:%02d\n均速 %.1f km/h · 最高 %.1f km/h\n轨迹点 %d 已保存",
                    summary.distanceM / 1000.0,
                    durationS / 3600, (durationS / 60) % 60, durationS % 60,
                    summary.avgKmh, summary.maxKmh, summary.points
                )
            } else {
                "本次没有记录到轨迹点"
            }
            AlertDialog.Builder(this)
                .setTitle("骑行摘要")
                .setMessage(text)
                .setPositiveButton("好的", null)
                .show()
        }
    }

    // ---- history ----------------------------------------------------------

    private fun refreshHistory() {
        historyList.removeAllViews()
        val rides = RideStore.list(storageDir)
        val totalKm = rides.sumOf { it.distanceM } / 1000.0
        historySummary.text = String.format(Locale.US, "共 %d 次 · 累计 %.1f km", rides.size, totalKm)
        if (rides.isEmpty()) {
            val empty = TextView(this).apply {
                text = "还没有骑行记录\n去「骑行」页点「开始骑行」"
                setTextColor(Color.parseColor("#5A6472"))
                textSize = 13f
                setPadding(0, 24, 0, 0)
            }
            historyList.addView(empty)
            return
        }
        val df = SimpleDateFormat("MM-dd HH:mm", Locale.getDefault())
        for (r in rides) {
            val row = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                background = roundRect("#161C26", 12f)
                setPadding(32, 24, 32, 24)
                val m = 24
                (layoutParams as? LinearLayout.LayoutParams)?.setMargins(0, m / 2, 0, m / 2)
            }
            val title = TextView(this).apply {
                text = df.format(Date(r.startTs)) + "  ·  " + String.format(
                    Locale.US, "%.2f km", r.distanceM / 1000.0
                )
                setTextColor(Color.parseColor("#F2F5FA"))
                textSize = 15f
                setTypeface(null, Typeface.BOLD)
            }
            val sub = TextView(this).apply {
                text = String.format(
                    Locale.US, "用时 %02d:%02d:%02d · 均速 %.1f · 最高 %.1f km/h · %d 点",
                    r.durationS / 3600, (r.durationS / 60) % 60, r.durationS % 60,
                    r.avgKmh, r.maxKmh, r.points
                )
                setTextColor(Color.parseColor("#9AA7B8"))
                textSize = 12f
                setPadding(0, 6, 0, 0)
            }
            row.addView(title)
            row.addView(sub)
            row.setOnClickListener { showRideDetail(r.id, df.format(Date(r.startTs))) }
            historyList.addView(row)
        }
    }

    private fun showRideDetail(id: String, dateText: String) {
        val rides = RideStore.list(storageDir)
        val r = rides.firstOrNull { it.id == id } ?: return
        val msg = String.format(
            Locale.US,
            "日期: %s\n里程: %.2f km\n用时: %02d:%02d:%02d\n均速: %.1f km/h\n最高: %.1f km/h\n轨迹点: %d",
            dateText, r.distanceM / 1000.0,
            r.durationS / 3600, (r.durationS / 60) % 60, r.durationS % 60,
            r.avgKmh, r.maxKmh, r.points
        )
        val exportBtnText = "导出 GPX"
        AlertDialog.Builder(this)
            .setTitle("骑行详情")
            .setMessage(msg)
            .setPositiveButton(exportBtnText) { _, _ ->
                val out = File(storageDir, "$id.gpx")
                if (RideStore.exportGpx(storageDir, id, out)) {
                    toast("已导出: ${out.absolutePath}")
                } else {
                    toast("导出失败")
                }
            }
            .setNeutralButton("删除") { _, _ ->
                RideStore.delete(storageDir, id)
                refreshHistory()
                toast("已删除")
            }
            .setNegativeButton("关闭", null)
            .show()
    }

    // ---- misc ui helpers --------------------------------------------------

    private fun roundRect(colorHex: String, radius: Float): GradientDrawable =
        GradientDrawable().apply {
            setColor(Color.parseColor(colorHex))
            cornerRadius = radius
        }

    private fun setStateText(text: String) {
        runOnUiThread { connectStateText.text = text }
    }

    private fun toast(text: String) {
        runOnUiThread { Toast.makeText(this, text, Toast.LENGTH_SHORT).show() }
    }
}
