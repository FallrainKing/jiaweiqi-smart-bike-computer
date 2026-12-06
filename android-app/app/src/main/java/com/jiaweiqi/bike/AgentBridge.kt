package com.jiaweiqi.bike

import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.net.InetSocketAddress
import java.net.ServerSocket
import java.net.Socket
import java.net.URLDecoder
import kotlin.concurrent.thread

/**
 * Small LAN-only HTTP bridge for the "open agent interface" feature.
 *
 * External tools (CI, a lab script, another agent) can POST to:
 *   http://<phone-ip>:8765/notify?token=<token>
 * with {"title":"...","body":"..."} and the message is forwarded over MQTT
 * to the bike computer. No extra Android dependency is required.
 */
class AgentBridge(
    private val port: Int,
    private val token: String,
    private val onNotify: (String, String) -> Unit
) {
    @Volatile
    private var running = false
    private var server: ServerSocket? = null
    private var acceptThread: Thread? = null

    val isRunning: Boolean
        get() = running

    fun start(): Boolean {
        if (running) return true
        return try {
            val socket = ServerSocket()
            socket.reuseAddress = true
            socket.bind(InetSocketAddress("0.0.0.0", port))
            server = socket
            running = true
            acceptThread = thread(name = "jiaweiqi-agent-bridge", isDaemon = true) {
                acceptLoop(socket)
            }
            true
        } catch (_: Exception) {
            false
        }
    }

    fun stop() {
        running = false
        try {
            server?.close()
        } catch (_: Exception) {
        }
        server = null
        acceptThread = null
    }

    private fun acceptLoop(socket: ServerSocket) {
        while (running) {
            try {
                val client = socket.accept()
                thread(name = "jiaweiqi-http", isDaemon = true) { handle(client) }
            } catch (_: Exception) {
                if (running) {
                    try { Thread.sleep(100) } catch (_: InterruptedException) { }
                }
            }
        }
    }

    private fun handle(client: Socket) {
        client.use { socket ->
            socket.soTimeout = 5000
            val request = parseRequest(socket)
            if (request == null) {
                respond(socket, 400, mapOf("ok" to false, "error" to "bad request"))
                return
            }

            when {
                request.method == "GET" && request.path == "/health" -> {
                    respond(
                        socket,
                        200,
                        mapOf(
                            "ok" to true,
                            "service" to "jiaweiqi-agent-bridge",
                            "port" to port
                        )
                    )
                }

                request.method == "POST" && request.path == "/notify" -> {
                    val supplied = request.params["token"] ?: request.headers["x-auth-token"]
                    if (supplied != token) {
                        respond(socket, 401, mapOf("ok" to false, "error" to "invalid token"))
                        return
                    }
                    val parsed = parseNotification(request.body)
                    if (parsed == null) {
                        respond(socket, 400, mapOf("ok" to false, "error" to "empty notification"))
                        return
                    }
                    onNotify(parsed.first, parsed.second)
                    respond(
                        socket,
                        200,
                        mapOf("ok" to true, "forwarded" to true, "title" to parsed.first)
                    )
                }

                else -> respond(socket, 404, mapOf("ok" to false, "error" to "not found"))
            }
        }
    }

    private fun parseNotification(body: String): Pair<String, String>? {
        val trimmed = body.trim()
        if (trimmed.isEmpty()) return null
        if (trimmed.startsWith("{")) {
            return try {
                val json = JSONObject(trimmed)
                val title = json.optString("title").ifBlank { "外部通知" }
                val text = json.optString("body").ifBlank { json.optString("text") }
                if (text.isBlank()) null else title to text
            } catch (_: Exception) {
                null
            }
        }
        return "外部通知" to trimmed.take(240)
    }

    private fun parseRequest(socket: Socket): Request? {
        val input = socket.getInputStream()
        val headerBytes = ByteArrayOutputStream()
        var lastFour = 0
        while (true) {
            val b = input.read()
            if (b < 0) return null
            headerBytes.write(b)
            lastFour = (lastFour shl 8) or b
            if (headerBytes.size() > 32768) return null
            if (lastFour == 0x0D0A0D0A) break
        }
        val headerText = String(headerBytes.toByteArray(), Charsets.ISO_8859_1)
        val lines = headerText.split("\r\n")
        val requestLine = lines.firstOrNull()?.split(" ") ?: return null
        if (requestLine.size < 2) return null
        val method = requestLine[0].uppercase()
        val target = requestLine[1]
        val path = target.substringBefore('?')
        val params = parseQuery(target.substringAfter('?', ""))
        val headers = mutableMapOf<String, String>()
        for (line in lines.drop(1)) {
            val index = line.indexOf(':')
            if (index > 0) {
                headers[line.substring(0, index).trim().lowercase()] =
                    line.substring(index + 1).trim()
            }
        }
        val contentLength = headers["content-length"]?.toIntOrNull() ?: 0
        val bodyBytes = ByteArray(contentLength.coerceIn(0, 32768))
        var read = 0
        while (read < bodyBytes.size) {
            val count = input.read(bodyBytes, read, bodyBytes.size - read)
            if (count < 0) break
            read += count
        }
        val body = String(bodyBytes, 0, read, Charsets.UTF_8)
        return Request(method, path, params, headers, body)
    }

    private fun parseQuery(query: String): Map<String, String> {
        if (query.isBlank()) return emptyMap()
        return try {
            query.split('&').mapNotNull { pair ->
                if (pair.isBlank()) return@mapNotNull null
                val key = URLDecoder.decode(pair.substringBefore('='), "UTF-8")
                val value = URLDecoder.decode(pair.substringAfter('=', ""), "UTF-8")
                key to value
            }.toMap()
        } catch (_: Exception) {
            emptyMap()
        }
    }

    private fun respond(socket: Socket, code: Int, payload: Map<String, Any>) {
        val json = JSONObject()
        for ((key, value) in payload) json.put(key, value)
        val body = json.toString().toByteArray(Charsets.UTF_8)
        val head = "HTTP/1.1 $code\r\n" +
            "Content-Type: application/json; charset=utf-8\r\n" +
            "Content-Length: ${body.size}\r\n" +
            "Connection: close\r\n" +
            "Access-Control-Allow-Origin: *\r\n\r\n"
        try {
            socket.getOutputStream().use { out ->
                out.write(head.toByteArray(Charsets.UTF_8))
                out.write(body)
                out.flush()
            }
        } catch (_: Exception) {
        }
    }

    private data class Request(
        val method: String,
        val path: String,
        val params: Map<String, String>,
        val headers: Map<String, String>,
        val body: String
    )
}