#include <Wire.h>
#include <JC_Button.h>

#define DS3231_ADDR 0x68
#define DATA 2
#define CLOCK 12
#define LATCH 10
#define PIN_CHRG 0
#define PIN_FULL 1

Button btnDec(3, 25, true, true);
Button btnInc(4, 25, true, true);
Button btnSet(5, 25, true, true);
int currentValue = 0;
unsigned long lastRTCRead = 0;
const unsigned long rtcInterval = 500;
bool displayOn = true;
const int digitPins[4] = { 6, 7, 8, 9 };
// tabela 0–9 (DP G F E C D B A)
const uint8_t digits[10] = {
  B00111111,  // 0
  B00000110,  // 1
  B01011011,  // 2
  B01001111,  // 3
  B01100110,  // 4
  B01101101,  // 5
  B01111101,  // 6
  B00000111,  // 7
  B01111111,  // 8
  B01101111   // 9
};
const int colonPin = 11;
bool colonState = false;
unsigned long lastToggle = 0;
const unsigned long interval = 750;  // 500 ms → 1 Hz (liga/desliga)
enum Mode {
  NORMAL,
  SHOW_TEMP_HOLD,
  SET_HOUR,
  SET_MINUTE
};
Mode mode = NORMAL;
unsigned long tempStart = 0;
int currentTemp = 0;
int setHour = 0;
int setMinute = 0;
bool blinkState = true;
unsigned long lastBlink = 0;
const unsigned long blinkInterval = 400;
int brightness = 35; // 0–255
int onTime = map(brightness, 0, 255, 200, 1000); // microsegundos

uint8_t symbolDegree();
uint8_t symbolC();
uint8_t symbolMinus();
bool isNightTime(int);
bool shouldDisplayBeOn(int);
void updateBlink();
uint8_t bcdToDec(uint8_t);
uint8_t decToBcd(uint8_t);
void updateTimeFromRTC();
int readTemperature();
void writeTime(int, int);
void readTime(int*, int*);
void writeByte(uint8_t);
void displayNumber(int);
void displayTemperature(int);
void nextMode();
void handleButtons();

void setup() {
  Wire.begin();

  pinMode(DATA, OUTPUT);
  pinMode(CLOCK, OUTPUT);
  pinMode(LATCH, OUTPUT);
  pinMode(PIN_CHRG, INPUT_PULLUP);
  pinMode(PIN_FULL, INPUT_PULLUP);
  // Serial.begin(9600);

  for (int i = 0; i < 4; i++) {
    pinMode(digitPins[i], OUTPUT);
    digitalWrite(digitPins[i], HIGH);
  }

  updateTimeFromRTC();
  pinMode(colonPin, OUTPUT);
  btnInc.begin();
  btnDec.begin();
  btnSet.begin();
}
void loop() {
  btnInc.read();
  btnDec.read();
  btnSet.read();

  unsigned long now = millis();

  if (now - lastRTCRead >= rtcInterval) {
    lastRTCRead = now;
    updateTimeFromRTC();
    readTemperature();
  }

  handleButtons();

  if (mode == SHOW_TEMP_HOLD) {
    displayTemperature(currentTemp);
    analogWrite(colonPin, LOW);
    return;
  }

  updateBlink();

  if (mode == NORMAL) {
    
    if (now - lastToggle >= interval) {
      lastToggle = now;
      colonState = !colonState;
      // Serial.print("Charge: ");
      // Serial.print(digitalRead(PIN_CHRG) == LOW);
      // Serial.print(" FULL ");
      // Serial.print(digitalRead(PIN_FULL) == LOW);
      // Serial.print('\n');
    }

    if (!displayOn) {
      for (int i = 0; i < 4; i++) {
        digitalWrite(digitPins[i], HIGH);
      }
      writeByte(0xFF); // todos segmentos off
      analogWrite(colonPin, LOW);
      return;
    }

    displayNumber(currentValue);
    analogWrite(colonPin, colonState ? LOW : 10);
    return;
  } 
  
  analogWrite(colonPin, 10);
  displayNumber(currentValue);

}

uint8_t symbolDegree() {
  return B01100011;
}

uint8_t symbolC() {
  return B00111001;
}

uint8_t symbolMinus() {
  return B01000000;
}

void updateBlink() {
  unsigned long now = millis();

  if (now - lastBlink >= blinkInterval) {
    lastBlink = now;
    blinkState = !blinkState;
  }
}

uint8_t bcdToDec(uint8_t val) {
  return (val >> 4) * 10 + (val & 0x0F);
}
uint8_t decToBcd(uint8_t val) {
  return ((val / 10) << 4) | (val % 10);
}

