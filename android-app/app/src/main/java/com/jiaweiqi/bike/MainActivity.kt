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
import android.os.Handler
import android.os.Looper
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.TextView
import android.widget.Toast
import org.eclipse.paho.client.mqttv3.IMqttDeliveryToken
import org.eclipse.paho.client.mqttv3.MqttCallbackExtended
import org.eclipse.paho.client.mqttv3.MqttClient
import org.eclipse.paho.client.mqttv3.MqttConnectOptions
import org.eclipse.paho.client.mqttv3.MqttMessage
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence
import org.json.JSONObject
import java.io.File
import java.net.Inet4Address
import java.net.NetworkInterface
import java.text.SimpleDateFormat
import java.util.Collections
import java.util.Date
import java.util.Locale
import java.util.UUID
import kotlin.math.max
import kotlin.math.roundToInt

private data class NavSession(val route: NavRoute, val destName: String)

class MainActivity : Activity() {

    private lateinit var statusChip: TextView
    private lateinit var connectStateText: TextView
    private lateinit var topicEdit: EditText
    private lateinit var autoConnectCheck: CheckBox
    private lateinit var connectBtn: Button
    private lateinit var modeChatBtn: Button
    private lateinit var modeBikeBtn: Button
    private lateinit var modeHomeBtn: Button
    private lateinit var weatherBtn: Button
    private lateinit var autoWeatherCheck: CheckBox
    private lateinit var msgEdit: EditText
    private lateinit var sendBtn: Button
    private lateinit var agentStatusText: TextView
    private lateinit var agentTokenEdit: EditText
    private lateinit var agentToggleBtn: Button

    private lateinit var rideSpeedText: TextView
    private lateinit var rideDistText: TextView
    private lateinit var rideAltText: TextView
    private lateinit var rideGpsText: TextView
    private lateinit var rideTimeText: TextView
    private lateinit var rideAvgText: TextView
    private lateinit var rideMaxText: TextView
    private lateinit var rideToggleBtn: Button

    private lateinit var navStatusText: TextView
    private lateinit var destLatEdit: EditText
    private lateinit var destLonEdit: EditText
    private lateinit var searchPlaceBtn: Button
    private lateinit var startNavBtn: Button
    private lateinit var stopNavBtn: Button
    private lateinit var navPlaceText: TextView
    private lateinit var navInstructionText: TextView
    private lateinit var navRemainText: TextView

    private lateinit var petEmojiText: TextView
    private lateinit var petLevelText: TextView
    private lateinit var petStageText: TextView
    private lateinit var petMoodText: TextView
    private lateinit var petMoodBar: ProgressBar
    private lateinit var petDistText: TextView
    private lateinit var feedPetBtn: Button
    private lateinit var playPetBtn: Button

    private lateinit var historyList: LinearLayout
    private lateinit var historySummary: TextView

    private val tabs = mutableListOf<TextView>()
    private val pages = mutableListOf<View>()

    private var mqtt: MqttClient? = null
    @Volatile private var mqttConnected = false
    @Volatile private var deviceOnline = false
    @Volatile private var currentTopic = ""
    @Volatile private var topicManual = false
    @Volatile private var deviceMode = ""
    @Volatile private var deviceName = ""
    @Volatile private var connectDetail = "尚未连接"

    private val fixes = mutableListOf<Location>()
    private var lastLocation: Location? = null
    private var lastRideLocation: Location? = null
    private var lastRideFixTime = 0L
    private var lastFixTime = 0L
    private var sessionDistanceM = 0.0
    private var maxSpeedKmh = 0.0
    private var movingMs = 0L
    private var recording = false
    private var rideStartTs = 0L
    private var lastPushMs = 0L

    private var lastWeatherCheckMs = 0L
    private var lastWeatherAlertMs = 0L
    private var weatherFetching = false

    private var nav: NavSession? = null
    private var navRouteBusy = false
    private var lastNavSendMs = 0L

    private var agentBridge: AgentBridge? = null

    private val prefs by lazy { getSharedPreferences("jiaweiqi", MODE_PRIVATE) }
    private val storageDir: File by lazy { getExternalFilesDir(null) ?: filesDir }
    private val mainHandler = Handler(Looper.getMainLooper())

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        statusChip = findViewById(R.id.statusChip)
        connectStateText = findViewById(R.id.connectStateText)
        topicEdit = findViewById(R.id.topicEdit)
        autoConnectCheck = findViewById(R.id.autoConnectCheck)
        connectBtn = findViewById(R.id.connectBtn)
        modeChatBtn = findViewById(R.id.modeChatBtn)
        modeBikeBtn = findViewById(R.id.modeBikeBtn)
        modeHomeBtn = findViewById(R.id.modeHomeBtn)
        weatherBtn = findViewById(R.id.weatherBtn)
        autoWeatherCheck = findViewById(R.id.autoWeatherCheck)
        msgEdit = findViewById(R.id.msgEdit)
        sendBtn = findViewById(R.id.sendBtn)
        agentStatusText = findViewById(R.id.agentStatusText)
        agentTokenEdit = findViewById(R.id.agentTokenEdit)
        agentToggleBtn = findViewById(R.id.agentToggleBtn)

