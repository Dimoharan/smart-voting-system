#include <SPI.h>
#include <MFRC522.h>

#define SS_PIN   13   // fixed to your working pin
#define RST_PIN  27

MFRC522 rfid(SS_PIN, RST_PIN);

String uidHex(const byte *u, byte len){
  String s=""; for (byte i=0;i<len;i++){ if(u[i]<0x10) s+='0'; s+=String(u[i],HEX); }
  s.toUpperCase(); return s;
}

void setup() {
  Serial.begin(115200);
  delay(200);
  SPI.begin(18, 19, 23, SS_PIN);       // SCK, MISO, MOSI, SS
  rfid.PCD_Init(SS_PIN, RST_PIN);
  delay(50);
  byte ver = rfid.PCD_ReadRegister(rfid.VersionReg);
  Serial.printf("RC522 VersionReg=0x%02X (SS=%d)\n", ver, SS_PIN);
  Serial.println("Hold card on the reader...");
}

void loop() {
  if (!rfid.PICC_IsNewCardPresent()) { delay(30); return; }
  if (!rfid.PICC_ReadCardSerial())   { delay(30); return; }

  String uid = uidHex(rfid.uid.uidByte, rfid.uid.size);
  MFRC522::PICC_Type t = rfid.PICC_GetType(rfid.uid.sak);
  Serial.print("UID: "); Serial.print(uid);
  Serial.print("  Type: "); Serial.println(rfid.PICC_GetTypeName(t));

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  delay(400);
}
