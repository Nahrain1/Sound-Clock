#include <Arduino.h>
#include <HardwareSerial.h>
#include <DFRobotDFPlayerMini.h>

// ----------------- Pins (keep these unless you wired differently)
static const int DF_RX = 17;  // ESP32 TX2 -> DFPlayer RX
static const int DF_TX = 16;  // ESP32 RX2 -> DFPlayer TX

HardwareSerial mp3Serial(2);      // UART2 on ESP32
DFRobotDFPlayerMini df;

// Optional: a quick blink on the onboard LED (GPIO2) so you see activity
const int LED = 2;

/* void setup() {
  pinMode(LED, OUTPUT);
  digitalWrite(LED, LOW);

  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("DFPlayer Mini - Speaker Test");

  // Start UART2 for DFPlayer
  // 9600 baud is required by DFPlayer; specify RX/TX pins explicitly.
  mp3Serial.begin(9600, SERIAL_8N1, DF_TX, DF_RX);

  Serial.println("Initializing DFPlayer...");
  if (!df.begin(mp3Serial)) {  // Use uart to communicate.
    Serial.println("DFPlayer not found. Check wiring, SD card, and baud.");
    while (true) {
      digitalWrite(LED, HIGH);
      delay(250);
      digitalWrite(LED, LOW);
      delay(250);
    }
  }
  Serial.println("DFPlayer online.");

  // Basic settings
  df.setTimeOut(500);
  df.volume(15);           // 0..30 (start around 20–25; louder = more current)
  df.EQ(DFPLAYER_EQ_NORMAL);

  // Play first track on the card (e.g., /001.mp3)
  Serial.println("Playing track #1 (001.mp3)...");
  df.play(1);

  // Blink LED while playing a bit
  for (int i = 0; i < 20; ++i) {
    digitalWrite(LED, HIGH); delay(100);
    digitalWrite(LED, LOW);  delay(100);
  }
} */

/* void loop() {
  if (df.available()) {
    uint8_t type = df.readType();
    int value = df.read();
    Serial.print("DF msg type="); Serial.print(type);
    Serial.print(" value="); Serial.println(value);
  }

  delay(50);
} */
