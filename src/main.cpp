#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ESP8266WebServer.h>
#include <OneWire.h>

const char *ssid = "ESP8266_2453_kniazev";
const char *password = "12345678";

#define ONE_WIRE_BUS 16
#define LED_PIN LED_BUILTIN

float TEMP_THRESHOLD = 28.0;

OneWire ds(ONE_WIRE_BUS);
ESP8266WebServer server(80);
float celsius = 0.0;
bool autoMode = true;

float readTemperature() {
    byte i;
    byte present = 0;
    byte type_s;
    byte data[12];
    byte addr[8];

    if (!ds.search(addr)) {
        ds.reset_search();
        delay(250);
        return -127.0;
    }

    if (OneWire::crc8(addr, 7) != addr[7]) {
        return -127.0;
    }

    switch (addr[0]) {
        case 0x10: type_s = 1; break;
        case 0x28: type_s = 0; break;
        case 0x22: type_s = 0; break;
        default: return -127.0;
    }

    ds.reset();
    ds.select(addr);
    ds.write(0x44, 1);
    delay(1000);

    present = ds.reset();
    ds.select(addr);
    ds.write(0xBE);

    for (i = 0; i < 9; i++) {
        data[i] = ds.read();
    }

    int16_t raw = (data[1] << 8) | data[0];
    if (type_s) {
        raw = raw << 3;
        if (data[7] == 0x10) {
            raw = (raw & 0xFFF0) + 12 - data[6];
        }
    } else {
        byte cfg = (data[4] & 0x60);
        if (cfg == 0x00) raw = raw & ~7;
        else if (cfg == 0x20) raw = raw & ~3;
        else if (cfg == 0x40) raw = raw & ~1;
    }
    return (float)raw / 16.0;
}

void setLED(bool on) {
    if (on) {
        digitalWrite(LED_PIN, LOW);
    } else {
        digitalWrite(LED_PIN, HIGH);
    }
}

bool getLEDState() {
    return (digitalRead(LED_PIN) == LOW);
}

void handleLEDControl() {
    String state = server.arg("state");
    if (state == "1") {
        autoMode = false;
        setLED(true);
        server.send(200, "text/plain", "ВКЛЮЧЁН (ручной)");
    } else if (state == "0") {
        autoMode = false;
        setLED(false);
        server.send(200, "text/plain", "ВЫКЛЮЧЕН (ручной)");
    } else {
        server.send(400, "text/plain", "Ошибка");
    }
}

void handleAutoMode() {
    String mode = server.arg("mode");
    if (mode == "on") {
        autoMode = true;
        server.send(200, "text/plain", "Авторежим ВКЛЮЧЁН");
    } else if (mode == "off") {
        autoMode = false;
        server.send(200, "text/plain", "Авторежим ВЫКЛЮЧЕН");
    } else {
        server.send(400, "text/plain", "Ошибка");
    }
}

void handleSetThreshold() {
    String thresholdStr = server.arg("value");
    float newThreshold = thresholdStr.toFloat();
    if (newThreshold > -55 && newThreshold < 125) {
        TEMP_THRESHOLD = newThreshold;
        server.send(200, "text/plain", String(TEMP_THRESHOLD));
    } else {
        server.send(400, "text/plain", "Неверное значение");
    }
}

void handleGetTemperature() {
    server.send(200, "text/plain", String(celsius));
}

void handleGetLEDState() {
    String stateText = getLEDState() ? "ВКЛЮЧЁН" : "ВЫКЛЮЧЕН";
    if (autoMode) stateText += " (авто)";
    else stateText += " (ручной)";
    server.send(200, "text/plain", stateText);
}

void handleGetThreshold() {
    server.send(200, "text/plain", String(TEMP_THRESHOLD));
}

