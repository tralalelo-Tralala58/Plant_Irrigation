#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <math.h>

#include "web_server.h"
#include "camera.h"
#include "sensors.h"
#include "tinyml.h"
#include "watering.h"
#include "plant_profiles.h"
#include "rtc_clock.h"

// ======================================================
// WIFI ACCESS POINT
// ======================================================

static const char* AP_SSID = "ESP32-CAMERA";
static const char* AP_PASS = "12345678";

static WebServer server(80);

// ======================================================
// WEB PAGE
// ======================================================

static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ru">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Умная поливалка ESP32-S3</title>
    <style>
        * { box-sizing: border-box; }
        body {
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Arial, sans-serif;
            background: #101820; color: #f2f5f7;
            margin: 0; padding: 18px;
        }
        .container { max-width: 830px; margin: 0 auto; }
        h1 { color: #53d8b6; font-size: 26px; margin: 6px 0 22px; }
        h2 { margin: 0 0 16px; font-size: 21px; }
        h3 { margin: 22px 0 10px; }
        .card {
            background: #1b2935; padding: 18px;
            border-radius: 12px; margin-bottom: 18px;
        }
        #camera {
            display: block; width: 100%; height: auto;
            background: #070b0e; border-radius: 8px;
        }
        .sensor {
            display: flex; justify-content: space-between;
            align-items: baseline; gap: 12px;
            padding: 10px 0; border-bottom: 1px solid #334451;
        }
        .sensor:last-child { border-bottom: none; }
        .sensor > span:last-child { text-align: right; }
        .value { color: #53d8b6; font-weight: bold; }
        .subtext { color: #adbdc9; font-size: 14px; line-height: 1.5; }
        .lead { font-size: 19px; }
        select {
            display: block; width: 100%; margin: 8px 0 16px;
            padding: 11px; background: #101820; color: white;
            border: 1px solid #456174; border-radius: 8px; font-size: 16px;
        }
        select:disabled, button:disabled { opacity: 0.55; }
        button {
            border: none; width: 100%; padding: 14px;
            margin-top: 10px; border-radius: 8px;
            font-size: 16px; font-weight: bold; cursor: pointer;
        }
        .start { background: #30bd80; color: white; }
        .stop { background: #e34e4e; color: white; }
        .secondary { background: #315a72; color: white; }
        .cond-ok { color: #39d98a; font-weight: bold; }
        .cond-bad { color: #ff6868; font-weight: bold; }
        .cond-warning { color: #f5bd59; font-weight: bold; }
        .cond-neutral { color: #aab8c6; }
        #recommendations p { margin: 9px 0; line-height: 1.5; }
        #message, #profileMessage, #clockMessage { min-height: 18px; }
        details { margin-top: 12px; }
        summary { color: #aab8c6; cursor: pointer; }
        .badge { display: inline-block; background: #234238;
                 color: #a9ead2; padding: 6px 10px; border-radius: 6px; }
    </style>
</head>
<body>
<div class="container">
    <h1>Умная поливалка</h1>

    <section class="card">
        <h2>Камера OV5640</h2>
        <img id="camera" alt="Изображение с камеры">
    </section>

    <section class="card">
        <h2>Показания датчиков</h2>
        <div class="sensor"><span>Температура</span><span class="value"><span id="temperature">--</span> °C</span></div>
        <div class="sensor"><span>Влажность воздуха</span><span class="value"><span id="humidity">--</span> %</span></div>
        <div class="sensor"><span>Давление</span><span class="value"><span id="pressure">--</span> гПа</span></div>
        <div class="sensor"><span>Освещённость</span><span class="value"><span id="lux">--</span> лк</span></div>
        <div class="sensor lead"><span>Влажность почвы</span><span class="value" id="soilPercent">--</span></div>
        <details>
            <summary>Диагностика датчика почвы</summary>
            <div class="sensor"><span>RAW</span><span class="value" id="soilRaw">--</span></div>
            <div class="sensor"><span>После фильтра</span><span class="value" id="soilFiltered">--</span></div>
        </details>
    </section>

    <section class="card">
        <h2>Распознавание растения</h2>
        <div class="sensor"><span>Результат TinyML</span><span class="value" id="prediction">--</span></div>
        <div class="sensor"><span>Уверенность</span><span class="value"><span id="confidence">--</span> %</span></div>
        <div class="sensor"><span>Время распознавания</span><span class="value"><span id="inference">--</span> мс</span></div>
    </section>

    <section class="card">
        <h2>Профиль растения</h2>
        <label for="profileMode">Режим выбора</label>
        <select id="profileMode" onchange="saveProfile()">
            <option value="manual">Вручную</option>
            <option value="auto">Автоматически (TinyML)</option>
        </select>
        <label for="plantSelect">Растение</label>
        <select id="plantSelect" onchange="saveProfile()">
            <option value="other">Домашнее растение</option>
            <option value="tomato">Томат</option>
            <option value="cucumber">Огурец</option>
        </select>
        <p>Активный профиль: <strong id="activeProfile">--</strong></p>
        <p class="subtext" id="profileRanges">--</p>
        <p id="profileMessage" class="subtext"></p>
    </section>

    <section class="card">
        <h2>Дата и время</h2>
        <div class="sensor"><span>Часы DS3231</span><span class="value" id="rtcDateTime">--</span></div>
        <div class="sensor"><span>Состояние</span><span id="rtcStatus" class="cond-neutral">--</span></div>
        <button class="secondary" id="rtcSyncButton" onclick="syncRtcTime()">Установить время с телефона</button>
        <p id="clockMessage" class="subtext"></p>
    </section>

    <section class="card">
        <h2>Состояние растения</h2>
        <div class="sensor"><span>Влажность почвы</span><span id="soilState" class="cond-neutral">--</span></div>
        <div class="sensor"><span>Температура</span><span id="tempState" class="cond-neutral">--</span></div>
        <div class="sensor"><span>Влажность воздуха</span><span id="humidityState" class="cond-neutral">--</span></div>
        <div class="sensor"><span>Освещённость</span><span id="lightState" class="cond-neutral">--</span></div>
        <div class="sensor"><span>Давление</span><span class="cond-neutral">Справочно</span></div>
        <h3>Рекомендации</h3>
        <div id="recommendations">Ожидание показаний…</div>
    </section>

    <section class="card">
        <h2>Управление поливом</h2>
        <p>Насос: <strong id="watering" class="cond-neutral">--</strong></p>
        <p>Сервопривод: 45°–135°</p>
        <span class="badge">Автополив пока выключен</span>
        <button id="startButton" class="start" onclick="waterCommand('start')">НАЧАТЬ ПОЛИВ (3 с)</button>
        <button id="stopButton" class="stop" onclick="waterCommand('stop')">ОСТАНОВИТЬ ПОЛИВ</button>
        <p id="message" class="subtext"></p>
    </section>
</div>

<script>
let profileSaving = false;
let profileLoaded = false;
let sensorsLoading = false;

const PLANT_NAMES = {
    other: "Домашнее растение",
    tomato: "Томат",
    cucumber: "Огурец"
};
const LIGHT_ADVICE = {
    other: "Обеспечьте яркий рассеянный свет, без длительных прямых лучей.",
    tomato: "Поместите томат на хорошо освещённое место или используйте фитолампу.",
    cucumber: "Огурцу нужен яркий свет: проверьте положение растения и фитолампу."
};

function putText(id, value, suffix = "") {
    document.getElementById(id).textContent =
        value === null || value === undefined ? "--" : String(value) + suffix;
}

function setState(id, level, message) {
    const element = document.getElementById(id);
    element.textContent = message;
    element.className = "cond-" + level;
}

function updatePlantConditions(data) {
    const p = data.profile;
    const notes = [];
    const soil = data.soilPercent;

    if (soil === null || !Number.isFinite(soil)) {
        setState("soilState", "neutral", "Нет данных");
        notes.push("Проверьте датчик влажности почвы.");
    } else if (soil < p.soilStart) {
        setState("soilState", "bad", "Сухо (" + soil + "%)");
        notes.push("Почва суше выбранного порога. Проверьте растение перед поливом.");
    } else if (soil > p.soilMax) {
        setState("soilState", "warning", "Очень влажно (" + soil + "%)");
        notes.push("Пока не поливайте растение и проверьте дренаж.");
    } else {
        setState("soilState", "ok", "Норма (" + soil + "%)");
    }

    if (!data.bmeOk || !Number.isFinite(data.temperature) || !Number.isFinite(data.humidity)) {
        setState("tempState", "neutral", "Нет данных");
        setState("humidityState", "neutral", "Нет данных");
        notes.push("Проверьте соединение с BME280.");
    } else {
        if (data.temperature < p.tempMin) {
            setState("tempState", "bad", "Слишком холодно");
            notes.push("Температура ниже рекомендуемого диапазона.");
        } else if (data.temperature > p.tempMax) {
            setState("tempState", "bad", "Слишком жарко");
            notes.push("Снизьте перегрев и проверьте вентиляцию.");
        } else {
            setState("tempState", "ok", "Норма");
        }
        if (data.humidity < p.humidityMin) {
            setState("humidityState", "bad", "Сухой воздух");
            notes.push("Повысьте влажность воздуха, если это подходит растению.");
        } else if (data.humidity > p.humidityMax) {
            setState("humidityState", "warning", "Влажность повышена");
            notes.push("При длительно высокой влажности проветривайте помещение.");
        } else {
            setState("humidityState", "ok", "Норма");
        }
    }

    // Оценку света берём с DS3231, а не из времени браузера.
    if (!data.bh1750Ok || !Number.isFinite(data.lux) || data.lux < 0) {
        setState("lightState", "neutral", "Нет данных");
        notes.push("Проверьте соединение с BH1750.");
    } else if (!data.rtcValid || !Number.isInteger(data.rtcHour)) {
        setState("lightState", "neutral", "Настройте часы");
        notes.push("Установите время DS3231, чтобы учитывать день и ночь.");
    } else if (data.rtcHour < 8 || data.rtcHour >= 20) {
        setState("lightState", "neutral", "Ночь — не оцениваем");
    } else if (data.lux < p.lightMinLux) {
        setState("lightState", "bad", "Мало света");
        notes.push(LIGHT_ADVICE[p.id] || "Проверьте освещение растения.");
    } else {
        setState("lightState", "ok", "Достаточно света сейчас");
    }

    const container = document.getElementById("recommendations");
    container.replaceChildren();
    if (notes.length === 0) {
        const item = document.createElement("p");
        item.className = "cond-ok";
        item.textContent = "Показатели находятся в пределах выбранных ориентиров.";
        container.appendChild(item);
    } else {
        for (const note of notes) {
            const item = document.createElement("p");
            item.textContent = note;
            container.appendChild(item);
        }
    }
}

async function updateSensors() {
    if (sensorsLoading) return;
    sensorsLoading = true;
    try {
        const response = await fetch("/sensors", { cache: "no-store" });
        if (!response.ok) throw new Error("Датчики: HTTP " + response.status);
        const data = await response.json();

        putText("temperature", data.temperature);
        putText("humidity", data.humidity);
        putText("pressure", data.pressure);
        putText("lux", data.lux);
        putText("soilRaw", data.soilRaw);
        putText("soilFiltered", data.soilFiltered);
        putText("soilPercent", data.soilPercent, "%");
        putText("prediction", PLANT_NAMES[data.prediction] || data.prediction);
        putText("confidence", data.confidence);
        putText("inference", data.inference);

        const watering = document.getElementById("watering");
        watering.textContent = data.watering ? "Включён" : "Выключен";
        watering.className = data.watering ? "cond-ok" : "cond-neutral";
        document.getElementById("startButton").disabled = data.watering;

        if (!profileSaving) {
            document.getElementById("profileMode").value = data.profileAuto ? "auto" : "manual";
            document.getElementById("plantSelect").value = data.profile.id;
            document.getElementById("plantSelect").disabled = data.profileAuto;
            profileLoaded = true;
        }
        putText("activeProfile", PLANT_NAMES[data.profile.id] || data.profile.name);
        const p = data.profile;
        putText("profileRanges",
            "Почва: " + p.soilStart + "–" + p.soilMax + "% | " +
            "Температура: " + p.tempMin + "–" + p.tempMax + " °C | " +
            "Влажность воздуха: " + p.humidityMin + "–" + p.humidityMax + "%");

        putText("rtcDateTime", data.rtcValid ? data.rtcDateTime : null);
        const status = document.getElementById("rtcStatus");
        if (!data.rtcAvailable) {
            status.textContent = "Не найден";
            status.className = "cond-bad";
        } else if (!data.rtcValid) {
            status.textContent = "Время не установлено";
            status.className = "cond-warning";
        } else {
            status.textContent = "Работают";
            status.className = "cond-ok";
        }
        document.getElementById("rtcSyncButton").disabled = !data.rtcAvailable;

        updatePlantConditions(data);
    } catch (error) {
        console.log("Не удалось обновить показания:", error);
    } finally {
        sensorsLoading = false;
    }
}

async function saveProfile() {
    if (!profileLoaded || profileSaving) return;
    const mode = document.getElementById("profileMode").value;
    const plant = document.getElementById("plantSelect").value;
    const message = document.getElementById("profileMessage");
    const body = new URLSearchParams();
    body.set("mode", mode);
    body.set("plant", plant);
    profileSaving = true;
    message.textContent = "Сохраняем…";
    try {
        const response = await fetch("/profile", {
            method: "POST",
            headers: { "Content-Type": "application/x-www-form-urlencoded" },
            body: body.toString()
        });
        const result = await response.json();
        if (!response.ok || !result.ok) throw new Error(result.error || "Ошибка сохранения");
        message.textContent = "Профиль сохранён";
    } catch (error) {
        message.textContent = "Не удалось изменить профиль";
        console.log("Ошибка профиля:", error);
    } finally {
        profileSaving = false;
        await updateSensors();
    }
}

async function waterCommand(command) {
    const message = document.getElementById("message");
    message.textContent = "Отправляем команду…";
    try {
        const response = await fetch("/water/" + command, {
            method: "POST", cache: "no-store"
        });
        const result = await response.json();
        if (!response.ok || !result.ok) throw new Error(result.error || "Ошибка команды");
        message.textContent = command === "start" ? "Полив запущен" : "Полив остановлен";
    } catch (error) {
        message.textContent = error.message || "Ошибка соединения";
        console.log("Ошибка полива:", error);
    }
    await updateSensors();
}

async function syncRtcTime() {
    const message = document.getElementById("clockMessage");
    message.textContent = "Устанавливаем время…";
    const now = new Date();
    const body = new URLSearchParams({
        year: String(now.getFullYear()),
        month: String(now.getMonth() + 1),
        day: String(now.getDate()),
        hour: String(now.getHours()),
        minute: String(now.getMinutes()),
        second: String(now.getSeconds())
    });
    try {
        const response = await fetch("/rtc/set", {
            method: "POST",
            headers: { "Content-Type": "application/x-www-form-urlencoded" },
            body: body.toString()
        });
        const result = await response.json();
        if (!response.ok || !result.ok) throw new Error(result.error || "Не удалось установить время");
        message.textContent = "Время синхронизировано с телефоном";
    } catch (error) {
        message.textContent = "Ошибка установки времени";
        console.log("RTC:", error);
    }
    await updateSensors();
}

const camera = document.getElementById("camera");
function updateCamera() { camera.src = "/capture.jpg?t=" + Date.now(); }
camera.onload = () => setTimeout(updateCamera, 2000);
camera.onerror = () => setTimeout(updateCamera, 1000);

setInterval(updateSensors, 1000);
updateSensors();
updateCamera();
</script>
</body>
</html>
)rawliteral";

// ======================================================
// ROOT PAGE
// ======================================================

static void handleRoot()
{
    server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

// ======================================================
// JSON HELPERS
// ======================================================

static void appendNumber(String& json, const char* name, float value, uint8_t digits, bool comma = true)
{
    if (comma) json += ',';
    json += '"';
    json += name;
    json += "\":";
    if (isnan(value) || isinf(value)) json += "null";
    else json += String(static_cast<double>(value), static_cast<unsigned int>(digits));
}

// ======================================================
// SENSOR / PROFILE DATA
// ======================================================

static void handleSensors()
{
    const SensorData& data = getSensorData();
    const PlantProfile& profile = getActivePlantProfile();
    const int soilPercent = getSoilMoisturePercent();

    String json;
    json.reserve(850);
    json = '{';

    appendNumber(json, "temperature", data.temperature, 1, false);
    appendNumber(json, "humidity", data.humidity, 1);
    appendNumber(json, "pressure", data.pressure, 1);
    appendNumber(json, "lux", data.lux, 1);

    json += ",\"soilRaw\":";
    json += String(data.soilRaw);
    appendNumber(json, "soilFiltered", data.soilFiltered, 1);

    json += ",\"soilPercent\":";
    if (soilPercent >= 0) json += String(soilPercent);
    else json += "null";

    json += ",\"bmeOk\":";
    json += data.bmeOk ? "true" : "false";
    json += ",\"bh1750Ok\":";
    json += data.bh1750Ok ? "true" : "false";

    json += ",\"prediction\":\"";
    json += getPredictionLabel();
    json += '"';
    appendNumber(json, "confidence", getPredictionConfidence() * 100.0f, 1);
    appendNumber(json, "inference", getLastInferenceTimeMs(), 1);

    json += ",\"watering\":";
    json += isWatering() ? "true" : "false";

    json += ",\"profile\":{";
    json += "\"id\":\"";
    json += profile.id;
    json += "\",\"name\":\"";
    json += profile.name;
    json += '"';

    json += ",\"soilStart\":";
    json += String(profile.soilStart);
    json += ",\"soilMax\":";
    json += String(profile.soilMax);

    appendNumber(json, "tempMin", profile.tempMin, 1);
    appendNumber(json, "tempMax", profile.tempMax, 1);
    appendNumber(json, "humidityMin", profile.humidityMin, 1);
    appendNumber(json, "humidityMax", profile.humidityMax, 1);
    appendNumber(json, "lightMinLux", profile.lightMinLux, 0);

    json += ",\"lightAdvice\":\"";
    json += profile.lightAdvice;
    json += "\"}";

    json += ",\"profileAuto\":";
    json += isAutomaticPlantProfile() ? "true" : "false";

    json += ",\"rtcAvailable\":";
    json += isRtcAvailable() ? "true" : "false";
    json += ",\"rtcValid\":";
    json += isRtcTimeValid() ? "true" : "false";
    json += ",\"rtcHour\":";
    if (isRtcTimeValid()) json += String(getRtcHour());
    else json += "null";
    json += ",\"rtcDateTime\":\"";
    if (isRtcTimeValid()) json += getRtcDateTime();
    json += '"';
    json += '}';

    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

// ======================================================
// PLANT PROFILE SELECTION
// ======================================================

static void handleProfile()
{
    const String mode = server.arg("mode");
    const String plant = server.arg("plant");

    if (mode == "auto")
    {
        setAutomaticPlantProfile(true);
    }
    else if (mode == "manual")
    {
        if (!setManualPlantProfile(plant))
        {
            server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid plant\"}");
            return;
        }
    }
    else
    {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid mode\"}");
        return;
    }

    server.send(200, "application/json", "{\"ok\":true}");
}

// ======================================================
// WATERING CONTROL
// ======================================================

static void handleWaterStart()
{
    if (startWatering())
    {
        server.send(200, "application/json", "{\"ok\":true}");
        Serial.println("WEB: Watering start command");
    }
    else
    {
        server.send(409, "application/json",
                    "{\"ok\":false,\"error\":\"Watering busy or servo unavailable\"}");
    }
}

static void handleWaterStop()
{
    stopWatering();
    server.send(200, "application/json", "{\"ok\":true}");
    Serial.println("WEB: Watering stop command");
}

// ======================================================
// RTC SET TIME FROM BROWSER (LOCAL WALL-CLOCK TIME)
// ======================================================

static void handleRtcSet()
{
    if (!isRtcAvailable())
    {
        server.send(503, "application/json", "{\"ok\":false,\"error\":\"RTC not found\"}");
        return;
    }

    const bool ok = setRtcTime(
        server.arg("year").toInt(),
        server.arg("month").toInt(),
        server.arg("day").toInt(),
        server.arg("hour").toInt(),
        server.arg("minute").toInt(),
        server.arg("second").toInt()
    );

    if (!ok)
    {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid time\"}");
        return;
    }

    server.send(200, "application/json", "{\"ok\":true}");
}

// ======================================================
// JPEG CAPTURE
// ======================================================

static void handleCapture()
{
    if (!isFrameReady())
    {
        server.send(503, "text/plain", "Frame not ready");
        return;
    }

    const uint8_t* frame = getLatestFrame();
    const size_t frameSize = getLatestFrameSize();

    if (frame == nullptr || frameSize == 0)
    {
        server.send(500, "text/plain", "Invalid JPEG frame");
        return;
    }

    server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
    server.sendHeader("Pragma", "no-cache");
    server.setContentLength(frameSize);
    server.send(200, "image/jpeg", "");

    WiFiClient client = server.client();
    size_t sent = 0;

    while (sent < frameSize)
    {
        const size_t remaining = frameSize - sent;
        const size_t chunkSize = remaining > 4096 ? 4096 : remaining;
        const size_t written = client.write(frame + sent, chunkSize);

        if (written == 0)
        {
            Serial.println("JPEG client write failed");
            break;
        }
        sent += written;
    }

    Serial.printf("Web JPEG sent: %u / %u bytes\n",
                  (unsigned int)sent, (unsigned int)frameSize);
}

// ======================================================
// WIFI / SERVER
// ======================================================

void initWiFi()
{
    WiFi.mode(WIFI_AP);

    if (!WiFi.softAP(AP_SSID, AP_PASS))
    {
        Serial.println("WiFi AP failed");
        return;
    }

    Serial.print("WiFi IP: ");
    Serial.println(WiFi.softAPIP());
}

void initWebServer()
{
    server.on("/", HTTP_GET, handleRoot);
    server.on("/sensors", HTTP_GET, handleSensors);
    server.on("/capture.jpg", HTTP_GET, handleCapture);
    server.on("/profile", HTTP_POST, handleProfile);
    server.on("/rtc/set", HTTP_POST, handleRtcSet);
    server.on("/water/start", HTTP_POST, handleWaterStart);
    server.on("/water/stop", HTTP_POST, handleWaterStop);

    server.begin();
    Serial.println("HTTP server started");
}

void updateWebServer()
{
    server.handleClient();
}
