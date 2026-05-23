#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <TinyGPSPlus.h>
#include <HardwareSerial.h>

// ---------- Wi-Fi & WebSocket ----------
#include <WiFi.h>
#include <WebSocketsServer.h> // Installed via Library Manager (by Markus Sattler)

// WiFi Credentials - Replace with your WiFi router SSID and Password
#define WIFI_SSID "Rocking_Karthik"
#define WIFI_PASS "zagi3642"

// Starts WebSocket Server on Port 80
WebSocketsServer webSocket = WebSocketsServer(80);

// ---------- OLED Display ----------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ---------- Sensors ----------
Adafruit_MPU6050 mpu;
TinyGPSPlus gps;
HardwareSerial gpsSerial(2); // Use UART2 for GPS (RX=16, TX=17)

// ---------- Pins Configuration ----------
#define TRIG_PIN 5
#define ECHO_PIN 18
#define IR_PIN   4

// ---------- ESP32-CAM Pin Trigger ----------
#define CAM_TRIGGER 27

// ---------- Variables ----------
long duration;
float distance;

float prevVib = 0;
float vibDiff = 0;

// ---------- WebSocket Event Handler ----------
void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  switch(type) {
    case WStype_DISCONNECTED:
      Serial.printf("[%u] Disconnected!\n", num);
      break;
    case WStype_CONNECTED: {
      IPAddress ip = webSocket.remoteIP(num);
      Serial.printf("[%u] Connected from %d.%d.%d.%d\n", num, ip[0], ip[1], ip[2], ip[3]);
      break;
    }
    case WStype_TEXT:
      Serial.printf("[%u] Received Text: %s\n", num, payload);
      break;
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  
  // Initialize UART2 for GPS (Default baud rate for GPS modules is usually 9600)
  gpsSerial.begin(9600, SERIAL_8N1, 16, 17); // RX = Pin 16, TX = Pin 17

  // Pin Modes
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(IR_PIN, INPUT);
  pinMode(CAM_TRIGGER, OUTPUT);
  digitalWrite(CAM_TRIGGER, LOW);

  // Initialize OLED
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { // Address 0x3C is standard
    Serial.println(F("SSD1306 allocation failed"));
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("Connecting WiFi...");
  display.display();

  // Connect to Wi-Fi
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.println("Wi-Fi Connected successfully!");
  Serial.print("ESP32 Local IP: ");
  Serial.println(WiFi.localIP());

  // Show IP Address on OLED
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("WiFi Connected!");
  display.print("IP: ");
  display.println(WiFi.localIP());
  display.display();
  delay(2000);

  // Initialize MPU6050
  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050 accelerometer!");
  } else {
    Serial.println("MPU6050 initialized successfully.");
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_FILTER_21_HZ);
  }

  // Start WebSocket Server
  webSocket.begin();
  webSocket.onEvent(webSocketEvent);
  Serial.println("WebSocket server started on port 80");
}

// ---------- Loop ----------
void loop() {
  // Service WebSocket client events
  webSocket.loop();

  // Feed TinyGPS++ with Serial data
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }

  // Read Ultrasonic distance
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  duration = pulseIn(ECHO_PIN, HIGH);
  distance = duration * 0.034 / 2.0;

  // Read IR proximity (LOW means obstacle detected, HIGH means clear)
  int ir = digitalRead(IR_PIN);

  // Read Vibration (Acceleration) from MPU6050
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  float x = a.acceleration.x;
  float y = a.acceleration.y;
  float z = a.acceleration.z;
  float totalVib = sqrt(x*x + y*y + z*z); // Vector magnitude

  // Calculate vibration change (delta)
  vibDiff = abs(totalVib - prevVib);
  prevVib = totalVib;

  // Thresholds for road evaluation
  String status = "Smooth";
  static unsigned long potholeTriggerTime = 0;
  static bool potholeTriggerActive = false;

  // Pothole and Bump Detection Logic
  if (vibDiff > 5.0) { // High spike (Threshold can be adjusted)
    status = "Pothole";
    digitalWrite(CAM_TRIGGER, HIGH); // Signal ESP32-CAM to capture
    potholeTriggerActive = true;
    potholeTriggerTime = millis();
    Serial.println("ALERT: Pothole detected! Triggering ESP32-CAM.");
  } else if (vibDiff > 2.0 && !potholeTriggerActive) { // Medium spike
    status = "Bump";
  }

  // Reset the ESP32-CAM trigger wire after 2 seconds
  if (potholeTriggerActive && (millis() - potholeTriggerTime > 2000)) {
    digitalWrite(CAM_TRIGGER, LOW);
    potholeTriggerActive = false;
  }

  // Update local OLED display
  display.clearDisplay();
  display.setCursor(0, 0);
  
  display.print("Dist: "); display.print(distance, 1); display.println(" cm");
  display.print("Vib: "); display.print(totalVib, 1); display.print(" (D:"); display.print(vibDiff, 1); display.println(")");
  display.print("Road: "); display.println(status);
  display.print("IR: "); display.println(ir == LOW ? "Obstacle" : "Clear");

  display.setCursor(0, 48);
  if (gps.location.isValid()) {
    display.print("Lat:"); display.print(gps.location.lat(), 4);
  } else {
    display.print("GPS: Wait Lock");
  }
  display.display();

  // Send data to dashboard clients every 500ms
  static unsigned long lastBroadcastTime = 0;
  if (millis() - lastBroadcastTime > 500) {
    lastBroadcastTime = millis();

    String json = "{";
    json += "\"distance\":" + String(distance, 1) + ",";
    
    // Scale acceleration for display compatibility (e.g. multiplied by 10)
    json += "\"vibration\":" + String((int)(totalVib * 10)) + ",";
    json += "\"vibrationChange\":" + String((int)(vibDiff * 10)) + ",";
    
    json += "\"irStatus\":\"" + String(ir == LOW ? "Obstacle Detected" : "Clear") + "\",";
    json += "\"roadStatus\":\"" + status + "\",";

    // GPS Latitude and Longitude mapping
    if (gps.location.isValid()) {
      json += "\"latitude\":" + String(gps.location.lat(), 6) + ",";
      json += "\"longitude\":" + String(gps.location.lng(), 6) + ",";
      json += "\"gpsStatus\":true,";
    } else {
      // Default fallback centered in Tamil Nadu while satellite lock is loading
      json += "\"latitude\":13.0402,"; 
      json += "\"longitude\":80.2762,";
      json += "\"gpsStatus\":false,";
    }

    json += "\"esp32Status\":true,";
    json += "\"esp32CamStatus\":true,";
    json += "\"wifiStatus\":true";
    json += "}";

    webSocket.broadcastTXT(json);
  }

  delay(50); // Small loop pacing
}