void handleRoot() {
    String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>ESP8266 - Регулятор температуры</title>
    <style>
        body { font-family: Arial; text-align: center; margin-top: 30px; background: #f0f0f0; }
        .container { background: white; padding: 20px; border-radius: 15px; max-width: 500px; margin: auto; box-shadow: 0 0 10px rgba(0,0,0,0.2); }
        h1 { color: #006699; }
        .temp { font-size: 48px; font-weight: bold; color: #ff6600; margin: 20px; }
        .button { background: #4CAF50; color: white; padding: 12px 24px; border: none; border-radius: 8px; font-size: 16px; margin: 5px; cursor: pointer; }
        .button.off { background: #f44336; }
        .button.auto { background: #2196F3; }
        .slider { width: 80%; margin: 20px; }
        .status { font-size: 18px; margin: 10px; }
        .led-on { color: green; font-weight: bold; }
        .led-off { color: red; }
    </style>
</head>
<body>
    <div class="container">
        <h1>🌡️ Регулятор температуры</h1>
        <div class="temp" id="temperature">--.- °C</div>
        
        <div class="status">
            <strong>Состояние LED:</strong> <span id="ledState">---</span>
        </div>
        <div class="status">
            <strong>Режим:</strong> <span id="modeText">---</span>
        </div>
        <div class="status">
            <strong>Порог:</strong> <span id="thresholdValue">--</span> °C
            <input type="range" id="thresholdSlider" class="slider" min="-10" max="50" step="0.5" oninput="updateThresholdLabel()">
        </div>
        
        <div>
            <button class="button" onclick="sendLED(1)">🔴 ВКЛ. LED</button>
            <button class="button off" onclick="sendLED(0)">⚫ ВЫКЛ. LED</button>
            <button class="button auto" onclick="setAutoMode(true)">🤖 АВТОРЕЖИМ</button>
            <button class="button" onclick="setAutoMode(false)">✋ РУЧНОЙ</button>
        </div>
    </div>

    <script>
        function updateTemperature() {
            fetch('/temp')
                .then(response => response.text())
                .then(data => {
                    document.getElementById('temperature').innerHTML = parseFloat(data).toFixed(1) + ' °C';
                });
        }

        function updateLEDState() {
            fetch('/led_state')
                .then(response => response.text())
                .then(data => {
                    document.getElementById('ledState').innerHTML = data;
                });
        }

        function updateMode() {
            fetch('/auto_mode_get')
                .then(response => response.text())
                .then(data => {
                    document.getElementById('modeText').innerHTML = data ? "Автоматический" : "Ручной";
                });
        }

        function updateThreshold() {
            fetch('/threshold')
                .then(response => response.text())
                .then(data => {
                    document.getElementById('thresholdValue').innerHTML = parseFloat(data).toFixed(1);
                    document.getElementById('thresholdSlider').value = data;
                });
        }

        function updateThresholdLabel() {
            let val = document.getElementById('thresholdSlider').value;
            document.getElementById('thresholdValue').innerHTML = parseFloat(val).toFixed(1);
            fetch('/set_threshold?value=' + val);
        }

        function sendLED(state) {
            fetch('/led?state=' + state)
                .then(() => {
                    updateLEDState();
                    updateMode();
                });
        }

        function setAutoMode(enable) {
            fetch('/auto_mode?mode=' + (enable ? 'on' : 'off'))
                .then(() => {
                    updateLEDState();
                    updateMode();
                });
        }

        setInterval(() => {
            updateTemperature();
            updateLEDState();
            updateMode();
            updateThreshold();
        }, 1000);

        updateTemperature();
        updateLEDState();
        updateMode();
        updateThreshold();
    </script>
</body>
</html>
)rawliteral";
    server.send(200, "text/html", html);
}

void setup() {
    delay(1000);
    Serial.begin(9600);
    Serial.println();
    Serial.print("Configuring access point...");

    WiFi.mode(WIFI_AP);
    WiFi.softAP(ssid, password);

    pinMode(LED_PIN, OUTPUT);
    setLED(false);

    IPAddress myIP = WiFi.softAPIP();
    Serial.print("AP IP address: ");
    Serial.println(myIP);

    server.on("/", handleRoot);
    server.on("/led", handleLEDControl);
    server.on("/auto_mode", handleAutoMode);
    server.on("/set_threshold", handleSetThreshold);
    server.on("/temp", handleGetTemperature);
    server.on("/led_state", handleGetLEDState);
    server.on("/threshold", handleGetThreshold);
    server.on("/auto_mode_get", []() {
        server.send(200, "text/plain", autoMode ? "1" : "0");
    });

    server.begin();
    Serial.println("HTTP server started");
    Serial.print("Temperature threshold: ");
    Serial.println(TEMP_THRESHOLD);
}

void loop() {
    server.handleClient();
    
    static unsigned long lastRead = 0;
    if (millis() - lastRead > 2000) {
        lastRead = millis();
        celsius = readTemperature();
        Serial.print("Temperature: ");
        Serial.print(celsius);
        Serial.println(" °C");
        
        if (autoMode && celsius > -100) {
            if (celsius >= TEMP_THRESHOLD) {
                setLED(true);
                Serial.println("Auto: LED ON (above threshold)");
            } else {
                setLED(false);
                Serial.println("Auto: LED OFF (below threshold)");
            }
        }
    }
    
    delay(10);
}

//pio run --target upload