void updateTimeFromRTC() {
  int h, m;
  readTime(h, m);
  currentValue = h * 100 + m;
}

int readTemperature() {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x11);  // MSB temp
  Wire.endTransmission();

  Wire.requestFrom(DS3231_ADDR, 2);

  int8_t msb = Wire.read();
  uint8_t lsb = Wire.read();

  currentTemp = msb;
}
void writeTime(int h, int m) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x00);
  Wire.write(0x00);  // segundos = 0
  Wire.write(decToBcd(m));
  Wire.write(decToBcd(h));
  Wire.endTransmission();
}

void readTime(int &h, int &m) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x00);
  Wire.endTransmission();

  Wire.requestFrom(DS3231_ADDR, 3);

  uint8_t s = Wire.read();           // lê e descarta
  m = bcdToDec(Wire.read());         // minutos
  h = bcdToDec(Wire.read() & 0x3F);  // horas
}

void writeByte(uint8_t value) {
  digitalWrite(LATCH, LOW);
  shiftOut(DATA, CLOCK, MSBFIRST, value);  // Q0 → primeiro
  digitalWrite(LATCH, HIGH);
}

void displayNumber(int number) {

  for (int i = 0; i < 4; i++) {
    digitalWrite(digitPins[i], HIGH);
  }

  int d[4];

  d[0] = number / 1000;
  d[1] = (number / 100) % 10;
  d[2] = (number / 10) % 10;
  d[3] = number % 10;


  for (int i = 0; i < 4; i++) {

    bool shouldBlinkOff = false;

    if (mode == SET_HOUR && (i == 0 || i == 1)) {
      shouldBlinkOff = !blinkState;
    }

    if (mode == SET_MINUTE && (i == 2 || i == 3)) {
      shouldBlinkOff = !blinkState;
    }

    if (shouldBlinkOff) {
      continue;
    }

    if (i == 0 && d[i] == 0) {
      continue;
    }

    writeByte(digits[d[i]]);
    digitalWrite(digitPins[i], LOW);
    delayMicroseconds(brightness);
    digitalWrite(digitPins[i], HIGH);
  }
}

void displayTemperature(int temp) {
  uint8_t d[4];

  if (temp >= 0) {
    int t = temp;

    d[0] = digits[(t / 10) % 10];
    d[1] = digits[t % 10];
    d[2] = symbolDegree();
    d[3] = symbolC();
  } else {
    int t = -temp;

    d[0] = symbolMinus();
    d[1] = digits[t % 10];
    d[2] = symbolDegree();
    d[3] = symbolC();
  }

  for (int j = 0; j < 4; j++) {
    digitalWrite(digitPins[j], HIGH);
  }

  for (int i = 0; i < 4; i++) {

    writeByte(d[i]);
    digitalWrite(digitPins[i], LOW);
    delayMicroseconds(brightness);
    digitalWrite(digitPins[i], HIGH);
    // delayMicroseconds(1000);
  }
}
void nextMode() {
  if (mode == NORMAL) {
    int h, m;
    readTime(h, m);
    setHour = h;
    setMinute = m;
    mode = SET_HOUR;
  } else if (mode == SET_HOUR) {
    mode = SET_MINUTE;
  } else if (mode == SET_MINUTE) {
    writeTime(setHour, setMinute);
    lastRTCRead = 0;
    mode = NORMAL;
  }
}

void handleButtons() {

  if (btnSet.wasPressed()) {
    nextMode();
    return;
  }

  if (mode == NORMAL && btnDec.wasPressed()) {
    displayOn = !displayOn;
    return;
  }

  if (mode == NORMAL && btnInc.wasPressed()) {
    mode = SHOW_TEMP_HOLD;
    displayOn = true; 
    return;
  }

  if (mode == SHOW_TEMP_HOLD && btnInc.wasPressed()) {
    mode = NORMAL;
    lastRTCRead = 0;
    return;
  }

  if (mode == SET_HOUR) {
    if (btnInc.wasPressed()) {
      setHour = (setHour + 1) % 24;
    }
    if (btnDec.wasPressed()) {
      setHour = (setHour + 23) % 24;
    }
    currentValue = setHour * 100 + setMinute;
  }

  if (mode == SET_MINUTE) {
    if (btnInc.wasPressed()) {
      setMinute = (setMinute + 1) % 60;
    }
    if (btnDec.wasPressed()) {
      setMinute = (setMinute + 59) % 60;
    }
    currentValue = setHour * 100 + setMinute;
  }
}