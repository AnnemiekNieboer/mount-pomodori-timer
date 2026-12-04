// imports
#include <Arduino.h>
#include "Arduino_GFX_Library.h"
#include "pin_config.h"
#include <Wire.h>
#include "TouchDrvCSTXXX.hpp"
#include "TouchDrvInterface.hpp"
#include "ExtensionIOXL9555.hpp"

#include <FS.h>
#include <SD_MMC.h>

// TOUCH
#define TOUCH_SDA IIC_SDA
#define TOUCH_SCL IIC_SCL
#define TOUCH_IRQ TP_INT

// POWER
#include "XPowersLib.h"

// STATE
enum State { IDLE, FOCUS, DONE };

// POWER
XPowersPMU power;

// DISPLAY
Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1,
  LCD_SDIO2, LCD_SDIO3);

Arduino_CO5300 *gfx = new Arduino_CO5300(
  bus, LCD_RESET, 0, LCD_WIDTH, LCD_HEIGHT, 6, 0, 0, 0);

// TOUCH
TouchDrvInterface *touchDrv;
int16_t x[1], y[1];
ExtensionIOXL9555 extension;
uint8_t tp_reset = TP_RST;

bool touchReady = false;
unsigned long lastTouchRead = 0;

// TOUCH CALLBACKS
void TouchDrvDigitalWrite(uint8_t gpio, uint8_t level)
{
  if (gpio & 0x80) extension.digitalWrite(gpio & 0x7F, level);
  else digitalWrite(gpio, level);
}

uint8_t TouchDrvDigitalRead(uint8_t gpio)
{
  if (gpio & 0x80) return extension.digitalRead(gpio & 0x7F);
  else return digitalRead(gpio);
}

void TouchDrvPinMode(uint8_t gpio, uint8_t mode)
{
  if (gpio & 0x80) extension.pinMode(gpio & 0x7F, mode);
  else pinMode(gpio, mode);
}

// STATE + TIMER
State currentState = IDLE;
bool screenNeedsUpdate = true;

unsigned long lastUpdate = 0;
const int FOCUS_DURATION = 8;
const int DONE_DURATION = 5;
int remainingTime = FOCUS_DURATION;

bool zeroReached = false;
unsigned long timerZeroTime;

// TIMER
void updateTimer(State nextState) { 
  gfx->setTextColor(0xffff, 0x0000);
  gfx->setTextSize(3);

  if (millis() - lastUpdate > 1000) {

    int minutes = remainingTime / 60;
    int seconds = remainingTime % 60;

    char displayTime[6];
    sprintf(displayTime, "%02d:%02d", minutes, seconds);

    gfx->setCursor(205, 400);
    gfx->print(displayTime);

    if (remainingTime > 0) {
      remainingTime--;
    } else {
      if (!zeroReached) {
        timerZeroTime = millis();
        zeroReached = true;
      }

      if (millis() - timerZeroTime > 2000) {
        if (nextState == DONE) remainingTime = DONE_DURATION;

        currentState = nextState;
        screenNeedsUpdate = true;
        zeroReached = false;
      }
    }

    lastUpdate = millis();
  }
}

void clearTimerArea() {
  gfx->fillRect(200, 380, 200, 80, RGB565_BLACK);
}

// SD IMAGES FETCHING

uint16_t imageBuffer[300 * 300]; // buffer voor image
const char* lastImage = "";

void showImage(const char* filename) {

  // alleen laden als het een ander frame is
  if (strcmp(filename, lastImage) == 0) return;

  File f = SD_MMC.open(filename);

  if (!f) {
    Serial.println("Failed to open file");
    return;
  }

  f.read((uint8_t*)imageBuffer, 300 * 300 * sizeof(uint16_t));
  f.close();

  int xPos = (466 - 300) / 2;
  int yPos = (466 - 300) / 2;

  gfx->draw16bitRGBBitmap(xPos, yPos, imageBuffer, 300, 300);

  lastImage = filename;
}

