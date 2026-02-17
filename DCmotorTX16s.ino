#include <Arduino.h>

// Receiver PWM inputs (YOU said your signals go to GPIO 4 and 16)
const int PIN_L = 4;     // left stick UP/DOWN channel signal
const int PIN_R = 16;    // right stick UP/DOWN channel signal

// XY-160D direction pins (ENA1/ENA2 must be tied to +5V)
const int IN1 = 26, IN2 = 27;   // Left motor direction
const int IN3 = 32, IN4 = 23;   // Right motor direction

// PWM settings (PWM on IN pins for speed control)
const uint32_t PWM_FREQ = 2000;   // 2kHz
const uint8_t  PWM_RES  = 8;      // 0..255

// Speed limit (lower = slower). Start low if your motor voltage is high.
const uint8_t MAX_DUTY = 120;

// Deadband around center (bigger = less creep)
const int DEAD_US = 60;

// pulseIn timeout + failsafe
const uint32_t TIMEOUT_US = 30000; // 30ms
const uint32_t FAILSAFE_MS = 250;

// Flip if needed
const bool INVERT_L = false;
const bool INVERT_R = false;

// Auto-calibrated centers
int MID_L = 1500;
int MID_R = 1500;

static inline bool valid(int us) { return us >= 900 && us <= 2100; }

inline void pwmWritePin(int pin, int duty) {
  duty = constrain(duty, 0, 255);
  ledcWrite(pin, duty);
}

void stopAll() {
  pwmWritePin(IN1, 0); pwmWritePin(IN2, 0);
  pwmWritePin(IN3, 0); pwmWritePin(IN4, 0);
}

// dir: +1 forward, -1 reverse, 0 stop
void driveLeft(int dir, uint8_t duty) {
  if (dir == 0 || duty == 0) { pwmWritePin(IN1, 0); pwmWritePin(IN2, 0); return; }
  if (dir > 0) { pwmWritePin(IN1, duty); pwmWritePin(IN2, 0); }
  else         { pwmWritePin(IN1, 0);    pwmWritePin(IN2, duty); }
}

void driveRight(int dir, uint8_t duty) {
  if (dir == 0 || duty == 0) { pwmWritePin(IN3, 0); pwmWritePin(IN4, 0); return; }
  if (dir > 0) { pwmWritePin(IN3, duty); pwmWritePin(IN4, 0); }
  else         { pwmWritePin(IN3, 0);    pwmWritePin(IN4, duty); }
}

int signDead(int x) {
  if (abs(x) <= DEAD_US) return 0;
  return (x > 0) ? 1 : -1;
}

uint8_t magToDuty(int mag) {
  mag = constrain(mag, DEAD_US, 500); // typical center->end ~500us
  return (uint8_t)map(mag, DEAD_US, 500, 0, MAX_DUTY);
}

void calibrateCenters() {
  Serial.println("CAL: Hold BOTH sticks centered...");
  delay(1200);

  long sL = 0, sR = 0;
  int c = 0;

  for (int i = 0; i < 80; i++) {
    int L = pulseIn(PIN_L, HIGH, TIMEOUT_US);
    int R = pulseIn(PIN_R, HIGH, TIMEOUT_US);
    if (valid(L) && valid(R)) { sL += L; sR += R; c++; }
    delay(10);
  }

  if (c > 10) { MID_L = sL / c; MID_R = sR / c; }

  Serial.print("MID_L="); Serial.print(MID_L);
  Serial.print(" MID_R="); Serial.println(MID_R);
}

uint32_t lastGood = 0;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_L, INPUT);
  pinMode(PIN_R, INPUT);

  // ESP32 core 3.x style PWM attach
  ledcAttach(IN1, PWM_FREQ, PWM_RES);
  ledcAttach(IN2, PWM_FREQ, PWM_RES);
  ledcAttach(IN3, PWM_FREQ, PWM_RES);
  ledcAttach(IN4, PWM_FREQ, PWM_RES);

  stopAll();
  calibrateCenters();

  lastGood = millis();
  Serial.println("READY: Left stick drives LEFT motor. Right stick drives RIGHT motor.");
}

void loop() {
  int L = pulseIn(PIN_L, HIGH, TIMEOUT_US);
  int R = pulseIn(PIN_R, HIGH, TIMEOUT_US);

  if (!valid(L) || !valid(R)) {
    if (millis() - lastGood > FAILSAFE_MS) {
      stopAll();
      Serial.print("FAILSAFE: L="); Serial.print(L);
      Serial.print(" R="); Serial.println(R);
    }
    delay(30);
    return;
  }
  lastGood = millis();

  int dl = L - MID_L;
  int dr = R - MID_R;
  if (INVERT_L) dl = -dl;
  if (INVERT_R) dr = -dr;

  int dirL = signDead(dl);
  int dirR = signDead(dr);

  uint8_t dutyL = (dirL == 0) ? 0 : magToDuty(abs(dl));
  uint8_t dutyR = (dirR == 0) ? 0 : magToDuty(abs(dr));

  driveLeft(dirL, dutyL);
  driveRight(dirR, dutyR);

  static uint32_t t0 = 0;
  if (millis() - t0 > 100) {
    t0 = millis();
    Serial.print("L="); Serial.print(L);
    Serial.print(" R="); Serial.print(R);
    Serial.print(" | dutyL="); Serial.print(dutyL);
    Serial.print(" dutyR="); Serial.println(dutyR);
  }
}
