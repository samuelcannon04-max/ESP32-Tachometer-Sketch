// ============================================================
// 1985 F-150 Digital Gauge Display
// ESP32
// ILI9341 TFT
// Single sketch optimized version
// ============================================================


#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>


// ============================================================
// TFT PINS
// ============================================================

#define TFT_CS   5
#define TFT_DC   17
#define TFT_RST  4

Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);

// ============================================================
// INPUT PINS
// ============================================================

#define RPM_PIN 27
#define FUEL_PIN 34 



// ============================================================
// GAUGE SETTINGS
// ============================================================

#define RPM_MAX 4500
#define PULSES_PER_REV 3


#define CENTER_X 160
#define CENTER_Y 130


#define NEEDLE_LENGTH 85
#define NEEDLE_HUB 6



// Arc

#define ARC_RADIUS 95

#define ARC_START 210.0f
#define ARC_SWEEP 240.0f



// Colors

#define C_BG ILI9341_BLACK
#define C_TEXT ILI9341_WHITE

#define C_ORANGE 0xFD00
#define C_RED ILI9341_RED
#define C_GREEN 0x07E0

#define C_DIM 0x2104



// Fuel calibration

#define FUEL_EMPTY 370
#define FUEL_FULL 920



// ============================================================
// RPM READER
// ============================================================
volatile unsigned long lastPulse = 0;
volatile unsigned long pulsePeriod = 0;


#define MIN_PULSE_US 2500 // change back to 2500 if bad


void IRAM_ATTR rpmISR() {
  unsigned long now = micros();
  unsigned long delta = now - lastPulse;

  if (delta < MIN_PULSE_US)
    return;

  pulsePeriod = delta;
  lastPulse = now;
}
// ============================================================
// RPM STATE
// ============================================================

float filteredRPM = 0;



float getRPM() {

  unsigned long period;
  unsigned long last;


  noInterrupts();

  period = pulsePeriod;
  last = lastPulse;

  interrupts();



  float rpm = 0;



  if (period > 0) {
    rpm =
      60000000UL / (period * PULSES_PER_REV);
  }



  if (rpm > RPM_MAX)
    rpm = RPM_MAX;



  // timeout - correctly uses the protected 'last' captured above
  // rather than re-reading the volatile lastPulse unprotected.
  if ((micros() - last) > 500000)
    rpm = 0;



  // smooth needle movement

  filteredRPM +=
    (rpm - filteredRPM) * 0.15f;



  return filteredRPM;
}



// ============================================================
// FUEL READER
// ============================================================

#define FUEL_SAMPLES 16


int fuelSamples[FUEL_SAMPLES];

int fuelIndex = 0;

long fuelTotal = 0;


float filteredFuel = 0;



void initFuel() {

  for (int i = 0; i < FUEL_SAMPLES; i++) {
    fuelSamples[i] = 0;
  }
}



float getFuel() {

  fuelTotal -= fuelSamples[fuelIndex];


  fuelSamples[fuelIndex] =
    analogRead(FUEL_PIN);


  fuelTotal +=
    fuelSamples[fuelIndex];



  fuelIndex++;

  if (fuelIndex >= FUEL_SAMPLES)
    fuelIndex = 0;



  float adc =
    fuelTotal / (float)FUEL_SAMPLES;



  float fuel =
    map(
      adc,
      FUEL_EMPTY,
      FUEL_FULL,
      0,
      100);



  fuel =
    constrain(fuel, 0, 100);



  filteredFuel +=
    (fuel - filteredFuel) * 0.1f;



  return filteredFuel;
}



// ============================================================
// GLOBAL DISPLAY STATE
// ============================================================

float displayedRPM = 0;

float displayedFuel = -1;


float currentNeedleAngle = -999;

unsigned long lastDisplayUpdate = 0;



// ============================================================
// SETUP
// ============================================================

void setup() {

  pinMode(RPM_PIN, INPUT);


  attachInterrupt(
    digitalPinToInterrupt(RPM_PIN),
    rpmISR,
    RISING);  //possible change back to falling


  initFuel();



  tft.begin();

  tft.setRotation(1);

  tft.fillScreen(C_BG);

  showSplash();

  drawStaticGauge();

  startupSweep();
}



// ============================================================
// LOOP
// ============================================================

