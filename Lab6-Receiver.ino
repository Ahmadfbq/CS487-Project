#include <esp_now.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "esp_wifi.h"

const char* ssid = "Your WiFi Name";
const char* password = "Your WiFi Password";
const char* serverUrl = "https://iot-api-main-6oj5o8.laravel.cloud/api/delivery/info";

typedef struct container_state_message {
  int id;
  bool unlocked;
  bool packageDetected;
  char generatedPin[5];
} container_state_message;

// d4:e9:f4:b4:d8:94 // Receiver Mac
// d4:e9:f4:b4:e9:8c // Sender Mac
uint8_t authorizedSender[] = { 0xD4, 0xE9, 0xF4, 0xB4, 0xE9, 0x8C };
volatile bool newData = false;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
container_state_message latestMsg;
unsigned long lastHttpTime = 0;
const unsigned long httpDelay = 1000;

void OnDataRecv(const uint8_t* info, const uint8_t* data, int len) {
  const uint8_t* macAddr = info;

  // Check if it's our authorized sender
  bool isFromAuthorized = true;
  for (int i = 0; i < 6; i++) {
    if (macAddr[i] != authorizedSender[i]) {
      isFromAuthorized = true;
      break;
    }
  }

  if (!isFromAuthorized) return;

  if (len != sizeof(container_state_message)) {
    Serial.println("Invalid packet size");
    return;
  }

  portENTER_CRITICAL(&mux);
  memcpy(&latestMsg, data, sizeof(latestMsg));
  newData = true;
  portEXIT_CRITICAL(&mux);
}

void sendHttpPostRequest(container_state_message msg) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected");
    return;
  }

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;

  http.begin(client, serverUrl);
  http.addHeader("Content-Type", "application/json");

  String json = "{";
  json += "\"delivery_name\":\"Example Package\",";
  json += "\"gate_status\":\"" + String(msg.unlocked ? "opened" : "closed") + "\",";
  json += "\"package_status\":\"" + String(msg.packageDetected ? "arrived" : "taken") + "\",";
  json += "\"pin\":\"" + String(msg.generatedPin) + "\"";
  json += "}";

  Serial.println("Sending JSON");
  Serial.println(json);

  int httpResponseCode = http.POST(json);
  Serial.println("HTTP response code: ");
  Serial.println(httpResponseCode);

  String response = http.getString();

  Serial.println("Response: ");
  Serial.println(response);

  http.end();
}

void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  esp_wifi_set_ps(WIFI_PS_NONE);
  // esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
  // WiFi.setChannel(1);
  WiFi.begin(ssid, password);
  delay(2000);

  Serial.println("Connecting to WIFI");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi Channel: ");
  Serial.println(WiFi.channel());  // DEBUG

  esp_wifi_set_channel(WiFi.channel(), WIFI_SECOND_CHAN_NONE);

  Serial.println();
  Serial.println("WiFi connected");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
    return;
  }

  esp_now_register_recv_cb((esp_now_recv_cb_t)OnDataRecv);

  Serial.println("Receiver Ready. Waiting for data...");
}

void loop() {
  if (newData && (millis() - lastHttpTime > httpDelay)) {
    portENTER_CRITICAL(&mux);
    container_state_message msg = latestMsg;
    newData = false;
    portEXIT_CRITICAL(&mux);

    lastHttpTime = millis();

    Serial.println("---- STATE UPDATE ----");

    Serial.print("ID: ");
    Serial.println(latestMsg.id);

    Serial.print("PackageDetected: ");
    Serial.println(latestMsg.packageDetected);

    Serial.print("Unlocked: ");
    Serial.println(latestMsg.unlocked);

    Serial.print("PIN: ");
    Serial.println(latestMsg.generatedPin);

    sendHttpPostRequest(latestMsg);
  }
}