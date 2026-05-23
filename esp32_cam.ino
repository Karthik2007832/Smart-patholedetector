#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h> // Standard Web Server Library
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

// ---------- Wi-Fi Credentials ----------
const char* ssid = "Rocking_Karthik";
const char* password = "zagi3642";

// ---------- Hardware Trigger Pin ----------
#define TRIGGER_PIN 13 // Connected to ESP32 GPIO27

// ---------- Onboard Flash LED Pin ----------
#define FLASH_LED 4

// ---------- Web Server ----------
WebServer server(80); // Listen on HTTP port 80

// ---------- AI Thinker ESP32-CAM Pins Configuration ----------
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27

#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5

#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// ---------- Initialize Camera Sensor ----------
void startCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  // Adjust frame size and buffer depending on PSRAM availability (to avoid crash)
  if(psramFound()) {
    config.frame_size = FRAMESIZE_VGA;  // 640x480 resolution
    config.jpeg_quality = 10;           // 0-63 (lower is higher quality)
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_QVGA; // 320x240 resolution
    config.jpeg_quality = 12;
    config.fb_count = 1;
  }

  // Camera init
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x\n", err);
    return;
  }
  Serial.println("Camera initialized successfully.");
}

// ---------- HTTP /capture Handler (Zero-RAM on-the-fly streaming) ----------
void handleCapture() {
  Serial.println("GET Request received on /capture. Triggering shutter...");
  
  // Flash ON (optional - turn on/off depending on your lighting preference)
  digitalWrite(FLASH_LED, HIGH);
  delay(150); // Let camera sensor adjust exposure to the flash

  camera_fb_t * fb = esp_camera_fb_get();
  
  // Flash OFF
  digitalWrite(FLASH_LED, LOW);

  if(!fb) {
    Serial.println("Camera capture failed!");
    server.send(500, "text/plain", "Camera Capture Failed");
    return;
  }

  // Serve headers (Allow CORS so web browsers don't block the request)
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET,OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "*");
  server.setContentLength(fb->len);
  server.send(200, "image/jpeg", "");

  // Stream raw bytes directly to Wi-Fi client
  WiFiClient client = server.client();
  client.write(fb->buf, fb->len);

  // Return buffer to camera driver
  esp_camera_fb_return(fb);
  Serial.println("Image streamed to dashboard successfully.");
}

// ---------- Setup ----------
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0); // Disable brownout detector to prevent crash on current spikes

  Serial.begin(115200);

  // Hardware Trigger Input configuration
  pinMode(TRIGGER_PIN, INPUT);

  // Onboard Flash LED
  pinMode(FLASH_LED, OUTPUT);
  digitalWrite(FLASH_LED, LOW);

  // Connect to WiFi
  WiFi.begin(ssid, password);
  Serial.print("Connecting WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.println("WiFi Connected successfully!");
  Serial.print("ESP32-CAM IP Address: ");
  Serial.println(WiFi.localIP());

  // Initialize camera
  startCamera();

  // Define server endpoints
  server.on("/capture", HTTP_GET, handleCapture);
  
  // Handle pre-flight CORS requests
  server.on("/capture", HTTP_OPTIONS, []() {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "GET,OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "*");
    server.send(204);
  });

  server.begin();
  Serial.println("ESP32-CAM Web Server ready!");
}

// ---------- Loop ----------
void loop() {
  // Service web server requests
  server.handleClient();

  // Optional: Read physical trigger pin status
  static bool lastTriggerState = LOW;
  bool currentTriggerState = digitalRead(TRIGGER_PIN);

  if (currentTriggerState == HIGH && lastTriggerState == LOW) {
    Serial.println("Physical Trigger Pin pulled HIGH by main ESP32!");
    // Trigger flash to indicate sensor sync
    digitalWrite(FLASH_LED, HIGH);
    delay(200);
    digitalWrite(FLASH_LED, LOW);
  }
  lastTriggerState = currentTriggerState;

  delay(10); // Run loop quickly to service client request handlers
}