void loop() {

  float rpm =
    getRPM();


  float fuel =
    getFuel();



  // 20 FPS display update

  if (millis() - lastDisplayUpdate > 50) {

    lastDisplayUpdate =
      millis();



    updateNeedle(rpm);

    updateFuelBar(fuel);

    updateRPMText(rpm);
  }
}

// ============================================================
// DISPLAY CACHE
// ============================================================


struct TickMark {
  int x1;
  int y1;

  int x2;
  int y2;

  bool major;

  bool redZone;
};


#define TOTAL_TICKS 19

TickMark ticks[TOTAL_TICKS];



// ============================================================
// ANGLE HELPERS
// ============================================================

float rpmToAngle(float rpm) {

  float fraction =
    rpm / RPM_MAX;


  return ARC_START + fraction * ARC_SWEEP;
}



// ============================================================
// PRECOMPUTE GAUGE GEOMETRY
// ============================================================

void calculateTicks() {

  int index = 0;


  for (int rpm = 0;
       rpm <= RPM_MAX;
       rpm += 250) {

    float angle =
      rpmToAngle(rpm);



    float rad =
      angle * DEG_TO_RAD;



    int outer =
      ARC_RADIUS - 2;


    bool major =
      (rpm % 500 == 0);



    int inner =
      outer - (major ? 12 : 6);



    ticks[index].x1 =
      CENTER_X + cos(rad) * outer;


    ticks[index].y1 =
      CENTER_Y + sin(rad) * outer;


    ticks[index].x2 =
      CENTER_X + cos(rad) * inner;


    ticks[index].y2 =
      CENTER_Y + sin(rad) * inner;



    ticks[index].major =
      major;


    ticks[index].redZone =
      rpm >= 3800;



    index++;
  }
}



// ============================================================
// STATIC GAUGE DRAWING
// ============================================================

void drawStaticGauge() {

  calculateTicks();



  // outer arc

  for (
    float a = ARC_START;
    a <= ARC_START + ARC_SWEEP;
    a += 0.5f) {

    float rad =
      a * DEG_TO_RAD;


    int x =
      CENTER_X + cos(rad) * ARC_RADIUS;


    int y =
      CENTER_Y + sin(rad) * ARC_RADIUS;



    tft.drawPixel(
      x,
      y,
      C_DIM);
  }



  // ticks

  for (int i = 0; i < TOTAL_TICKS; i++) {

    uint16_t color =
      ticks[i].redZone ? C_RED : C_ORANGE;



    tft.drawLine(
      ticks[i].x1,
      ticks[i].y1,
      ticks[i].x2,
      ticks[i].y2,
      color);
  }



  // numbers

  tft.setTextSize(1);

  tft.setTextColor(
    C_TEXT,
    C_BG);


  for (int r = 0;
       r <= RPM_MAX;
       r += 1000) {

    float angle =
      rpmToAngle(r);


    float rad =
      angle * DEG_TO_RAD;


    int labelRadius =
      ARC_RADIUS + 18;



    int x =
      CENTER_X + cos(rad) * labelRadius;


    int y =
      CENTER_Y + sin(rad) * labelRadius;



    tft.setCursor(
      x - 3,
      y - 3);


    tft.print(r / 1000);
  }



  // RPM label

  tft.setTextColor(
    C_ORANGE,
    C_BG);


  tft.setCursor(
    CENTER_X - 10,
    CENTER_Y + 30);


  tft.print(F("RPM"));



  // Fuel label

  tft.setCursor(
    8,
    183);


  tft.print(F("FUEL"));



  tft.drawRect(
    8,
    195,
    82,
    14,
    C_ORANGE);



  // hub

  tft.fillCircle(
    CENTER_X,
    CENTER_Y,
    NEEDLE_HUB,
    C_ORANGE);
}



// ============================================================
// NEEDLE DRAWING
// ============================================================

void drawNeedle(
  float angle,
  uint16_t color) {

  float rad =
    angle * DEG_TO_RAD;



  int x =
    CENTER_X + cos(rad) * NEEDLE_LENGTH;


  int y =
    CENTER_Y + sin(rad) * NEEDLE_LENGTH;



  tft.drawLine(
    CENTER_X,
    CENTER_Y,
    x,
    y,
    color);


  // thickness

  tft.drawLine(
    CENTER_X + 1,
    CENTER_Y,
    x + 1,
    y,
    color);


  tft.drawLine(
    CENTER_X,
    CENTER_Y + 1,
    x,
    y + 1,
    color);
}



