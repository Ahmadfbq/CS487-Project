#include <WiFi.h>
#include <esp_now.h>
#include <ESP32Servo.h>
#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <string.h>

const char* ssid = "Your WiFi Name";
const char* password = "Your WiFi Password";

// RECEIVER MAC address
uint8_t broadcastAddress[] = { 0xD4, 0xE9, 0xF4, 0xB4, 0xD8, 0x94 };

// Constants
#define BOARD_ID 2
#define ROW_NUM 4
#define COLUMN_NUM 4

char keys[ROW_NUM][COLUMN_NUM] = {
  { '1', '2', '3', 'A' },
  { '4', '5', '6', 'B' },
  { '7', '8', '9', 'C' },
  { '*', '0', '#', 'D' }
};

// Pins
const int trigPin = 2;   // D2
const int echoPin = 18;  // D18
const int servoPin = 5;  // D5
const int sdaPin = 21;   // A13
const int sclPin = 22;   // A10
byte rowsPins[ROW_NUM] = { 13, 12, 14, 27 };
byte columnsPins[COLUMN_NUM] = { 26, 25, 33, 32 };

// Objects
Servo myservo;
Keypad keypad(makeKeymap(keys), rowsPins, columnsPins, ROW_NUM, COLUMN_NUM);
LiquidCrystal_I2C lcd(0x27, 16, 2);  // address may be 0x27 or 0x3F

// Variables
long duration;
int distance;
int currentAngle = 0;  // track servo position
char enteredPIN[5];
byte pinIndex = 0;
bool packageDetected = false;
bool unlocked = false;
char generatedPin[5];

// Struct for sending distance data
typedef struct container_state_message {
  int id;
  bool unlocked;
  bool packageDetected;
  char generatedPin[5];
} container_state_message;

container_state_message containerState;

unsigned long lastTime = 0;
unsigned long timerDelay = 10000;

// Callback when data is sent
void OnDataSent(const uint8_t* mac_addr, esp_now_send_status_t status) {
  Serial.print("\r\nLast Packet Send Status: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "Delivery Success" : "Delivery Fail");
}

void generateRandomPin() {
  for (int i = 0; i < 4; i++) {
    generatedPin[i] = random(0, 10) + '0';
  }

  generatedPin[4] = '\0';

  Serial.print("Generated PIN: ");
  Serial.println(generatedPin);
}

void sendContainerState() {
  containerState.id = BOARD_ID;

  containerState.packageDetected = packageDetected;
  containerState.unlocked = unlocked;

  strcpy(containerState.generatedPin, generatedPin);

  esp_err_t result = esp_now_send(
    broadcastAddress,
    (uint8_t*)&containerState,
    sizeof(containerState));

  if (result == ESP_OK) {
    Serial.println("Container state sent.");
  } else {
    Serial.println("Error sending container state.");
  }
}

void setup() {
  Wire.begin(sdaPin, sclPin);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Enter PIN:");
  Serial.begin(115200);
  delay(1000);
  randomSeed(micros());

  pinMode(trigPin, OUTPUT);
  pinMode(echoPin, INPUT);

  // Servo setup
  myservo.setPeriodHertz(50);  // standard 50hz servo
  myservo.attach(servoPin, 500, 2400);
  myservo.write(0);  // initial position
  currentAngle = 0;

  // WiFi setup
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  // WiFi.disconnect();
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  int channel = WiFi.channel();
  Serial.print("WiFi Channel: ");
  Serial.println(channel);

  // Init ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
    return;
  }

  // Register the callback (adding the cast just to be safe)
  esp_now_register_send_cb((esp_now_send_cb_t)OnDataSent);

  // Register peer
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.channel = channel;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Failed to add peer");
    return;
  }
}

void loop() {
  // Measure distance
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);

  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  duration = pulseIn(echoPin, HIGH);
  distance = duration * 0.034 / 2;

  char key = keypad.getKey();
  if (key) {
    Serial.print("Key pressed: ");
    Serial.println(key);

    if (key >= '0' && key <= '9' && pinIndex < 4) {
      enteredPIN[pinIndex++] = key;

      lcd.setCursor(pinIndex - 1, 1);
      lcd.print(key);

      if (pinIndex == 4) {
        enteredPIN[4] = '\0';

        Serial.print("Entered PIN: ");
        Serial.println(enteredPIN);

        if (strcmp(enteredPIN, generatedPin) == 0) {

          Serial.println("Correct PIN");

          lcd.clear();
          lcd.setCursor(0, 0);
          lcd.print("Access Granted");

          myservo.write(0);  // unlock
          currentAngle = 0;

          unlocked = true;
          packageDetected = false;
          sendContainerState();

        } else {

          Serial.println("Wrong PIN");

          lcd.clear();
          lcd.setCursor(0, 0);
          lcd.print("Wrong PIN");

          delay(1000);

          lcd.clear();
          lcd.setCursor(0, 0);
          lcd.print("Enter PIN:");
        }

        pinIndex = 0;
      }
    }

    if (key == '*') {
      pinIndex = 0;
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Enter PIN:");
      Serial.println("PIN cleared");
    }

    if (key == '#') {

      Serial.println("Container Reset");

      unlocked = false;
      packageDetected = false;
      strcpy(generatedPin, "");
      sendContainerState();

      pinIndex = 0;

      myservo.write(0);
      currentAngle = 0;

      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Container Locked");
    }
  }

  if (distance <= 10 && !packageDetected && !unlocked) {
    packageDetected = true;
    generateRandomPin();
    myservo.write(90); 
    currentAngle = 90;
    sendContainerState();

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Enter PIN:");

    Serial.println("Package detected");
  }

  delay(200);
}