        rideSpeedText = findViewById(R.id.rideSpeedText)
        rideDistText = findViewById(R.id.rideDistText)
        rideAltText = findViewById(R.id.rideAltText)
        rideGpsText = findViewById(R.id.rideGpsText)
        rideTimeText = findViewById(R.id.rideTimeText)
        rideAvgText = findViewById(R.id.rideAvgText)
        rideMaxText = findViewById(R.id.rideMaxText)
        rideToggleBtn = findViewById(R.id.rideToggleBtn)

        navStatusText = findViewById(R.id.navStatusText)
        destLatEdit = findViewById(R.id.destLatEdit)
        destLonEdit = findViewById(R.id.destLonEdit)
        searchPlaceBtn = findViewById(R.id.searchPlaceBtn)
        startNavBtn = findViewById(R.id.startNavBtn)
        stopNavBtn = findViewById(R.id.stopNavBtn)
        navPlaceText = findViewById(R.id.navPlaceText)
        navInstructionText = findViewById(R.id.navInstructionText)
        navRemainText = findViewById(R.id.navRemainText)

        petEmojiText = findViewById(R.id.petEmojiText)
        petLevelText = findViewById(R.id.petLevelText)
        petStageText = findViewById(R.id.petStageText)
        petMoodText = findViewById(R.id.petMoodText)
        petMoodBar = findViewById(R.id.petMoodBar)
        petDistText = findViewById(R.id.petDistText)
        feedPetBtn = findViewById(R.id.feedPetBtn)
        playPetBtn = findViewById(R.id.playPetBtn)

        historyList = findViewById(R.id.historyList)
        historySummary = findViewById(R.id.historySummary)

        tabs.add(findViewById(R.id.tabConnect))
        tabs.add(findViewById(R.id.tabRide))
        tabs.add(findViewById(R.id.tabNav))
        tabs.add(findViewById(R.id.tabPet))
        tabs.add(findViewById(R.id.tabHistory))
        pages.add(findViewById(R.id.pageConnect))
        pages.add(findViewById(R.id.pageRide))
        pages.add(findViewById(R.id.pageNav))
        pages.add(findViewById(R.id.pagePet))
        pages.add(findViewById(R.id.pageHistory))

        for (i in tabs.indices) {
            tabs[i].setOnClickListener { showTab(i) }
        }
        showTab(0)

        topicEdit.setText(prefs.getString("mqtt_topic", ""))
        autoConnectCheck.isChecked = prefs.getBoolean("auto_connect", true)
        autoWeatherCheck.isChecked = prefs.getBoolean("auto_weather", true)
        agentTokenEdit.setText(prefs.getString("agent_token", ""))

        autoConnectCheck.setOnCheckedChangeListener { _, checked ->
            prefs.edit().putBoolean("auto_connect", checked).apply()
        }
        autoWeatherCheck.setOnCheckedChangeListener { _, checked ->
            prefs.edit().putBoolean("auto_weather", checked).apply()
        }
        connectBtn.setOnClickListener { if (mqttConnected) disconnectMqtt() else connectMqtt() }
        modeChatBtn.setOnClickListener { sendMode("chat") }
        modeBikeBtn.setOnClickListener { sendMode("bike") }
        modeHomeBtn.setOnClickListener { sendMode("home") }
        weatherBtn.setOnClickListener { fetchWeatherAndNotify(true) }
        sendBtn.setOnClickListener { sendManualNotify() }
        agentToggleBtn.setOnClickListener { toggleAgentBridge() }
        rideToggleBtn.setOnClickListener { toggleRide() }
        searchPlaceBtn.setOnClickListener { searchNearbyAndNavigate() }
        startNavBtn.setOnClickListener { startNavigationFromFields() }
        stopNavBtn.setOnClickListener { stopNavigation() }
        feedPetBtn.setOnClickListener { petAction(true) }
        playPetBtn.setOnClickListener { petAction(false) }

        refreshHistory()
        updatePetUi()
        updateConnectUi()
        updateAgentUi()
        updateRideUi(null, 0.0)

        if (hasLocationPermission()) {
            startGps()
        } else {
            requestPermissions(
                arrayOf(
                    Manifest.permission.ACCESS_FINE_LOCATION,
                    Manifest.permission.ACCESS_COARSE_LOCATION
                ),
                1
            )
        }