// ============================================================
// NEEDLE UPDATE
// ============================================================

void updateNeedle(float rpm) {

  float newAngle =
    rpmToAngle(rpm);



  if (abs(newAngle - currentNeedleAngle) < 0.5)
    return;



  // erase old

  if (currentNeedleAngle > -900) {

    drawNeedle(
      currentNeedleAngle,
      C_BG);

    redrawTicks();
  }



  drawNeedle(
    newAngle,
    rpm > 3800 ? C_RED : C_ORANGE);



  // redraw hub

  tft.fillCircle(
    CENTER_X,
    CENTER_Y,
    NEEDLE_HUB,
    C_ORANGE);



  currentNeedleAngle =
    newAngle;
}



// ============================================================
// RPM DIGITAL NUMBER
// ============================================================

void updateRPMText(float rpm) {

  static int lastRPM = -1;


  int value =
    (int)rpm;



  if (abs(value - lastRPM) < 20)
    return;



  lastRPM = value;



  tft.fillRect(
    CENTER_X - 55,
    CENTER_Y - 55,
    110,
    36,
    C_BG);



  tft.setTextSize(3);

  tft.setTextColor(
    C_TEXT,
    C_BG);


  char buffer[8];


  sprintf(
    buffer,
    "%4d",
    value);


  tft.setCursor(
    CENTER_X - 45,
    CENTER_Y - 50);


  tft.print(buffer);
}



// ============================================================
// FUEL BAR
// ============================================================

void updateFuelBar(float fuel) {

  static int lastFuel = -1;


  int value = (int)fuel;


  if (abs(value - lastFuel) < 1)
    return;



  lastFuel = value;



  int width =
    map(
      value,
      0,
      100,
      0,
      78);



  tft.fillRect(
    9,
    196,
    80,
    12,
    C_BG);



  tft.fillRect(
    9,
    196,
    width,
    12,
    value < 15 ? C_RED : C_GREEN);
}

// ============================================================
// STARTUP SWEEP
// ============================================================

void startupSweep() {

  // Sweep up

  for (int rpm = 0; rpm <= RPM_MAX; rpm += 100) {

    float angle =
      rpmToAngle(rpm);


    drawNeedle(
      angle,
      C_ORANGE);


    tft.fillCircle(
      CENTER_X,
      CENTER_Y,
      NEEDLE_HUB,
      C_ORANGE);


    delay(8);



    // erase

    drawNeedle(
      angle,
      C_BG);
  }



  // Sweep down

  for (int rpm = RPM_MAX; rpm >= 0; rpm -= 100) {

    float angle =
      rpmToAngle(rpm);



    drawNeedle(
      angle,
      C_ORANGE);


    tft.fillCircle(
      CENTER_X,
      CENTER_Y,
      NEEDLE_HUB,
      C_ORANGE);


    delay(8);



    drawNeedle(
      angle,
      C_BG);
  }



  // Final resting position

  drawNeedle(
    rpmToAngle(0),
    C_ORANGE);


  currentNeedleAngle =
    rpmToAngle(0);
}



// ============================================================
// RESTORE TICKS AFTER NEEDLE ERASE
// ============================================================

void redrawTicks() {

  for (int i = 0; i < TOTAL_TICKS; i++) {

    uint16_t color =
      ticks[i].redZone ? C_RED : C_ORANGE;



    tft.drawLine(
      ticks[i].x1,
      ticks[i].y1,
      ticks[i].x2,
      ticks[i].y2,
      color);
  }
}



// ============================================================
// OPTIONAL WARNING LIGHT AREA
// ============================================================

void drawWarnings() {

  // Reserved for future:
  //
  // OIL
  // TEMP
  // CHECK ENGINE
  //
  // Example:
  //
  // tft.fillCircle(
  //     250,
  //     210,
  //     5,
  //     C_RED
  // );
}



// ============================================================
// BOOT SPLASH
// ============================================================

void showSplash() {

  tft.fillScreen(C_BG);


  tft.setTextColor(
    C_ORANGE);


  tft.setTextSize(3);


  tft.setCursor(
    45,
    90);


  tft.print(
    F("CannonSpeed"));


  tft.setTextSize(1);


  tft.setCursor(
    95,
    130);


  tft.print(
    F("Digital Cluster"));


  delay(1500);


  tft.fillScreen(C_BG);
}