// ANIMATIONS

// ANIMATION IDLE
bool eyesClosed = false;
unsigned long lastAnimationUpdate;
unsigned long nextBlinkTime;

void blinkAnimation() {
  unsigned long now = millis();

  if (!eyesClosed && now >= nextBlinkTime) {
    eyesClosed = true;
    lastAnimationUpdate = now;
  }

  if (eyesClosed && now - lastAnimationUpdate >= 250) {
    eyesClosed = false;
    nextBlinkTime = now + random(300, 5000);
  }
}

void drawFaceBitmap() {
  static bool lastState = !eyesClosed;

  if (eyesClosed != lastState) {
    lastState = eyesClosed;

    if (eyesClosed) {
      showImage("/FaceIdleClosed.raw");
    } else {
      showImage("/FaceIdleOpened.raw");
    }
  }
}

// ANIMATION FOCUS

bool focusIntroDone = false;
int focusFrameIndex = 0;

bool focusOutroDone = false;
int focusOutroIndex = 3;  // start bij frame 4 (index 3)
unsigned long lastOutroFrameTime = 0;

unsigned long lastFocusFrameTime = 0;
int focusFrameDelay = 200;

const char* focusFrames[] = {
  "/FaceFocus1.raw",
  "/FaceFocus2.raw",
  "/FaceFocus3.raw",
  "/FaceFocus4.raw",
  "/FaceFocus5.raw"
};

void animateFocusFace() {

  // ---------- INTRO ----------
  if (!focusIntroDone) {

    if (millis() - lastFocusFrameTime > 200) {
      lastImage = ""; // force redraw
      showImage(focusFrames[focusFrameIndex]);

      focusFrameIndex++;

      if (focusFrameIndex >= 4) {  // 👈 nu tot frame 4
        focusIntroDone = true;
        focusFrameIndex = 3; // start op frame 4 (index 3)
        focusFrameDelay = random(400, 800);
      }

      lastFocusFrameTime = millis();
    }

    return;
  }

  // ---------- LOOP (4 ↔ 5) ----------
  if (millis() - lastFocusFrameTime > focusFrameDelay) {

    focusFrameIndex = (focusFrameIndex == 3) ? 4 : 3;

    focusFrameDelay = random(400, 1200);

    lastImage = ""; // force redraw
    showImage(focusFrames[focusFrameIndex]);

    lastFocusFrameTime = millis();
  }
}

void animateFocusOutro() {

  if (millis() - lastOutroFrameTime > 200) {

    lastImage = "";
    showImage(focusFrames[focusOutroIndex]);

    focusOutroIndex--;

    if (focusOutroIndex < 0) {
      focusOutroDone = true;
      return;
    }

    lastOutroFrameTime = millis();
  }
}

// ANIMATION DONE
int doneFrameIndex = 0;
int doneDirection = 1;
unsigned long lastDoneFrameTime = 0;


const char* doneFrames[] = {
  "/FaceRest.raw",
  "/FaceRestUp.raw",
  "/FaceRestUpHighest.raw"
};

int currentFrameDelay = 150;

void animateDoneFace() {

  if (millis() - lastDoneFrameTime > currentFrameDelay) {

    // eerst index aanpassen
    doneFrameIndex += doneDirection;

    // ping-pong
    if (doneFrameIndex >= 2) {
      doneFrameIndex = 2;
      doneDirection = -1;
    }
    else if (doneFrameIndex <= 0) {
      doneFrameIndex = 0;
      doneDirection = 1;
    }

    // 👉 NIEUWE delay bepalen (1x per frame!)
    if (doneFrameIndex == 0) {
      currentFrameDelay = random(600, 1000);
    }
    else if (doneFrameIndex == 2) {
      currentFrameDelay = random(1200, 1500);
    }
    else {
      currentFrameDelay = 150;
    }

    showImage(doneFrames[doneFrameIndex]);

    lastDoneFrameTime = millis();
  }
}

