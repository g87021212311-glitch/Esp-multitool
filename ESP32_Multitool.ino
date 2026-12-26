/*
  ESP32 Multitool - safe starter edition
  Hardware: ESP32, ST7735 TFT, nRF24L01, IR LED, IR receiver, buttons.

  This version includes:
  - TFT status screen
  - nRF24L01 test ping transmitter
  - IR signal recording and playback

  It intentionally does not include Wi-Fi disruption, deauthentication,
  beacon-spam, or probe-spam functions.

  Libraries:
  - Adafruit GFX Library
  - Adafruit ST7735 and ST7789 Library
  - RF24
  - IRremote (legacy API compatible version)
*/

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <RF24.h>
#include <IRremote.h>

// ---------------- PINS ----------------
#define TFT_CS    15
#define TFT_DC     2
#define TFT_RST    4
#define TFT_SCK   18
#define TFT_MISO  19
#define TFT_MOSI  23

#define CE_PIN     5
#define CSN_PIN   13   // GPIO16 may be used by PSRAM on some ESP32 modules

#define IR_LED    33
#define IR_RECV   34

#define BTN_OFF   25
#define BTN_NRF   26
#define BTN_IR    27
#define BTN_REC   32
#define BTN_PLAY  35   // GPIO35 has no internal pull-up; use an external 10k pull-up

// ---------------- OBJECTS ----------------
Adafruit_ST7735 tft(TFT_CS, TFT_DC, TFT_RST);
RF24 radio(CE_PIN, CSN_PIN);
IRrecv irrecv(IR_RECV, 1024, 50, true);
IRsend irsend(IR_LED);
decode_results results;

// ---------------- STATE ----------------
uint8_t mode = 0; // 0 = idle, 1 = IR
uint16_t irRaw[300];
uint16_t irLen = 0;
bool irHasCode = false;

const byte address[6] = "NODE1";

uint32_t nrfButtonStart = 0;
uint32_t irButtonStart = 0;
bool nrfLongPress = false;
bool irLongPress = false;

bool previousRec = false;
bool previousPlay = false;
bool previousOff = false;

// ---------------- DISPLAY ----------------
void drawStatus() {
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(4, 5);
  tft.print("ESP32 MULTITOOL");

  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(4, 28);
  tft.print("Mode: ");
  tft.print(mode == 1 ? "IR" : "IDLE");

  tft.setCursor(4, 48);
  tft.print("IR code: ");
  tft.print(irHasCode ? "SAVED" : "EMPTY");

  tft.setCursor(4, 68);
  tft.print("nRF24: ");
  tft.print(radio.isChipConnected() ? "CONNECTED" : "NOT FOUND");

  tft.setCursor(4, 100);
  tft.setTextColor(ST77XX_YELLOW);
  tft.print("NRF: short press");
  tft.setCursor(4, 112);
  tft.print("IR: hold to record");
}

// ---------------- IR ----------------
void recordIR() {
  tft.fillScreen(ST77XX_BLACK);
  tft.setCursor(4, 5);
  tft.setTextColor(ST77XX_YELLOW);
  tft.print("Listening for IR...");

  irrecv.resume();
  uint32_t startTime = millis();

  while (millis() - startTime < 8000) {
    if (irrecv.decode(&results)) {
      irLen = results.rawlen;
      if (irLen > 300) irLen = 300;

      for (uint16_t i = 0; i < irLen; i++) {
        irRaw[i] = results.rawbuf[i] * RAWTICK;
      }

      irHasCode = (irLen > 0);
      irrecv.resume();
      break;
    }
    delay(5);
  }

  drawStatus();
}

void playIR() {
  if (!irHasCode || irLen == 0) return;
  irsend.sendRaw(irRaw, irLen, 38);
}

// ---------------- NRF24 TEST ----------------
void sendNrfPing() {
  if (!radio.isChipConnected()) return;

  radio.stopListening();
  char message[24];
  snprintf(message, sizeof(message), "MULTITOOL %lu", millis());
  radio.write(&message, sizeof(message));
}

// ---------------- BUTTONS ----------------
void handleButtons() {
  bool nrfPressed = (digitalRead(BTN_NRF) == LOW);
  if (nrfPressed && nrfButtonStart == 0) {
    nrfButtonStart = millis();
    nrfLongPress = false;
  }

  if (nrfPressed && !nrfLongPress && millis() - nrfButtonStart > 600) {
    nrfLongPress = true;
    mode = 0;
    drawStatus();
  }

  if (!nrfPressed && nrfButtonStart != 0) {
    if (!nrfLongPress && millis() - nrfButtonStart < 600) {
      sendNrfPing();
    }
    nrfButtonStart = 0;
  }

  bool irPressed = (digitalRead(BTN_IR) == LOW);
  if (irPressed && irButtonStart == 0) {
    irButtonStart = millis();
    irLongPress = false;
  }

  if (irPressed && !irLongPress && millis() - irButtonStart > 600) {
    irLongPress = true;
    mode = 1;
    recordIR();
  }

  if (!irPressed && irButtonStart != 0) {
    if (!irLongPress && millis() - irButtonStart < 600) {
      mode = 1;
      playIR();
      drawStatus();
    }
    irButtonStart = 0;
  }

  bool recPressed = (digitalRead(BTN_REC) == LOW);
  if (recPressed && !previousRec) {
    mode = 1;
    recordIR();
  }
  previousRec = recPressed;

  bool playPressed = (digitalRead(BTN_PLAY) == LOW);
  if (playPressed && !previousPlay) {
    mode = 1;
    playIR();
    drawStatus();
  }
  previousPlay = playPressed;

  bool offPressed = (digitalRead(BTN_OFF) == LOW);
  if (offPressed && !previousOff) {
    mode = 0;
    drawStatus();
  }
  previousOff = offPressed;
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);

  pinMode(BTN_OFF, INPUT_PULLUP);
  pinMode(BTN_NRF, INPUT_PULLUP);
  pinMode(BTN_IR, INPUT_PULLUP);
  pinMode(BTN_REC, INPUT_PULLUP);
  pinMode(BTN_PLAY, INPUT); // GPIO35 requires an external pull-up resistor

  SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, TFT_CS);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);

  radio.begin();
  radio.setChannel(2);
  radio.setPALevel(RF24_PA_LOW);
  radio.setDataRate(RF24_250KBPS);
  radio.openWritingPipe(address);
  radio.stopListening();

  irrecv.enableIRIn();

  drawStatus();
}

// ---------------- LOOP ----------------
void loop() {
  handleButtons();

  if (irrecv.decode(&results)) {
    irrecv.resume();
  }

  delay(5);
}
