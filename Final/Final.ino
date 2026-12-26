#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Preferences.h>
#include <Adafruit_Fingerprint.h>
#include <WiFi.h>
#include <esp_wifi.h>   // for WIFI_IF_STA and wifi_tx_info_t
#include <esp_now.h>

/* ---------------- MACs ---------------- */
uint8_t MAC_S1[6] = {0x02,0,0,0,0,1}; // Verification
uint8_t MAC_S2[6] = {0x02,0,0,0,0,2}; // Occupancy door
uint8_t MAC_S3[6] = {0x02,0,0,0,0,3}; // Vote slot (not used here yet)
uint8_t MAC_S4[6] = {0x02,0,0,0,0,4}; // Vault (not used here yet)

/* ------------- ESP-NOW helpers -------- */
static void espnowInit() {
  WiFi.mode(WIFI_STA);                 // ESP-NOW needs STA mode
  if (esp_now_init() != ESP_OK) Serial.println("ESP-NOW init failed");
  else                               Serial.println("ESP-NOW init OK");
}
static void onSent(const wifi_tx_info_t* /*info*/, esp_now_send_status_t status) {
  Serial.print("ESP-NOW send: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "OK" : "FAIL");
}
static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  String msg((const char*)data, len);
  Serial.print("RX from ");
  if (info) {
    for (int i = 0; i < 6; i++) { if (i) Serial.print(":"); Serial.printf("%02X", info->src_addr[i]); }
  }
  Serial.print(" | "); Serial.println(msg);
}
static void addPeer(const uint8_t mac[6]) {
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.ifidx   = WIFI_IF_STA;   // important on IDF v5
  p.channel = 0;
  p.encrypt = false;
  if (esp_now_add_peer(&p) != ESP_OK) Serial.println("Peer add failed");
}
static void sendMsg(const uint8_t mac[6], const char* s) {
  esp_now_send(mac, (const uint8_t*)s, strlen(s));
}

/* ------------- Pins / HW --------------- */
#define LCD_ADDR 0x27
#define LCD_COLS 16
#define LCD_ROWS 2

#define RFID_SS_PIN   13
#define RFID_RST_PIN  27
// SPI default: SCK=18, MISO=19, MOSI=23

#define FP_RX 16   // AS608 TX -> ESP32 RX2
#define FP_TX 17   // AS608 RX -> ESP32 TX2

/* ------------- Objects ----------------- */
LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);
MFRC522 rfid(RFID_SS_PIN, RFID_RST_PIN);
Preferences prefs;
HardwareSerial FPSerial(2);
Adafruit_Fingerprint finger(&FPSerial);

/* ------------- Local helpers ----------- */
static void lcdMsg(const String& l1, const String& l2 = "") {
  lcd.clear();
  lcd.setCursor(0,0); lcd.print(l1.substring(0, LCD_COLS));
  lcd.setCursor(0,1); lcd.print(l2.substring(0, LCD_COLS));
  Serial.println("[LCD] " + l1 + " | " + l2);
}

static String uidToHex(const byte *uid, byte len){
  String s;
  for (byte i = 0; i < len; i++) { if (uid[i] < 0x10) s += '0'; s += String(uid[i], HEX); }
  s.toUpperCase();
  return s;
}

static bool waitForCard(String &uid, uint32_t timeout_ms = 15000){
  unsigned long t0 = millis();
  while (millis() - t0 < timeout_ms) {
    if (!rfid.PICC_IsNewCardPresent()) { delay(20); continue; }
    if (!rfid.PICC_ReadCardSerial())   { delay(20); continue; }
    uid = uidToHex(rfid.uid.uidByte, rfid.uid.size);
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
    return true;
  }
  return false;
}

static bool captureAndSearch(uint16_t &foundID, uint16_t &conf){
  int p; unsigned long t0 = millis();
  while ((millis() - t0) < 8000) {
    p = finger.getImage();
    if (p == FINGERPRINT_OK) break;
    if (p != FINGERPRINT_NOFINGER) delay(60);
  }
  if (p != FINGERPRINT_OK) return false;
  if (finger.image2Tz()     != FINGERPRINT_OK) return false;
  if (finger.fingerFastSearch() != FINGERPRINT_OK) return false;

  foundID = finger.fingerID;
  conf    = finger.confidence;
  return true;
}

static void initRFID() {
  pinMode(RFID_SS_PIN, OUTPUT);
  digitalWrite(RFID_SS_PIN, HIGH);
  SPI.begin(18, 19, 23, RFID_SS_PIN);
  rfid.PCD_Init(RFID_SS_PIN, RFID_RST_PIN);
  delay(50);
  byte v = rfid.PCD_ReadRegister(rfid.VersionReg);
  Serial.printf("MFRC522 Version: 0x%02X\n", v);
}

/* ------------- setup / loop ------------ */
void setup() {
  Serial.begin(115200);

  // LCD
  Wire.begin(21, 22);
  lcd.init(); lcd.backlight();
  lcdMsg("Booting...", "Please wait");

  // RFID
  initRFID();

  // Fingerprint
  FPSerial.begin(57600, SERIAL_8N1, FP_RX, FP_TX);
  finger.begin(57600);
  if (!finger.verifyPassword()) {
    lcdMsg("Fingerprint ERR", "Check wiring");
    Serial.println("AS608 not found.");
  }

  // ESP-NOW
  espnowInit();
  esp_now_register_send_cb(onSent);
  esp_now_register_recv_cb(onRecv);  // so we can see "ENTERED" from S2
  addPeer(MAC_S2);                   // we send VERIFIED to Stage-2

  lcdMsg("Welcome!", "Place card");
}

void loop() {
  // 1) Wait for card
  String uid;
  if (!waitForCard(uid, 20000)) {
    lcdMsg("Welcome!", "Place card");
    return;
  }
  Serial.println("Card UID: " + uid);

  // 2) Look up UID -> template ID + name
  prefs.begin("fpmap", true);
  int tid = prefs.getInt(uid.c_str(), -1);
  prefs.end();

  prefs.begin("fpname", true);
  String name = prefs.getString(uid.c_str(), "");
  prefs.end();

  if (tid <= 0) {
    lcdMsg("Card not reg.", "Ask admin");
    delay(1500);
    lcdMsg("Welcome!", "Place card");
    return;
  }
  if (name.length() == 0) name = "User";

  // 3) Prompt finger
  lcdMsg("Hello " + name, "Place finger");
  Serial.printf("Expecting fingerprint ID=%d for %s\n", tid, name.c_str());

  bool ok = false;
  for (int attempt = 1; attempt <= 2; attempt++) {
    uint16_t foundID = 0, conf = 0;
    if (captureAndSearch(foundID, conf)) {
      Serial.printf("Found ID=%d, conf=%d\n", foundID, conf);
      if (foundID == (uint16_t)tid) { ok = true; break; }
    }
    lcdMsg("Fingerprint fail", "Try again");
    delay(1200);
    lcdMsg("Hello " + name, "Place finger");
  }

  if (ok) {
    lcdMsg("Verified \x5", "Welcome " + name); // \x5 = ✓ on some LCDs, else literal '✓' is fine
    Serial.println("Access OK");

    // Notify Stage-2 a verified person is coming (15s window there)
    sendMsg(MAC_S2, "VERIFIED");

    delay(1200);
    lcdMsg("Proceed to VOTE", "Thank you");
    delay(1800);
  } else {
    lcdMsg("Access denied", "ID mismatch");
    Serial.println("Access denied (finger mismatch).");
    delay(1500);
  }

  // Back to idle
  lcdMsg("Welcome!", "Place card");
}