        if (autoConnectCheck.isChecked) {
            mainHandler.postDelayed({ connectMqtt() }, 600)
        }
        if (prefs.getBoolean("agent_auto", false)) {
            mainHandler.postDelayed({ startAgentBridge() }, 900)
        }
    }

    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray
    ) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 1) {
            if (grantResults.isNotEmpty() && grantResults.any { it == PackageManager.PERMISSION_GRANTED }) {
                startGps()
            } else {
                toast("需要定位权限才能记录骑行和推送码表数据")
            }
        }
    }

    override fun onDestroy() {
        super.onDestroy()
        stopAgentBridge(silent = true)
        disconnectMqtt()
        try {
            val lm = getSystemService(LOCATION_SERVICE) as LocationManager
            lm.removeUpdates(locationListener)
        } catch (_: Exception) {
        }
    }

    private fun showTab(index: Int) {
        for (i in pages.indices) {
            pages[i].visibility = if (i == index) View.VISIBLE else View.GONE
            val active = i == index
            tabs[i].setTextColor(if (active) Color.parseColor("#4C8DFF") else Color.parseColor("#9AA7B8"))
            tabs[i].setTypeface(null, if (active) Typeface.BOLD else Typeface.NORMAL)
        }
        when (index) {
            3 -> updatePetUi()
            4 -> refreshHistory()
        }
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

    private fun updateConnectUi() {
        runOnUiThread {
            val mqttLine = if (mqttConnected) "MQTT：已连接" else "MQTT：未连接"
            val modeLabel = when (deviceMode) {
                "chat" -> "聊天模式"
                "bike" -> "码表模式"
                "home" -> "系统主页"
                else -> "未知"
            }
            val namePart = if (deviceName.isNotEmpty()) " · $deviceName" else ""
            val deviceLine = when {
                !mqttConnected -> "码表：等待连接"
                deviceOnline -> "码表：在线$namePart · $modeLabel"
                else -> "码表：未上线（请检查码表 Wi-Fi / MQTT）"
            }
            val topicLine = if (currentTopic.isNotEmpty()) "\n主题：$currentTopic" else ""
            connectStateText.text = "$mqttLine$topicLine\n$deviceLine\n$connectDetail"
            connectBtn.text = if (mqttConnected) "断开连接" else "连接"
            val canControl = mqttConnected && currentTopic.isNotEmpty() && deviceOnline
            modeChatBtn.isEnabled = canControl
            modeBikeBtn.isEnabled = canControl
            modeHomeBtn.isEnabled = canControl
            when {
                !mqttConnected -> setChip("离线", "#161C26")
                deviceOnline -> setChip("码表在线", "#2E7D32")
                else -> setChip("已连 MQTT", "#B8860B")
            }
        }
    }
    // ---- mqtt -------------------------------------------------------------

    private fun connectMqtt() {
        if (mqttConnected) {
            updateConnectUi()
            return
        }
        val topic = topicEdit.text.toString().trim().trimEnd('/')
        if (topic.isNotEmpty() && !topic.startsWith("jiaweiqi/bike/")) {
            toast("主题格式应为 jiaweiqi/bike/<6位MAC后缀>/cmd")
            return
        }
        currentTopic = topic
        topicManual = topic.isNotEmpty()
        deviceMode = ""
        deviceName = ""
        if (topic.isNotEmpty()) {
            prefs.edit().putString("mqtt_topic", topic).apply()
        }
        connectDetail = if (topic.isEmpty()) "正在连接并自动发现码表…" else "正在连接 broker.emqx.io…"
        setChip("连接中…", "#B8860B")
        updateConnectUi()

        Thread {
            var client: MqttClient? = null
            try {
                client = MqttClient(
                    "tcp://broker.emqx.io:1883",
                    "jiaweiqi-app-" + System.currentTimeMillis() % 100000,
                    MemoryPersistence()
                )
                val opts = MqttConnectOptions().apply {
                    isAutomaticReconnect = true
                    keepAliveInterval = 15
                    connectionTimeout = 10
                    isCleanSession = true
                }
                client.setCallback(object : MqttCallbackExtended {
                    override fun connectComplete(reconnect: Boolean, serverURI: String?) {
                        mqttConnected = true
                        try {
                            mqtt?.subscribe("jiaweiqi/bike/+/cmd/status", 1)
                            val activeTopic = currentTopic
                            if (activeTopic.isNotEmpty()) {
                                mqtt?.subscribe("$activeTopic/status", 1)
                            }
                        } catch (_: Exception) {
                        }
                        runOnUiThread {
                            connectDetail = if (reconnect) "MQTT 已自动重连" else "已连接，等待码表状态"
                            updateConnectUi()
                        }
                    }

                    override fun connectionLost(cause: Throwable) {
                        mqttConnected = false
                        deviceOnline = false
                        connectDetail = "连接断开：${cause.message ?: "网络异常"}"
                        updateConnectUi()
                    }

                    override fun messageArrived(topic: String, message: MqttMessage) {
                        handleMqttMessage(topic, message)
                    }

                    override fun deliveryComplete(token: IMqttDeliveryToken) {
                    }
                })
                mqtt = client
                client.connect(opts)
                mqtt?.subscribe("jiaweiqi/bike/+/cmd/status", 1)
                if (currentTopic.isNotEmpty()) {
                    mqtt?.subscribe("$currentTopic/status", 1)
                }
                runOnUiThread {
                    mqttConnected = true
                    connectDetail = if (currentTopic.isEmpty()) "已连接，等待自动发现码表" else "已连接，等待码表状态"
                    updateConnectUi()
                    toast("MQTT 已连接")
                }
            } catch (e: Exception) {
                try {
                    client?.close()
                } catch (_: Exception) {
                }
                mqtt = null
                runOnUiThread {
                    mqttConnected = false
                    deviceOnline = false
                    connectDetail = "连接失败：${e.message ?: "检查网络"}"
                    updateConnectUi()
                    toast("MQTT 连接失败")
                }
            }
        }.start()
    }

    private fun disconnectMqtt() {
        val client = mqtt
        mqtt = null
        mqttConnected = false
        deviceOnline = false
        try {
            client?.disconnect()
        } catch (_: Exception) {
        }
        try {
            client?.close()
        } catch (_: Exception) {
        }
        connectDetail = "已断开"
        updateConnectUi()
    }

    private fun handleMqttMessage(topic: String, message: MqttMessage) {
        try {
            if (!topic.endsWith("/status")) {
                return
            }
            val text = String(message.payload, Charsets.UTF_8)
            val json = JSONObject(text)
            if (json.optString("type") != "status" && !json.has("online")) {
                return
            }
            val discovered = json.optString("topic", "").trim().trimEnd('/')
                .ifEmpty { topic.removeSuffix("/status") }
            if (discovered.isEmpty()) {
                return
            }
            // A retained status from another device must not steal a manually
            // selected or already-online bike. While auto-discovering, an
            // online device may replace an offline retained status.
            val activeTopic = currentTopic
            val incomingOnline = json.optBoolean("online", false)
            if (activeTopic.isNotEmpty() && activeTopic != discovered) {
                if (topicManual || deviceOnline || !incomingOnline) {
                    return
                }
            }
            val adopted = activeTopic != discovered
            if (adopted) {
                currentTopic = discovered
                prefs.edit().putString("mqtt_topic", discovered).apply()
                runOnUiThread { topicEdit.setText(discovered) }
                try {
                    mqtt?.subscribe("$discovered/status", 1)
                } catch (_: Exception) {
                }
            }
            deviceOnline = incomingOnline
            val mode = json.optString("mode", "")
            if (mode.isNotEmpty()) {
                deviceMode = mode
            }
            val name = json.optString("name", "")
            if (name.isNotEmpty()) {
                deviceName = name
            }
            connectDetail = when {
                !deviceOnline -> "码表已离线"
                adopted -> "已自动发现码表，主题已填入"
                else -> "码表已上报在线状态"
            }
            updateConnectUi()
        } catch (_: Exception) {
        }
    }

    private fun sendMode(mode: String) {
        if (!mqttConnected || currentTopic.isEmpty() || !deviceOnline) {
            toast("码表未在线，无法切换模式")
            return
        }
        val ok = publishJson(
            JSONObject()
                .put("type", "mode")
                .put("mode", mode)
        )
        if (ok) {
            deviceMode = mode
            connectDetail = when (mode) {
                "chat" -> "已请求切换到聊天模式"
                "bike" -> "已请求切换到码表模式"
                else -> "已请求返回系统主页"
            }
            updateConnectUi()
        }
    }

    private fun publishJson(payload: JSONObject): Boolean {
        val client = mqtt ?: return false
        if (!mqttConnected) return false
        return try {
            val message = MqttMessage(payload.toString().toByteArray(Charsets.UTF_8)).apply { qos = 1 }
            client.publish(currentTopic, message)
            true
        } catch (e: Exception) {
            runOnUiThread {
                connectDetail = "推送失败：${e.message ?: "MQTT 异常"}"
                updateConnectUi()
            }
            false
        }
    }

    private fun sendManualNotify() {
        val text = msgEdit.text.toString().trim()
        if (text.isEmpty()) {
            toast("先输入通知内容")
            return
        }
        if (!mqttConnected) {
            toast("先连接 MQTT")
            return
        }
        val ok = publishJson(
            JSONObject()
                .put("type", "notify")
                .put("title", "码表消息")
                .put("body", text.take(240))
        )
        toast(if (ok) "已推送到码表" else "推送失败")
    }

    // ---- weather ----------------------------------------------------------

    private fun fetchWeatherAndNotify(manual: Boolean) {
        val loc = lastLocation
        if (loc == null) {
            if (manual) toast("还没有 GPS 定位")
            return
        }
        if (!mqttConnected) {
            if (manual) toast("先连接 MQTT")
            return
        }
        if (weatherFetching) return
        weatherFetching = true
        if (manual) toast("正在获取天气…")

        Thread {
            val weather = WeatherService.fetch(loc.latitude, loc.longitude)
            weatherFetching = false
            if (weather == null) {
                if (manual) runOnUiThread { toast("天气获取失败，检查网络") }
                return@Thread
            }
            val now = System.currentTimeMillis()
            // Current conditions are pushed every fetch. The full-screen
            // alert is throttled: manual pushes always show, automatic severe
            // weather shows at most once per 15 minutes.
            val alert = manual ||
                (weather.severe && now - lastWeatherAlertMs >= 15 * 60 * 1000L)

            val line1 = "${weather.description} · ${weather.tempC.roundToInt()}°C"
            val line2 = if (weather.severe) {
                "降雨${weather.precipitationProbability}% · 注意避雨"
            } else {
                "风速${weather.windKmh.roundToInt()}km/h · 适合骑行"
            }
            val sent = publishJson(
                JSONObject()
                    .put("type", "weather")
                    .put("desc", weather.description)
                    .put("temp", weather.tempC)
                    .put("wind", weather.windKmh)
                    .put("precip", weather.precipitationProbability)
                    .put("severe", weather.severe)
                    .put("alert", alert)
                    .put("line1", line1)
                    .put("line2", line2)
            )
            if (!sent) {
                if (manual) runOnUiThread { toast("推送失败，检查 MQTT 连接") }
                return@Thread
            }
            if (alert) lastWeatherAlertMs = now
            runOnUiThread {
                if (manual || alert) {
                    toast(if (weather.severe) "恶劣天气提醒已推送" else "天气已推送到码表")
                }
                updateConnectUi()
            }

            // The alert is already on the bike screen; route lookup happens
            // afterwards so a slow Overpass/OSRM response cannot delay it.
            if (weather.severe && alert) {
                val shelter = NavService.searchShelter(loc.latitude, loc.longitude)
                if (shelter != null) {
                    val route = NavService.fetchRoute(
                        loc.latitude, loc.longitude, shelter.lat, shelter.lon
                    )
                    if (route != null) {
                        runOnUiThread {
                            if (nav == null) {
                                val navGuidance = NavService.guidance(
                                    route, loc.latitude, loc.longitude
                                )
                                nav = NavSession(route, shelter.name)
                                lastNavSendMs = 0L
                                navPlaceText.text = "目的地：${shelter.name}"
                                navStatusText.text = String.format(
                                    Locale.US,
                                    "恶劣天气避雨路线 · 全程 %s",
                                    NavService.distanceText(route.distanceM)
                                )
                                updateNavUi(navGuidance)
                                sendNavJson(navGuidance, shelter.name)
                                toast("避雨路线已就绪：${shelter.name}")
                            } else {
                                toast("已有导航，本次天气提醒未覆盖路线")
                            }
                        }
                    }
                }
            }        }.start()
    }

    // ---- gps + ride session -----------------------------------------------

    private fun hasLocationPermission(): Boolean {
        val fine = checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) ==
            PackageManager.PERMISSION_GRANTED
        val coarse = checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) ==
            PackageManager.PERMISSION_GRANTED
        return fine || coarse
    }

    @SuppressLint("MissingPermission")
    private fun startGps() {
        val fineGranted = checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) ==
            PackageManager.PERMISSION_GRANTED
        val coarseGranted = checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) ==
            PackageManager.PERMISSION_GRANTED
        if (!fineGranted && !coarseGranted) {
            return
        }
        val lm = getSystemService(LOCATION_SERVICE) as LocationManager
        if (fineGranted && lm.isProviderEnabled(LocationManager.GPS_PROVIDER)) {
            lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 2000L, 0f, locationListener)
        }
        if (lm.isProviderEnabled(LocationManager.NETWORK_PROVIDER)) {
            lm.requestLocationUpdates(LocationManager.NETWORK_PROVIDER, 4000L, 0f, locationListener)
        }
        toast(if (fineGranted) "GPS/Wi-Fi 定位已启动" else "已启动粗略定位；精确骑行数据请授予精确位置权限")
    }

    private val locationListener = LocationListener { loc -> onFix(loc) }

    private fun onFix(loc: Location) {
        // Network fixes are useful for weather, but must never feed the bike
        // odometer: a 1 km cell-tower jump would otherwise become real km.
        val isGpsFix = loc.provider == LocationManager.GPS_PROVIDER
        if (!isGpsFix && loc.accuracy > 50f) {
            lastLocation = loc
            updateRideUi(loc, 0.0)
            maybeFetchWeather()
            return
        }

        val previous = lastRideLocation
        var speedKmh = if (loc.hasSpeed()) loc.speed * 3.6 else 0.0
        if ((!loc.hasSpeed() || speedKmh < 1.0) && previous != null) {
            val dt = (loc.time - previous.time) / 1000.0
            if (dt in 0.5..10.0 && loc.accuracy <= 30f && previous.accuracy <= 30f) {
                val distance = previous.distanceTo(loc).toDouble()
                if (distance in 0.5..50.0) speedKmh = max(speedKmh, distance / dt * 3.6)
            }
        }
        speedKmh = speedKmh.coerceIn(0.0, 120.0)

        // Live ride metrics accumulate even before the user starts recording;
        // recording only controls whether the track is saved to history.
        if (previous != null && loc.accuracy <= 50f && previous.accuracy <= 50f) {
            val delta = previous.distanceTo(loc).toDouble()
            if (speedKmh >= 1.0 && delta in 0.5..50.0) sessionDistanceM += delta
        }
        val dt = if (lastRideFixTime > 0) {
            ((loc.time - lastRideFixTime) / 1000.0).coerceIn(0.0, 10.0)
        } else {
            0.0
        }
        if (speedKmh >= 3.0) {
            movingMs += (dt * 1000).toLong()
            if (speedKmh > maxSpeedKmh) maxSpeedKmh = speedKmh
        }
        if (recording) {
            fixes.add(loc)
        }

        lastLocation = loc
        lastRideLocation = loc
        lastRideFixTime = loc.time
        lastFixTime = loc.time
        updateRideUi(loc, speedKmh)

        val now = System.currentTimeMillis()
        if (now - lastPushMs >= 1000) {
            lastPushMs = now
            publishRide(loc, speedKmh)
        }
        maybeFetchWeather()
        if (nav != null) updateNavigation(loc)
    }

    private fun maybeFetchWeather() {
        val now = System.currentTimeMillis()
        if (autoWeatherCheck.isChecked && now - lastWeatherCheckMs >= 10 * 60 * 1000L) {
            lastWeatherCheckMs = now
            fetchWeatherAndNotify(false)
        }
    }

    private fun publishRide(loc: Location, speedKmh: Double) {
        if (!mqttConnected) return
        val payload = JSONObject()
            .put("type", "ride")
            .put("speed", (speedKmh * 10).roundToInt() / 10.0)
            .put("odo_m", sessionDistanceM.roundToInt())
            .put("odo", (sessionDistanceM / 1000.0 * 1000).roundToInt() / 1000.0)
            .put("lat", loc.latitude)
            .put("lon", loc.longitude)
            .put("acc", loc.accuracy.roundToInt())
            .put("ts", loc.time)
        if (loc.hasAltitude()) payload.put("ele", loc.altitude)
        publishJson(payload)
    }
    private fun updateRideUi(loc: Location?, speedKmh: Double) {
        val distanceKm = sessionDistanceM / 1000.0
        val movingSeconds = movingMs / 1000
        val avg = if (movingSeconds > 0) distanceKm / (movingSeconds / 3600.0) else 0.0
        rideSpeedText.text = String.format(Locale.US, "%.1f", speedKmh)
        rideDistText.text = String.format(Locale.US, "%.2f km", distanceKm)
        rideAltText.text = if (loc != null) String.format(Locale.US, "%.0f m", loc.altitude) else "-- m"
        rideTimeText.text = formatDuration(movingMs)
        rideAvgText.text = String.format(Locale.US, "%.1f", avg)
        rideMaxText.text = String.format(Locale.US, "%.1f", maxSpeedKmh)
        rideGpsText.text = if (loc != null) {
            String.format(
                Locale.US,
                "轨迹点 %d · 纬度 %.5f · 经度 %.5f · %s",
                fixes.size,
                loc.latitude,
                loc.longitude,
                if (mqttConnected) "数据推送中" else "未连接码表"
            )
        } else {
            "等待 GPS…"
        }
    }

    private fun toggleRide() {
        if (!recording) {
            val loc = lastLocation
            if (loc == null) {
                toast("还没有 GPS 定位，稍等几秒")
                return
            }
            recording = true
            rideStartTs = System.currentTimeMillis()
            sessionDistanceM = 0.0
            maxSpeedKmh = 0.0
            movingMs = 0L
            fixes.clear()
            fixes.add(loc)
            lastFixTime = loc.time
            lastRideLocation = loc
            lastRideFixTime = loc.time
            lastPushMs = 0L
            rideToggleBtn.text = "结束骑行"
            rideToggleBtn.backgroundTintList = android.content.res.ColorStateList.valueOf(
                Color.parseColor("#B03A3A")
            )
            window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            toast("骑行录制开始，屏幕保持常亮")
            updateRideUi(loc, if (loc.hasSpeed()) loc.speed * 3.6 else 0.0)
        } else {
            recording = false
            rideToggleBtn.text = "开始骑行"
            rideToggleBtn.backgroundTintList = android.content.res.ColorStateList.valueOf(
                Color.parseColor("#34C77B")
            )
            window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

            val durationS = movingMs / 1000
            val summary = RideStore.saveRide(
                storageDir,
                fixes.toList(),
                rideStartTs,
                maxSpeedKmh,
                sessionDistanceM,
                durationS
            )
            val text = if (summary != null) {
                String.format(
                    Locale.US,
                    "骑行结束\n里程 %.2f km\n用时 %s\n均速 %.1f km/h · 最高 %.1f km/h\n轨迹点 %d 已保存",
                    summary.distanceM / 1000.0,
                    formatDuration(summary.durationS * 1000),
                    summary.avgKmh,
                    summary.maxKmh,
                    summary.points
                )
            } else {
                "本次没有记录到轨迹点"
            }
            AlertDialog.Builder(this)
                .setTitle("骑行摘要")
                .setMessage(text)
                .setPositiveButton("好的", null)
                .show()
            refreshHistory()
            updatePetUi()
        }
    }

    // ---- navigation -------------------------------------------------------

    private fun searchNearbyAndNavigate() {
        val loc = lastLocation
        if (loc == null) {
            toast("还没有 GPS 定位")
            return
        }
        navStatusText.text = "正在搜索附近咖啡店/避雨点…"
        Thread {
            val place = NavService.searchNearby(loc.latitude, loc.longitude)
            runOnUiThread {
                if (place == null) {
                    navStatusText.text = "没有找到附近地点，检查网络或稍后重试"
                    toast("附近地点搜索失败")
                    return@runOnUiThread
                }
                destLatEdit.setText(String.format(Locale.US, "%.6f", place.lat))
                destLonEdit.setText(String.format(Locale.US, "%.6f", place.lon))
                navStatusText.text = String.format(
                    Locale.US,
                    "最近：%s（直线 %.0f m），正在计算骑行路线…",
                    place.name,
                    place.distanceM
                )
                startNavigationTo(place.lat, place.lon, place.name)
            }
        }.start()
    }

    private fun startNavigationFromFields() {
        val lat = destLatEdit.text.toString().trim().toDoubleOrNull()
        val lon = destLonEdit.text.toString().trim().toDoubleOrNull()
        if (lat == null || lon == null || lat !in -90.0..90.0 || lon !in -180.0..180.0) {
            toast("请输入有效的纬度/经度")
            return
        }
        val name = String.format(Locale.US, "坐标 %.5f, %.5f", lat, lon)
        startNavigationTo(lat, lon, name)
    }

    private fun startNavigationTo(lat: Double, lon: Double, name: String) {
        val loc = lastLocation
        if (loc == null) {
            toast("还没有 GPS 定位")
            return
        }
        if (navRouteBusy) return
        navRouteBusy = true
        navStatusText.text = "正在计算骑行路线…"
        Thread {
            val route = NavService.fetchRoute(loc.latitude, loc.longitude, lat, lon)
            navRouteBusy = false
            runOnUiThread {
                if (route == null) {
                    navStatusText.text = "路线获取失败，检查网络后重试"
                    toast("路线获取失败")
                    return@runOnUiThread
                }
                nav = NavSession(route, name)
                lastNavSendMs = 0L
                navPlaceText.text = "目的地：$name"
                navStatusText.text = String.format(
                    Locale.US,
                    "导航中 · 全程 %s · 预计 %.0f 分钟",
                    NavService.distanceText(route.distanceM),
                    route.durationS / 60.0
                )
                val guidance = NavService.guidance(route, loc.latitude, loc.longitude)
                updateNavUi(guidance)
                sendNavJson(guidance, name)
                toast("导航已开始")
            }
        }.start()
    }

    private fun stopNavigation() {
        nav = null
        navPlaceText.text = "尚未选择目的地"
        navStatusText.text = "导航已停止"
        navInstructionText.text = "--"
        navRemainText.text = "剩余 --"
        if (mqttConnected) {
            publishJson(JSONObject().put("type", "nav").put("active", false))
        }
        toast("导航已停止")
    }

    private fun updateNavigation(loc: Location) {
        val session = nav ?: return
        val guidance = NavService.guidance(session.route, loc.latitude, loc.longitude)
        updateNavUi(guidance)
        val now = System.currentTimeMillis()
        if (now - lastNavSendMs >= 1500) {
            lastNavSendMs = now
            sendNavJson(guidance, session.destName)
        }
        if (guidance.arrived) {
            nav = null
            navStatusText.text = "已到达目的地"
            navInstructionText.text = "已到达"
            navRemainText.text = "可以停车休息了"
            if (mqttConnected) {
                publishJson(JSONObject().put("type", "nav").put("active", false))
            }
            toast("已到达目的地")
        }
    }

    private fun updateNavUi(guidance: NavGuidance) {
        navInstructionText.text = guidance.instruction
        navRemainText.text = String.format(
            Locale.US,
            "下一动作 %s · 剩余 %s",
            NavService.distanceText(guidance.distanceM),
            NavService.distanceText(guidance.remainM)
        )
    }

    private fun sendNavJson(guidance: NavGuidance, destName: String) {
        if (!mqttConnected) return
        publishJson(
            JSONObject()
                .put("type", "nav")
                .put("active", true)
                .put("action", guidance.action)
                .put("instruction", guidance.instruction)
                .put("road", guidance.road.take(24))
                .put("distance", guidance.distanceM.roundToInt())
                .put("remain", guidance.remainM.roundToInt())
                .put("dest", destName.take(24))
        )
    }
    // ---- pet --------------------------------------------------------------

    private fun updatePetUi() {
        val rides = RideStore.list(storageDir)
        val totalKm = rides.sumOf { it.distanceM } / 1000.0
        val today = SimpleDateFormat("yyyyMMdd", Locale.US).format(Date())
        val todayKm = rides.filter {
            SimpleDateFormat("yyyyMMdd", Locale.US).format(Date(it.startTs)) == today
        }.sumOf { it.distanceM } / 1000.0
        val level = PetStore.level(totalKm)
        val stage = PetStore.stage(level)
        val mood = PetStore.mood(prefs)
        petEmojiText.text = PetStore.emoji(stage)
        petLevelText.text = "Lv.$level"
        petStageText.text = PetStore.stageName(stage)
        petMoodText.text = "心情 $mood%"
        petMoodBar.progress = mood
        petDistText.text = String.format(
            Locale.US,
            "今日 +%.1f km · 累计 %.1f km",
            todayKm,
            totalKm
        )
    }

    private fun petAction(feed: Boolean) {
        val mood = if (feed) PetStore.feed(prefs) else PetStore.play(prefs)
        updatePetUi()
        val action = if (feed) "feed" else "play"
        val ok = publishJson(JSONObject().put("type", "pet").put("action", action))
        toast(
            when {
                ok && feed -> "喂食成功（$mood%），已同步到码表"
                ok -> "玩耍成功（$mood%），已同步到码表"
                feed -> "喂食成功（$mood%），码表未连接"
                else -> "玩耍成功（$mood%），码表未连接"
            }
        )
    }

    // ---- open agent HTTP bridge -------------------------------------------

    private fun toggleAgentBridge() {
        if (agentBridge?.isRunning == true) {
            stopAgentBridge(silent = false)
        } else {
            startAgentBridge()
        }
    }

    private fun startAgentBridge() {
        if (agentBridge?.isRunning == true) return
        val token = agentTokenEdit.text.toString().trim().ifEmpty {
            UUID.randomUUID().toString().replace("-", "").take(10).also {
                agentTokenEdit.setText(it)
            }
        }
        prefs.edit().putString("agent_token", token).putBoolean("agent_auto", true).apply()
        val bridge = AgentBridge(8765, token) { title, body ->
            val ok = publishJson(
                JSONObject()
                    .put("type", "notify")
                    .put("title", title.take(24))
                    .put("body", body.take(240))
            )
            runOnUiThread {
                toast(if (ok) "外部通知已转发到码表" else "收到外部通知，但 MQTT 未连接")
                updateAgentUi()
            }
        }
        if (bridge.start()) {
            agentBridge = bridge
            updateAgentUi()
            toast("通知接口已启动")
        } else {
            toast("接口启动失败：端口 8765 可能被占用")
        }
    }

    private fun stopAgentBridge(silent: Boolean) {
        agentBridge?.stop()
        agentBridge = null
        prefs.edit().putBoolean("agent_auto", false).apply()
        updateAgentUi()
        if (!silent) toast("通知接口已停止")
    }

    private fun updateAgentUi() {
        val running = agentBridge?.isRunning == true
        agentTokenEdit.isEnabled = !running
        if (running) {
            val ip = localIp()
            val token = agentTokenEdit.text.toString().trim()
            val url = if (ip != null) {
                "http://$ip:8765/notify?token=$token"
            } else {
                "未获取到 Wi-Fi IPv4 地址，请先连接 Wi-Fi"
            }
            agentStatusText.text = "接口运行中\nPOST $url\n同一 Wi-Fi 设备可访问；GET /health 可探活"
            agentToggleBtn.text = "停止接收接口"
        } else {
            agentStatusText.text = "接口未启动"
            agentToggleBtn.text = "启动接收接口"
        }
    }

    private fun localIp(): String? {
        return try {
            val interfaces = NetworkInterface.getNetworkInterfaces() ?: return null
            for (networkInterface in Collections.list(interfaces)) {
                if (!networkInterface.isUp || networkInterface.isLoopback) continue
                for (address in Collections.list(networkInterface.inetAddresses)) {
                    if (address is Inet4Address && address.isSiteLocalAddress) {
                        return address.hostAddress
                    }
                }
            }
            null
        } catch (_: Exception) {
            null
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
                    Locale.US, "用时 %s · 均速 %.1f · 最高 %.1f km/h · %d 点",
                    formatDuration(r.durationS * 1000),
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
            "日期: %s\n里程: %.2f km\n用时: %s\n均速: %.1f km/h\n最高: %.1f km/h\n轨迹点: %d",
            dateText, r.distanceM / 1000.0,
            formatDuration(r.durationS * 1000),
            r.avgKmh, r.maxKmh, r.points
        )
        AlertDialog.Builder(this)
            .setTitle("骑行详情")
            .setMessage(msg)
            .setPositiveButton("导出 GPX") { _, _ ->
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
                updatePetUi()
                toast("已删除")
            }
            .setNegativeButton("关闭", null)
            .show()
    }

    // ---- misc ui helpers --------------------------------------------------

    private fun formatDuration(ms: Long): String {
        val total = (ms / 1000).coerceAtLeast(0)
        return String.format(
            Locale.US,
            "%02d:%02d:%02d",
            total / 3600,
            (total / 60) % 60,
            total % 60
        )
    }

    private fun roundRect(colorHex: String, radius: Float): GradientDrawable =
        GradientDrawable().apply {
            setColor(Color.parseColor(colorHex))
            cornerRadius = radius
        }

    private fun toast(text: String) {
        runOnUiThread { Toast.makeText(this, text, Toast.LENGTH_SHORT).show() }
    }
}
