# Smart voting system | ESP32

This academic prototype pairs a card scan with fingerprint verification. The verification station reads the card-to-template mapping from ESP32 Preferences and uses ESP-NOW to communicate with the other stations.

## How verification works

~~~mermaid
flowchart TD
  A[Scan RFID card] --> B{Registered card?}
  B -->|No| C[Return to idle]
  B -->|Yes| D[Read fingerprint]
  D --> E{Template matches card?}
  E -->|Yes| F[Send VERIFIED to station 2]
  E -->|No| G{Attempt left?}
  G -->|Yes| D
  G -->|No| C
~~~

[Reader sketch](RFID/RFID.ino) · [Verification firmware](Final/Final.ino)

The check compares the detected fingerprint ID with the ID linked to the scanned card. A recognised fingerprint from a different registered user should fail. The firmware allows two attempts.

## Try the reader first

1. Install the ESP32 board package and MFRC522 library in Arduino IDE.
2. Open `RFID/RFID.ino` and match your wiring to its pin definitions. Use a test card.
3. For the verification station, install LiquidCrystal I2C and Adafruit Fingerprint. Open `Final/Final.ino` and configure the four peer addresses. The supplied addresses are placeholders. Prepare the test card mapping in the fpmap and fpname Preferences namespaces and enrol the matching template on the sensor separately.
4. The verification sketch uses GPIO 13 and 27 for RFID select and reset, GPIO 16 and 17 for the fingerprint UART, and a 16 × 2 LCD at I²C address 0x27.

This snapshot covers the reader and verification station only. Networked voting and door controllers are excluded. Use synthetic identities on an isolated bench. This prototype has not been validated for elections.