// TOUCH STATE
bool wasTouched = false;

// SETUP
void setup() {
  Serial.begin(115200);

  gfx->begin();
  gfx->fillScreen(RGB565_BLACK);
  gfx->setBrightness(128);
  gfx->setRotation(3);

  // TOUCH FIRST
  Wire.begin(TOUCH_SDA, TOUCH_SCL);

  extension.begin(Wire, XL9555_UNKOWN_ADDRESS);

  touchDrv = new TouchDrvCSTXXX();
  touchDrv->setGpioCallback(TouchDrvPinMode, TouchDrvDigitalWrite, TouchDrvDigitalRead);

  const uint8_t touch_reset_pin = tp_reset | 0x80;
  const uint8_t touch_irq_pin = TOUCH_IRQ;

  touchDrv->setPins(touch_reset_pin, touch_irq_pin);

  for (int i = 0; i < 3; i++) {
    if (touchDrv->begin(Wire, 0x5A, TOUCH_SDA, TOUCH_SCL)) {
      Serial.println("Touch OK");
      touchReady = true;
      break;
    }
    delay(300);
  }

  // POWER

  bool result = power.begin(Wire, AXP2101_SLAVE_ADDRESS, IIC_SDA, IIC_SCL);

  if (!result) {
    Serial.println("PMU niet gevonden");
    while (1);
  }

  // interrupts resetten
  power.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
  power.clearIrqStatus();

  // power button activeren
  power.enableIRQ(
    XPOWERS_AXP2101_PKEY_SHORT_IRQ |
    XPOWERS_AXP2101_PKEY_LONG_IRQ
  );

  // SD
  SD_MMC.setPins(SDMMC_CLK, SDMMC_CMD, SDMMC_DATA);

  for (int i = 0; i < 3; i++) {
    if (SD_MMC.begin("/sdcard", true)) {
      Serial.println("SD OK");
      break;
    }
    delay(500);
  }

  nextBlinkTime = millis() + random(300, 5000);
}

// LOOP
void loop() {

  // POWER
  uint32_t status = power.getIrqStatus();

  if (power.isPekeyLongPressIrq()) {
    Serial.println("Long press detected -> shutdown");

    gfx->fillScreen(RGB565_BLACK);
    delay(150);

    power.shutdown();
  }

  power.clearIrqStatus();

  // POWER END

  uint8_t touched = 0;

  if (touchReady && millis() - lastTouchRead > 50) {
    touched = touchDrv->getPoint(x, y, 1);
    lastTouchRead = millis();
  }

  bool tapped = (touched > 0 && !wasTouched);
  wasTouched = (touched > 0);

  switch (currentState) {

    case IDLE:
      if (screenNeedsUpdate) {
        clearTimerArea();
        screenNeedsUpdate = false;
      }

      blinkAnimation();
      drawFaceBitmap();

      if (tapped) {
        currentState = FOCUS;
        remainingTime = FOCUS_DURATION;
        lastUpdate = millis();
        screenNeedsUpdate = true;
      }
      break;

    case FOCUS:
      if (screenNeedsUpdate) {
        gfx->setTextSize(10);

        focusIntroDone = false;
        focusFrameIndex = 0;
        lastFocusFrameTime = millis();

        screenNeedsUpdate = false;
      }

      animateFocusFace();
      updateTimer(DONE);
      break;

    case DONE:
    if (screenNeedsUpdate) {
      screenNeedsUpdate = false;

      // reset outro animatie
      focusOutroDone = false;
      focusOutroIndex = 4;
      lastOutroFrameTime = millis();

      // reset done animatie (later pas starten)
      doneFrameIndex = 0;
      doneDirection = 1;
    }

    // eerst bril afzetten
    if (!focusOutroDone) {
      animateFocusOutro();
    } else {
      // daarna pas normale DONE animatie
      animateDoneFace();
      updateTimer(IDLE);
    }
      break;
  }
}