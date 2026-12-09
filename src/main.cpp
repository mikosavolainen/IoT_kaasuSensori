#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <DHT.h>
#include <ArduinoJson.h>

const char* ssid = "Wifin Nimi TÄHÄN";
const char* password = "Wifin Salasana TÄHÄN";

const char* serverUrl = "https://apiv2.oh3cyt.com/apiv2.php";
const char* apiToken = "TÄHÄNSalainenAPI_Avain_heh";
const char* discordWebhookUrl = "JA TÄHÄN Discord WEBHOOK";

// --- PINNIT ---
#define DHTPIN 17
#define DHTTYPE DHT11
#define MQ2_PIN 35

DHT dht(DHTPIN, DHTTYPE);

// --- RAJA-ARVOT ---
const int MQ2_THRESHOLD = 1500;       // MQ-2:n ADC-raaka-arvo
const float TEMP_THRESHOLD = 30.0;
const float HUM_THRESHOLD = 70.0;

// --- AJASTUKSET ---
const unsigned long SEND_INTERVAL_MS = 60000;          // Lähetysväli 60 s
const unsigned long ALERT_COOLDOWN_MS = 15 * 60000;    // Uusintahälytys korkeintaan 15 min välein

unsigned long lastSendTime = 0;
unsigned long lastAlertTime = 0;
bool isAlertActive = false;
int consecutiveFailures = 0;

void connectWiFi();
int readFilteredMQ2(int samples = 10);
bool postToBackend(float temp, float hum, bool dhtValid, int gas);
void sendDiscordMessage(const String& content);

void setup() {
  Serial.begin(115200);
  delay(1000);

  dht.begin();
  pinMode(MQ2_PIN, INPUT);
  analogReadResolution(12); // Varmistaa 0–4095 ADC-alueen

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  connectWiFi();

  // Lähetä ensimmäinen mittaus heti käynnistyksen jälkeen
  lastSendTime = millis() - SEND_INTERVAL_MS;
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  if (millis() - lastSendTime >= SEND_INTERVAL_MS) {
    lastSendTime = millis();

    // Yritä DHT11-lukua enintään 3 kertaa (2 s välein, koska DHT11 on hidas)
    float humidity = NAN;
    float temperature = NAN;
    for (int attempt = 0; attempt < 3; attempt++) {
      humidity = dht.readHumidity();
      temperature = dht.readTemperature();
      if (!isnan(humidity) && !isnan(temperature)) {
        break;
      }
      delay(2000);
    }

    bool dhtValid = !isnan(humidity) && !isnan(temperature);
    int mq2Value = readFilteredMQ2(10);

    if (dhtValid) {
      Serial.printf("Lämpötila: %.1f °C | Kosteus: %.1f %% | MQ-2 Kaasu: %d\n",
                    temperature, humidity, mq2Value);
    } else {
      Serial.printf("VAROITUS: DHT11-luku epäonnistui! Lähetetään pelkkä MQ-2: %d\n", mq2Value);
    }

    if (WiFi.status() == WL_CONNECTED) {
      bool ok = postToBackend(temperature, humidity, dhtValid, mq2Value);
      if (ok) {
        consecutiveFailures = 0;
      } else {
        consecutiveFailures++;
      }
    } else {
      consecutiveFailures++;
    }

    // Käynnistä ESP32 uudelleen, jos yhteys on ollut poikki 10 sykliä (10 min)
    if (consecutiveFailures >= 10) {
      Serial.println("Liikaa peräkkäisiä yhteysvirheitä, käynnistetään uudelleen...");
      delay(1000);
      ESP.restart();
    }

    // Tarkista raja-arvot (kaasu tarkistetaan aina, lämpö/kosteus jos DHT11 on kunnossa)
    bool gasExceeded = mq2Value > MQ2_THRESHOLD;
    bool tempExceeded = dhtValid && (temperature > TEMP_THRESHOLD);
    bool humExceeded = dhtValid && (humidity > HUM_THRESHOLD);
    bool anyAlert = gasExceeded || tempExceeded || humExceeded;

    if (anyAlert) {
      if (!isAlertActive || (millis() - lastAlertTime >= ALERT_COOLDOWN_MS)) {
        String msg = "⚠️ **VAROITUS: Kaasutuotteiden säilytystilassa hälytysraja ylitetty!**\n";
        msg += dhtValid
          ? "- Lämpötila: " + String(temperature, 1) + " °C" + (tempExceeded ? " **(YLITETTY)**" : "") + "\n"
          : "- Lämpötila: Anturivirhe (DHT11)\n";
        msg += dhtValid
          ? "- Ilmankosteus: " + String(humidity, 1) + " %" + (humExceeded ? " **(YLITETTY)**" : "") + "\n"
          : "- Ilmankosteus: Anturivirhe (DHT11)\n";
        msg += "- Kaasusignaali (MQ-2, ADC): " + String(mq2Value) + (gasExceeded ? " **(YLITETTY)**" : "");

        sendDiscordMessage(msg);
        isAlertActive = true;
        lastAlertTime = millis();
      }
    } else if (isAlertActive) {
      // Ilmoita kerran, kun arvot palaavat normaaleiksi
      String okMsg = "✅ **TILANNE NORMALISOITUI:** Kaasutuotteiden säilytystilan arvot ovat jälleen raja-arvojen sisällä.\n";
      if (dhtValid) {
        okMsg += "- Lämpötila: " + String(temperature, 1) + " °C | Kosteus: " + String(humidity, 1) + " %\n";
      }
      okMsg += "- Kaasusignaali (MQ-2, ADC): " + String(mq2Value);

      sendDiscordMessage(okMsg);
      isAlertActive = false;
    }
  }
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.print("Yhdistetään Wi-Fi:in");
  WiFi.disconnect();
  WiFi.begin(ssid, password);

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 20000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi yhdistetty! IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nWi-Fi-yhteys aikakatkaistiin, yritetään uudelleen seuraavalla kierroksella.");
  }
}

int readFilteredMQ2(int samples) {
  long sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogRead(MQ2_PIN);
    delay(10);
  }
  return sum / samples;
}

bool postToBackend(float temp, float hum, bool dhtValid, int gas) {
  WiFiClientSecure client;
  client.setInsecure(); // Hyväksyy HTTPS-varmenteen ilman erillistä juurivarmennetta

  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(client, serverUrl)) {
    Serial.println("HTTP-yhteyden alustus epäonnistui.");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-API-Key", apiToken);
  http.setUserAgent("ESP32-IoT-Client");

  StaticJsonDocument<256> doc;
  if (dhtValid) {
    doc["temperature"] = serialized(String(temp, 1));
    doc["humidity"] = serialized(String(hum, 1));
  } else {
    doc["temperature"] = nullptr;
    doc["humidity"] = nullptr;
  }
  doc["gas_value"] = gas;

  String requestBody;
  serializeJson(doc, requestBody);

  int httpResponseCode = http.POST(requestBody);
  http.end();

  if (httpResponseCode == 200 || httpResponseCode == 201) {
    Serial.printf("Backend tallennus onnistui. Vastauskoodi: %d\n", httpResponseCode);
    return true;
  }

  Serial.printf("Virhe backend-tallennuksessa. HTTP-koodi: %d\n", httpResponseCode);
  return false;
}

void sendDiscordMessage(const String& content) {
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(client, discordWebhookUrl)) return;

  http.addHeader("Content-Type", "application/json");
  http.setUserAgent("ESP32-Discord-Client");

  StaticJsonDocument<512> doc;
  doc["content"] = content;

  String payload;
  serializeJson(doc, payload);

  int httpResponseCode = http.POST(payload);
  http.end();

  if (httpResponseCode == 200 || httpResponseCode == 204) {
    Serial.println("Discord-ilmoitus lähetetty onnistuneesti!");
  } else {
    Serial.printf("Discord-ilmoituksen lähetys epäonnistui, koodi: %d\n", httpResponseCode);
  }
}
