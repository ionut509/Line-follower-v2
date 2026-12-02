/*
 * ============================================================================
 *  GOD OF CHEESE - LINE FOLLOWER ROBOT V2 (ESP32-S3-N16R8 + DRV8833 + QTR-16RC)
 * ============================================================================
 *  Hardware (verificat conform schemei KiCad God_of_cheeseLFR.kicad_sch):
 *    - MCU    : YD-ESP32-S3 (ESP32-S3-N16R8, 240MHz Dual Core)
 *    - Senzori: Pololu QTR-MD-16RC (16 senzori IR, citire paralela pe registre)
 *    - Driver : DRV8833 (2x punte H, alimentare 2S Li-Po 7.4V - 8.4V, EEP=+3.3V)
 *    - Baterie: 2S Li-Po + divizor R1=100k / R2=33k pe GPIO4 (ADC1_CH3)
 *
 *  Setari Arduino IDE recomandate:
 *    - Board           : ESP32S3 Dev Module
 *    - Flash Size      : 16MB (128Mb)
 *    - PSRAM           : OPI PSRAM
 *    - USB CDC On Boot : Enabled
 *    - CPU Frequency   : 240MHz (WiFi)
 *
 *  Conectare telefon:
 *    - Wi-Fi SSID: "GodOfCheese-LFR" | Parola: "esp12345"
 *    - Browser   : http://192.168.4.1 (sau portal captiv automat)
 * ============================================================================
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <esp_timer.h>
#include "soc/gpio_struct.h"
#include "web_ui.h"

// ============================================================================
// 1. DEFINITII PINI HARDWARE (EXACT DIN SCHEMA KICAD)
// ============================================================================
static const uint8_t QTR_PINS[16] = {
  5,   // SEN1  (GPIO5)
  1,   // SEN2  (GPIO1)
  6,   // SEN3  (GPIO6)
  2,   // SEN4  (GPIO2)
  7,   // SEN5  (GPIO7)
  42,  // SEN6  (GPIO42)
  15,  // SEN7  (GPIO15)
  41,  // SEN8  (GPIO41)
  16,  // SEN9  (GPIO16)
  40,  // SEN10 (GPIO40)
  17,  // SEN11 (GPIO17)
  47,  // SEN12 (GPIO47)
  18,  // SEN13 (GPIO18)
  10,  // SEN14 (GPIO10)
  8,   // SEN15 (GPIO8)
  9    // SEN16 (GPIO9)
};

static const uint8_t PIN_EMITTER_EVEN = 38;  // LED-uri IR pare
static const uint8_t PIN_EMITTER_ODD  = 39;  // LED-uri IR impare

static const uint8_t PIN_AIN1 = 11;          // DRV8833 Motor A IN1
static const uint8_t PIN_AIN2 = 12;          // DRV8833 Motor A IN2
static const uint8_t PIN_BIN1 = 13;          // DRV8833 Motor B IN3
static const uint8_t PIN_BIN2 = 14;          // DRV8833 Motor B IN4

static const uint8_t PIN_BAT_ADC = 4;        // GPIO4 (ADC1_CH3) - R1=100k, R2=33k
static const uint8_t PIN_BOOT_BTN = 0;       // Buton fizic BOOT pe placa

// ============================================================================
// 2. CONSTANTE PWM, QTR & BATERIE 2S
// ============================================================================
static const uint32_t PWM_FREQ_HZ       = 20000;   // 20 kHz (silentios)
static const uint8_t  PWM_RES_BITS      = 10;      // 0..1023
static const int      PWM_MAX_DUTY      = 1023;

static const uint32_t QTR_CHARGE_US     = 12;      // Timp incarcare condensator QTR-RC
static const uint32_t QTR_TIMEOUT_US    = 1800;    // Timeout maxim descarcare (us)
static const float    BAT_DIV_RATIO     = 133.0f / 33.0f; // (100k + 33k) / 33k = 4.0303
static const float    NOMINAL_2S_VOLT   = 7.80f;   // Fallback daca R1/R2 nu sunt lipite
static const float    LOW_BAT_CUTOFF_V  = 6.40f;   // Protectie descarcare 2S Li-Po

static const char* AP_SSID = "GodOfCheese-LFR";
static const char* AP_PASS = "esp12345";

// ============================================================================
// 3. STRUCTURA DE CONFIGURARE & STARE
// ============================================================================
enum RobotState : uint8_t {
  ST_IDLE = 0,
  ST_RUNNING,
  ST_CORNER_90_L,
  ST_CORNER_90_R,
  ST_LOST_SEARCH,
  ST_LOST_BACKTRACK,
  ST_OFF_TRACK_STOPPED,
  ST_CALIBRATING_SWEEP,
  ST_CALIBRATING_MANUAL,
  ST_LOW_BATTERY
};

struct Config {
  float kp          = 1.05f;   // Optimizat prin simulare cinematica 2S + N20
  float ki          = 0.05f;
  float kd          = 0.042f;
  float kff         = 0.30f;   // Feedforward neliniar (anticipare curbe)
  float curvGain    = 0.85f;   // Cat de mult franeaza anticipat la intrare in curba
  float targetV     = 6.0f;    // Tensiunea virtuala dorita pe motoare (V)
  uint8_t maxSpd    = 75;      // Viteza maxima pe linie dreapta (%)
  uint8_t cornerSpd = 38;      // Viteza minima in curbe stranse / 90 deg (%)
  uint16_t lostMs   = 550;     // Timeout oprire cand iese pe aratura (ms)
  bool autoLearn    = false;   // Implicit OPRIT - comutator din telefon
  bool whiteLine    = false;   // false = linie neagra pe fundal alb
  bool backtrackEn  = true;    // Intoarcere spre ultimul punct la pierderea liniei
  bool autoStopEn   = true;    // Oprire automata de siguranta
  bool invA         = false;   // Inversare sens Motor A
  bool invB         = false;   // Inversare sens Motor B
  bool irPulse      = true;    // Economie curent prin pulsare LED-uri IR
};

struct Telemetry {
  RobotState state    = ST_IDLE;
  bool running        = false;
  bool batSenseOk     = false;
  float vbat          = NOMINAL_2S_VOLT;
  float err           = 0.0f;
  float learnCost     = 0.0f;
  uint32_t loopHz     = 0;
  uint16_t sensors[16] = {0};
};

// Masti precalculate pentru citirea paralela ultrarapida pe registre ESP32-S3
uint32_t qtrMaskLow  = 0; // GPIO 0..31
uint32_t qtrMaskHigh = 0; // GPIO 32..48 (bit = pin - 32)

// Calibrare senzori (timpi raw in microsecunde)
uint16_t calMin[16];
uint16_t calMax[16];

Config cfg;
Telemetry tel;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

WebServer server(80);
DNSServer dnsServer;
Preferences prefs;

volatile bool wifiEnabled = true;
volatile bool cmdStartReq = false;
volatile bool cmdStopReq  = false;
volatile uint8_t cmdCalReq = 0; // 1 = sweep, 2 = manual

// Istoric miscare pentru recuperare "backtrack"
struct MotionHist { float l; float r; };
static const int HIST_LEN = 20; // ~20 esantioane x 20ms = 400ms
MotionHist histBuf[HIST_LEN];
int histHead = 0;
uint32_t lastHistPushMs = 0;

// ============================================================================
// 4. CITIRE PARALELA QTR-MD-16RC & PROCESARE POZITIE LINIE
// ============================================================================
void initQTR() {
  qtrMaskLow = 0;
  qtrMaskHigh = 0;
  for (int i = 0; i < 16; i++) {
    uint8_t p = QTR_PINS[i];
    pinMode(p, INPUT);
    if (p < 32) qtrMaskLow  |= (1UL << p);
    else        qtrMaskHigh |= (1UL << (p - 32));
    calMin[i] = 80;
    calMax[i] = QTR_TIMEOUT_US;
  }
  pinMode(PIN_EMITTER_EVEN, OUTPUT);
  pinMode(PIN_EMITTER_ODD,  OUTPUT);
  digitalWrite(PIN_EMITTER_EVEN, LOW);
  digitalWrite(PIN_EMITTER_ODD,  LOW);
}

inline void setEmitters(bool on) {
  digitalWrite(PIN_EMITTER_EVEN, on ? HIGH : LOW);
  digitalWrite(PIN_EMITTER_ODD,  on ? HIGH : LOW);
}

void readQTRRaw(uint16_t rawOut[16]) {
  setEmitters(true);
  if (cfg.irPulse) {
    delayMicroseconds(25); // Stabilizare rapida LED-uri IR
  }

  for (int i = 0; i < 16; i++) rawOut[i] = QTR_TIMEOUT_US;

  // 1. Setam toti cei 16 pini OUTPUT HIGH simultan
  if (qtrMaskLow) {
    GPIO.out_w1ts = qtrMaskLow;
    GPIO.enable_w1ts = qtrMaskLow;
  }
  if (qtrMaskHigh) {
    GPIO.out1_w1ts.val = qtrMaskHigh;
    GPIO.enable1_w1ts.val = qtrMaskHigh;
  }
  delayMicroseconds(QTR_CHARGE_US);

  // 2. Comutam toti pinii in INPUT simultan si pornim cronometrul
  portDISABLE_INTERRUPTS();
  if (qtrMaskLow)  GPIO.enable_w1tc = qtrMaskLow;
  if (qtrMaskHigh) GPIO.enable1_w1tc.val = qtrMaskHigh;
  int64_t tStart = esp_timer_get_time();
  portENABLE_INTERRUPTS();

  uint32_t remLow  = qtrMaskLow;
  uint32_t remHigh = qtrMaskHigh;
  uint32_t elapsed = 0;

  while ((remLow || remHigh) && elapsed < QTR_TIMEOUT_US) {
    uint32_t inL = GPIO.in;
    uint32_t inH = GPIO.in1.val;
    elapsed = (uint32_t)(esp_timer_get_time() - tStart);

    uint32_t fallenL = remLow & (~inL);
    uint32_t fallenH = remHigh & (~inH);
    if (fallenL || fallenH) {
      for (int i = 0; i < 16; i++) {
        uint8_t p = QTR_PINS[i];
        if (p < 32) {
          uint32_t bit = (1UL << p);
          if (fallenL & bit) {
            rawOut[i] = (uint16_t)elapsed;
            remLow &= ~bit;
          }
        } else {
          uint32_t bit = (1UL << (p - 32));
          if (fallenH & bit) {
            rawOut[i] = (uint16_t)elapsed;
            remHigh &= ~bit;
          }
        }
      }
    }
  }

  if (cfg.irPulse) {
    setEmitters(false); // Economie de energie intre citiri
  }
}

void readQTRNorm(uint16_t normOut[16], uint16_t rawOut[16]) {
  readQTRRaw(rawOut);
  for (int i = 0; i < 16; i++) {
    int32_t denom = (int32_t)calMax[i] - (int32_t)calMin[i];
    int32_t val = 0;
    if (denom > 20) {
      val = ((int32_t)rawOut[i] - (int32_t)calMin[i]) * 1000L / denom;
    }
    if (val < 0) val = 0;
    if (val > 1000) val = 1000;
    if (cfg.whiteLine) val = 1000 - val;
    normOut[i] = (uint16_t)val;
  }
}

// ============================================================================
// 5. CONTROL MOTOARE DRV8833 (SLOW-DECAY + LIMITARE TENSIUNE DINAMICA)
// ============================================================================
void initMotors() {
  ledcAttach(PIN_AIN1, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcAttach(PIN_AIN2, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcAttach(PIN_BIN1, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcAttach(PIN_BIN2, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcWrite(PIN_AIN1, 0);
  ledcWrite(PIN_AIN2, 0);
  ledcWrite(PIN_BIN1, 0);
  ledcWrite(PIN_BIN2, 0);
}

void setChannelSlowDecay(uint8_t p1, uint8_t p2, float speedNorm, float voltScale) {
  speedNorm = constrain(speedNorm, -1.0f, 1.0f);
  int duty = (int)(fabsf(speedNorm) * voltScale * (float)PWM_MAX_DUTY);
  duty = constrain(duty, 0, PWM_MAX_DUTY);
  if (duty < 12) {
    // Active brake la viteza 0 pentru oprire precisa
    ledcWrite(p1, PWM_MAX_DUTY);
    ledcWrite(p2, PWM_MAX_DUTY);
    return;
  }
  if (speedNorm >= 0.0f) {
    ledcWrite(p1, PWM_MAX_DUTY);
    ledcWrite(p2, PWM_MAX_DUTY - duty);
  } else {
    ledcWrite(p1, PWM_MAX_DUTY - duty);
    ledcWrite(p2, PWM_MAX_DUTY);
  }
}

void setMotors(float leftSpd, float rightSpd, float voltScale) {
  if (cfg.invA) leftSpd  = -leftSpd;
  if (cfg.invB) rightSpd = -rightSpd;
  // Pe PCB, canalul B (BIN1/2) este motorul stang, iar canalul A (AIN1/2) este motorul drept
  setChannelSlowDecay(PIN_BIN1, PIN_BIN2, leftSpd,  voltScale);
  setChannelSlowDecay(PIN_AIN1, PIN_AIN2, rightSpd, voltScale);
}

void coastMotors() {
  ledcWrite(PIN_AIN1, 0);
  ledcWrite(PIN_AIN2, 0);
  ledcWrite(PIN_BIN1, 0);
  ledcWrite(PIN_BIN2, 0);
}

void brakeMotors() {
  ledcWrite(PIN_AIN1, PWM_MAX_DUTY);
  ledcWrite(PIN_AIN2, PWM_MAX_DUTY);
  ledcWrite(PIN_BIN1, PWM_MAX_DUTY);
  ledcWrite(PIN_BIN2, PWM_MAX_DUTY);
}

// ============================================================================
// 6. NVS (PREFERENCES) - SALVARE/INCARCARE SETARI & CALIBRARE
// ============================================================================
void loadDefaults() {
  Config def;
  portENTER_CRITICAL(&mux);
  cfg = def;
  portEXIT_CRITICAL(&mux);
}

void saveSettings() {
  prefs.begin("lfr_cfg", false);
  prefs.putBytes("cfg", &cfg, sizeof(Config));
  prefs.putBytes("cmin", calMin, sizeof(calMin));
  prefs.putBytes("cmax", calMax, sizeof(calMax));
  prefs.end();
}

void loadSettings() {
  prefs.begin("lfr_cfg", true);
  if (prefs.getBytesLength("cfg") == sizeof(Config)) {
    Config tmp;
    prefs.getBytes("cfg", &tmp, sizeof(Config));
    portENTER_CRITICAL(&mux);
    cfg = tmp;
    portEXIT_CRITICAL(&mux);
  }
  if (prefs.getBytesLength("cmin") == sizeof(calMin)) {
    prefs.getBytes("cmin", calMin, sizeof(calMin));
  }
  if (prefs.getBytesLength("cmax") == sizeof(calMax)) {
    prefs.getBytes("cmax", calMax, sizeof(calMax));
  }
  prefs.end();
}

// ============================================================================
// 7. AUTO-LEARN ADAPTIVE TUNER (ONLINE COST-MINIMIZING TWIDDLE)
// ============================================================================
struct AutoLearner {
  bool initialized = false;
  uint8_t paramIdx = 0; // 0 = Kp, 1 = Kd
  int8_t dir = 1;
  float dp[2] = {0.06f, 0.005f};
  float bestCost = 1e9f;
  float winSqErr = 0.0f;
  float winDerivSq = 0.0f;
  uint32_t winCount = 0;
  uint32_t zeroCross = 0;
  float prevE = 0.0f;
  uint32_t winStartMs = 0;

  void reset() {
    initialized = false;
    paramIdx = 0;
    dir = 1;
    dp[0] = 0.06f;
    dp[1] = 0.005f;
    bestCost = 1e9f;
    winSqErr = 0.0f;
    winDerivSq = 0.0f;
    winCount = 0;
    zeroCross = 0;
    winStartMs = millis();
  }

  void feed(float err, float dErr) {
    if (!initialized) {
      reset();
      initialized = true;
    }
    winSqErr += err * err;
    winDerivSq += dErr * dErr * 0.0004f;
    if ((err > 0.04f && prevE < -0.04f) || (err < -0.04f && prevE > 0.04f)) {
      zeroCross++;
    }
    prevE = err;
    winCount++;

    uint32_t now = millis();
    if (now - winStartMs >= 450 && winCount > 30) {
      float cost = (winSqErr / winCount) + 0.15f * (winDerivSq / winCount) + 0.004f * zeroCross;
      portENTER_CRITICAL(&mux);
      tel.learnCost = cost;
      float* targetP = (paramIdx == 0) ? &cfg.kp : &cfg.kd;
      float minB = (paramIdx == 0) ? 0.35f : 0.010f;
      float maxB = (paramIdx == 0) ? 2.40f : 0.140f;

      if (bestCost > 1e8f) {
        bestCost = cost;
        *targetP = constrain(*targetP + dp[paramIdx], minB, maxB);
        dir = 1;
      } else if (cost < bestCost * 0.98f) {
        bestCost = cost;
        dp[paramIdx] = fminf(dp[paramIdx] * 1.15f, (paramIdx == 0) ? 0.15f : 0.015f);
        paramIdx = (paramIdx + 1) % 2;
        dir = 1;
        float* nextP = (paramIdx == 0) ? &cfg.kp : &cfg.kd;
        float nMin = (paramIdx == 0) ? 0.35f : 0.010f;
        float nMax = (paramIdx == 0) ? 2.40f : 0.140f;
        *nextP = constrain(*nextP + dp[paramIdx], nMin, nMax);
      } else {
        if (dir == 1) {
          *targetP = constrain(*targetP - 2.0f * dp[paramIdx], minB, maxB);
          dir = -1;
        } else {
          *targetP = constrain(*targetP + dp[paramIdx], minB, maxB);
          dp[paramIdx] = fmaxf(dp[paramIdx] * 0.75f, (paramIdx == 0) ? 0.01f : 0.001f);
          paramIdx = (paramIdx + 1) % 2;
          dir = 1;
          float* nextP = (paramIdx == 0) ? &cfg.kp : &cfg.kd;
          float nMin = (paramIdx == 0) ? 0.35f : 0.010f;
          float nMax = (paramIdx == 0) ? 2.40f : 0.140f;
          *nextP = constrain(*nextP + dp[paramIdx], nMin, nMax);
        }
      }
      portEXIT_CRITICAL(&mux);

      winSqErr = 0.0f;
      winDerivSq = 0.0f;
      winCount = 0;
      zeroCross = 0;
      winStartMs = now;
    }
  }
} learner;

// ============================================================================
// 8. TASK DEDICAT CONTROL & PID ANTICIPATIV (CORE 1 - DETERMINIST)
// ============================================================================
void controlTask(void* pv) {
  uint16_t raw[16], norm[16];
  float prevErr = 0.0f;
  float dFilt = 0.0f;
  float integral = 0.0f;
  float lastValidErr = 0.0f;
  int8_t lastTurnDir = 1;
  uint32_t lostStartMs = 0;
  uint32_t allSatStartMs = 0;
  uint32_t lowBatStartMs = 0;
  uint32_t hzCounter = 0;
  uint32_t hzTimerMs = millis();
  int64_t lastLoopUs = esp_timer_get_time();

  float vbatFilt = NOMINAL_2S_VOLT;
  bool batInit = false;

  RobotState state = ST_IDLE;
  uint32_t calEndMs = 0;
  uint32_t calStartMs = 0;

  while (true) {
    int64_t nowUs = esp_timer_get_time();
    float dt = (float)(nowUs - lastLoopUs) * 1e-6f;
    if (dt < 0.0004f) dt = 0.0015f;
    if (dt > 0.025f)  dt = 0.025f;
    lastLoopUs = nowUs;

    uint32_t nowMs = millis();
    hzCounter++;
    if (nowMs - hzTimerMs >= 500) {
      uint32_t hz = hzCounter * 2;
      hzCounter = 0;
      hzTimerMs = nowMs;
      portENTER_CRITICAL(&mux);
      tel.loopHz = hz;
      portEXIT_CRITICAL(&mux);
    }

    // 8.1. Citire baterie 2S (GPIO4 ADC1_CH3)
    uint32_t mv = analogReadMilliVolts(PIN_BAT_ADC);
    float vMeasured = ((float)mv / 1000.0f) * BAT_DIV_RATIO;
    bool divOk = (vMeasured > 4.5f);
    if (divOk) {
      if (!batInit) { vbatFilt = vMeasured; batInit = true; }
      else vbatFilt = 0.92f * vbatFilt + 0.08f * vMeasured;
    } else {
      vbatFilt = NOMINAL_2S_VOLT;
    }

    float effectiveV = divOk ? vbatFilt : NOMINAL_2S_VOLT;
    float voltScale = constrain(cfg.targetV / effectiveV, 0.15f, 1.0f);

    if (divOk && vbatFilt < LOW_BAT_CUTOFF_V) {
      if (lowBatStartMs == 0) lowBatStartMs = nowMs;
      if (nowMs - lowBatStartMs > 1000) {
        state = ST_LOW_BATTERY;
        coastMotors();
      }
    } else {
      lowBatStartMs = 0;
    }

    // 8.2. Comenzi externe (Telefon / Buton BOOT)
    if (cmdStopReq) {
      cmdStopReq = false;
      state = ST_IDLE;
      brakeMotors();
      delay(40);
      coastMotors();
    }
    if (cmdStartReq && state != ST_LOW_BATTERY) {
      cmdStartReq = false;
      state = ST_RUNNING;
      prevErr = 0.0f; dFilt = 0.0f; integral = 0.0f; lostStartMs = 0;
      learner.reset();
    }
    if (cmdCalReq != 0 && state != ST_LOW_BATTERY) {
      uint8_t mode = cmdCalReq;
      cmdCalReq = 0;
      for (int i = 0; i < 16; i++) { calMin[i] = QTR_TIMEOUT_US; calMax[i] = 0; }
      calStartMs = nowMs;
      if (mode == 1) { state = ST_CALIBRATING_SWEEP;  calEndMs = nowMs + 2400; }
      else           { state = ST_CALIBRATING_MANUAL; calEndMs = nowMs + 4000; }
    }

    // 8.3. Citire senzori QTR-16RC
    if (state == ST_IDLE || state == ST_OFF_TRACK_STOPPED || state == ST_LOW_BATTERY) {
      // In IDLE citim la 10 Hz ca sa economisim baterie, dar telefonul vede live
      static uint32_t lastIdleRead = 0;
      if (nowMs - lastIdleRead >= 100) {
        lastIdleRead = nowMs;
        readQTRNorm(norm, raw);
        portENTER_CRITICAL(&mux);
        memcpy(tel.sensors, norm, sizeof(norm));
        portEXIT_CRITICAL(&mux);
      }
      if (!cfg.irPulse) setEmitters(false);
      coastMotors();
      vTaskDelay(pdMS_TO_TICKS(10));
    } else if (state == ST_CALIBRATING_SWEEP || state == ST_CALIBRATING_MANUAL) {
      readQTRRaw(raw);
      for (int i = 0; i < 16; i++) {
        if (raw[i] < calMin[i]) calMin[i] = raw[i];
        if (raw[i] > calMax[i]) calMax[i] = raw[i];
      }
      if (state == ST_CALIBRATING_SWEEP) {
        uint32_t el = nowMs - calStartMs;
        float spd = 0.34f;
        if (el < 600)       setMotors( spd, -spd, voltScale);
        else if (el < 1800) setMotors(-spd,  spd, voltScale);
        else                setMotors( spd, -spd, voltScale);
      } else {
        coastMotors();
      }
      if (nowMs >= calEndMs) {
        coastMotors();
        saveSettings();
        state = ST_IDLE;
      }
      vTaskDelay(pdMS_TO_TICKS(3));
    } else {
      // 8.4. BUCLA DE CURSA HIGH-SPEED (PID ANTICIPATIV + 90 DEG + RECOVERY)
      readQTRNorm(norm, raw);

      uint32_t sumVal = 0;
      int64_t weighted = 0;
      uint8_t activeCnt = 0;
      uint8_t leftCluster = 0;   // SEN1..SEN6
      uint8_t rightCluster = 0;  // SEN11..SEN16
      uint8_t satTimeoutCnt = 0; // Detectare ridicare in aer (toate maxime)

      for (int i = 0; i < 16; i++) {
        uint16_t v = norm[i];
        if (raw[i] >= QTR_TIMEOUT_US - 20) satTimeoutCnt++;
        if (v > 180) activeCnt++;
        if (i < 6 && v > 420)  leftCluster++;
        if (i >= 10 && v > 420) rightCluster++;
        if (v > 60) {
          sumVal += v;
          weighted += (int64_t)v * (i * 1000L);
        }
      }

      // Verificare siguranta: robot ridicat in aer (>160ms toti 16 la timeout) vs intersectie/linie start (<160ms)
      if (!cfg.whiteLine && satTimeoutCnt == 16 && activeCnt == 16) {
        if (allSatStartMs == 0) allSatStartMs = nowMs;
      } else {
        allSatStartMs = 0;
      }
      bool airLifted = (allSatStartMs != 0) && (nowMs - allSatStartMs > 160);
      bool crossingLine = (!cfg.whiteLine && satTimeoutCnt >= 12 && !airLifted);

      float baseSpd   = (float)cfg.maxSpd / 100.0f;
      float cornerSpd = (float)cfg.cornerSpd / 100.0f;
      if (cornerSpd > baseSpd) cornerSpd = baseSpd;

      float cmdL = 0.0f, cmdR = 0.0f;
      float curErr = lastValidErr;

      if (crossingLine) {
        // Intersectie perpendiculara / linie start-finish: mentinem traiectoria dreapta
        lostStartMs = 0;
        state = ST_RUNNING;
        cmdL = baseSpd * 0.85f;
        cmdR = baseSpd * 0.85f;
        setMotors(cmdL, cmdR, voltScale);
      } else if (airLifted || activeCnt == 0 || sumVal < 150) {
        // PIERDERE LINIE / OFF-TRACK / RIDICAT IN AER
        if (lostStartMs == 0) lostStartMs = nowMs;
        uint32_t lostDur = nowMs - lostStartMs;

        if (airLifted && cfg.autoStopEn) {
          state = ST_OFF_TRACK_STOPPED;
          brakeMotors();
          delay(40);
          coastMotors();
        } else if (cfg.autoStopEn && lostDur >= cfg.lostMs) {
          state = ST_OFF_TRACK_STOPPED;
          brakeMotors();
          delay(40);
          coastMotors();
        } else if (cfg.backtrackEn && lostDur > 180 && lostDur < 420) {
          // Etapa 2: Intoarcere usoara spre ultimul punct valid pe pista
          state = ST_LOST_BACKTRACK;
          int idx = (histHead - 3 + HIST_LEN) % HIST_LEN;
          float revL = -constrain(histBuf[idx].l, -0.45f, 0.45f) * 0.65f;
          float revR = -constrain(histBuf[idx].r, -0.45f, 0.45f) * 0.65f;
          // Adauga bias spre ultima directie cunoscuta a liniei (cmdL = +steer, cmdR = -steer)
          cmdL = revL + lastTurnDir * 0.22f;
          cmdR = revR - lastTurnDir * 0.22f;
          setMotors(cmdL, cmdR, voltScale);
        } else {
          // Etapa 1: Pivotare agresiva spre ultima parte unde a fost vazuta linia
          state = ST_LOST_SEARCH;
          float pivot = fmaxf(cornerSpd, 0.42f) * (float)lastTurnDir;
          cmdL =  pivot;
          cmdR = -pivot;
          setMotors(cmdL, cmdR, voltScale);
        }
      } else {
        // LINIE GASITA! Resetam contorul de pierdere
        lostStartMs = 0;

        float pos = (float)weighted / (float)sumVal; // 0 .. 15000
        curErr = (pos - 7500.0f) / 7500.0f;          // -1.0 (stanga) .. +1.0 (dreapta)
        lastValidErr = curErr;
        if (fabsf(curErr) > 0.12f) {
          lastTurnDir = (curErr >= 0.0f) ? 1 : -1;
        }

        // Derivata filtrata (low-pass) pentru reducerea zgomotului de cuantizare
        float rawD = (curErr - prevErr) / dt;
        dFilt = 0.72f * dFilt + 0.28f * rawD;
        prevErr = curErr;

        // Integral conditional cu anti-windup
        if (fabsf(curErr) < 0.35f) {
          integral = constrain(integral + curErr * dt, -0.25f, 0.25f);
        } else {
          integral *= 0.90f;
        }

        // Online Auto-Learn (cand este activat din telefon)
        if (cfg.autoLearn) {
          learner.feed(curErr, dFilt);
        }

        // Anticipare curba din pozitia barei frontale + viteza unghiulara a erorii
        float curvPred = constrain(fabsf(curErr) * cfg.curvGain + fabsf(dFilt) * 0.045f, 0.0f, 1.0f);
        float targetSpeed = baseSpd - (baseSpd - cornerSpd) * curvPred;

        float steer = 0.0f;
        // Detector de curba de 90 de grade / ac de par (cluster mare pe o singura parte)
        if (leftCluster >= 4 && rightCluster <= 1) {
          state = ST_CORNER_90_L;
          targetSpeed = cornerSpd * 0.78f;
          steer = -0.95f;
        } else if (rightCluster >= 4 && leftCluster <= 1) {
          state = ST_CORNER_90_R;
          targetSpeed = cornerSpd * 0.78f;
          steer = 0.95f;
        } else {
          state = ST_RUNNING;
          // PID + Feedforward quadratic (cur * |cur|) pentru raspuns exploziv pe margini
          steer = cfg.kp * curErr
                + cfg.ki * integral
                + cfg.kd * dFilt
                + cfg.kff * (curErr * fabsf(curErr));
        }

        // Mixare diferentiala (senzor < 0 = linie spre stanga -> motor stanga incetineste, dreapta accelereaza)
        cmdL = targetSpeed + steer;
        cmdR = targetSpeed - steer;

        // Limitare pastrand diferenta de directie daca unul din motoare satureaza
        float maxMag = fmaxf(fabsf(cmdL), fabsf(cmdR));
        if (maxMag > 1.0f) {
          cmdL /= maxMag;
          cmdR /= maxMag;
        }
        setMotors(cmdL, cmdR, voltScale);

        // Salvam in istoricul de miscare la fiecare ~20ms
        if (nowMs - lastHistPushMs >= 20) {
          lastHistPushMs = nowMs;
          histBuf[histHead] = {cmdL, cmdR};
          histHead = (histHead + 1) % HIST_LEN;
        }
      }

      portENTER_CRITICAL(&mux);
      memcpy(tel.sensors, norm, sizeof(norm));
      tel.err = curErr;
      portEXIT_CRITICAL(&mux);

      // Frecventa tinta ~500-700 Hz (lasa timp minim de scheduler RTOS)
      vTaskDelay(1);
    }

    portENTER_CRITICAL(&mux);
    tel.state      = state;
    tel.running    = (state == ST_RUNNING || state == ST_CORNER_90_L || state == ST_CORNER_90_R || state == ST_LOST_SEARCH || state == ST_LOST_BACKTRACK);
    tel.vbat       = vbatFilt;
    tel.batSenseOk = divOk;
    portEXIT_CRITICAL(&mux);
  }
}

// ============================================================================
// 9. WI-FI SOFTAP, PORTAL CAPTIV SI API HTTP PENTRU TELEFON
// ============================================================================
const char* stateToStr(RobotState s) {
  switch (s) {
    case ST_IDLE:               return "IDLE";
    case ST_RUNNING:            return "RUNNING";
    case ST_CORNER_90_L:        return "CORNER_90_L";
    case ST_CORNER_90_R:        return "CORNER_90_R";
    case ST_LOST_SEARCH:        return "LOST_SEARCH";
    case ST_LOST_BACKTRACK:     return "LOST_BACKTRACK";
    case ST_OFF_TRACK_STOPPED:  return "OFF_TRACK_STOPPED";
    case ST_CALIBRATING_SWEEP:  return "CAL_SWEEP";
    case ST_CALIBRATING_MANUAL: return "CAL_MANUAL";
    case ST_LOW_BATTERY:        return "LOW_BATTERY";
    default:                    return "UNKNOWN";
  }
}

void startWiFiAP() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM); // Optimizare consum Wi-Fi fara a pierde conexiunea
  dnsServer.start(53, "*", WiFi.softAPIP());
  wifiEnabled = true;
}

void stopWiFiAP() {
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiEnabled = false;
}

void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html", INDEX_HTML);
  });

  server.on("/api/status", HTTP_GET, []() {
    Telemetry t;
    Config c;
    portENTER_CRITICAL(&mux);
    t = tel;
    c = cfg;
    portEXIT_CRITICAL(&mux);

    char buf[512];
    int n = snprintf(buf, sizeof(buf),
      "{\"state\":\"%s\",\"running\":%s,\"vbat\":%.2f,\"batSenseOk\":%s,"
      "\"hz\":%lu,\"err\":%.3f,\"autoLearn\":%s,\"learnCost\":%.4f,"
      "\"kp\":%.3f,\"kd\":%.4f,\"s\":[",
      stateToStr(t.state), t.running ? "true" : "false", t.vbat,
      t.batSenseOk ? "true" : "false", (unsigned long)t.loopHz, t.err,
      c.autoLearn ? "true" : "false", t.learnCost, c.kp, c.kd);
    for (int i = 0; i < 16; i++) {
      n += snprintf(buf + n, sizeof(buf) - n, "%u%s", t.sensors[i], (i < 15) ? "," : "]}");
    }
    server.send(200, "application/json", buf);
  });

  server.on("/api/config", HTTP_GET, []() {
    if (server.args() > 0) {
      portENTER_CRITICAL(&mux);
      if (server.hasArg("targetV"))     cfg.targetV     = constrain(server.arg("targetV").toFloat(), 3.0f, 8.4f);
      if (server.hasArg("maxSpd"))      cfg.maxSpd      = constrain(server.arg("maxSpd").toInt(), 10, 100);
      if (server.hasArg("cornerSpd"))   cfg.cornerSpd   = constrain(server.arg("cornerSpd").toInt(), 10, 90);
      if (server.hasArg("curvGain"))    cfg.curvGain    = constrain(server.arg("curvGain").toFloat(), 0.0f, 2.0f);
      if (server.hasArg("kp"))          cfg.kp          = constrain(server.arg("kp").toFloat(), 0.0f, 5.0f);
      if (server.hasArg("ki"))          cfg.ki          = constrain(server.arg("ki").toFloat(), 0.0f, 2.0f);
      if (server.hasArg("kd"))          cfg.kd          = constrain(server.arg("kd").toFloat(), 0.0f, 0.5f);
      if (server.hasArg("kff"))         cfg.kff         = constrain(server.arg("kff").toFloat(), 0.0f, 2.0f);
      if (server.hasArg("lostMs"))      cfg.lostMs      = constrain(server.arg("lostMs").toInt(), 150, 2000);
      if (server.hasArg("autoLearn"))   cfg.autoLearn   = (server.arg("autoLearn").toInt() == 1);
      if (server.hasArg("whiteLine"))   cfg.whiteLine   = (server.arg("whiteLine").toInt() == 1);
      if (server.hasArg("backtrackEn")) cfg.backtrackEn = (server.arg("backtrackEn").toInt() == 1);
      if (server.hasArg("autoStopEn"))  cfg.autoStopEn  = (server.arg("autoStopEn").toInt() == 1);
      if (server.hasArg("invA"))        cfg.invA        = (server.arg("invA").toInt() == 1);
      if (server.hasArg("invB"))        cfg.invB        = (server.arg("invB").toInt() == 1);
      if (server.hasArg("irPulse"))     cfg.irPulse     = (server.arg("irPulse").toInt() == 1);
      portEXIT_CRITICAL(&mux);
      server.send(200, "text/plain", "OK");
      return;
    }

    Config c;
    portENTER_CRITICAL(&mux);
    c = cfg;
    portEXIT_CRITICAL(&mux);

    char buf[384];
    snprintf(buf, sizeof(buf),
      "{\"targetV\":%.2f,\"maxSpd\":%u,\"cornerSpd\":%u,\"curvGain\":%.2f,"
      "\"kp\":%.3f,\"ki\":%.3f,\"kd\":%.4f,\"kff\":%.3f,\"lostMs\":%u,"
      "\"autoLearn\":%s,\"whiteLine\":%s,\"backtrackEn\":%s,\"autoStopEn\":%s,"
      "\"invA\":%s,\"invB\":%s,\"irPulse\":%s}",
      c.targetV, c.maxSpd, c.cornerSpd, c.curvGain, c.kp, c.ki, c.kd, c.kff, c.lostMs,
      c.autoLearn ? "true" : "false", c.whiteLine ? "true" : "false",
      c.backtrackEn ? "true" : "false", c.autoStopEn ? "true" : "false",
      c.invA ? "true" : "false", c.invB ? "true" : "false", c.irPulse ? "true" : "false");
    server.send(200, "application/json", buf);
  });

  server.on("/api/cmd", HTTP_GET, []() {
    String c = server.arg("c");
    if (c == "start")           { cmdStartReq = true; server.send(200, "text/plain", "Robot PORNIT!"); }
    else if (c == "stop")       { cmdStopReq  = true; server.send(200, "text/plain", "Robot OPRIT!"); }
    else if (c == "cal_sweep")  { cmdCalReq   = 1;    server.send(200, "text/plain", "Calibrare Sweep (2.4s)..."); }
    else if (c == "cal_manual") { cmdCalReq   = 2;    server.send(200, "text/plain", "Misca robotul peste linie (4s)..."); }
    else if (c == "save")       { saveSettings();     server.send(200, "text/plain", "Salvat in Flash!"); }
    else if (c == "defaults")   { loadDefaults();     server.send(200, "text/plain", "Valori optime restaurate!"); }
    else if (c == "wifi_off")   { server.send(200, "text/plain", "Wi-Fi OPRIT"); delay(250); stopWiFiAP(); }
    else                        { server.send(400, "text/plain", "Comanda necunoscuta"); }
  });

  server.onNotFound([]() {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString(), true);
    server.send(302, "text/plain", "");
  });
  server.begin();
}

// ============================================================================
// 10. SETUP & LOOP (CORE 0 - WI-FI + BUTON FIZIC BOOT)
// ============================================================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_BOOT_BTN, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);

  initQTR();
  initMotors();
  loadSettings();

  startWiFiAP();
  setupWebServer();

  // Pornim bucla critica de PID si senzori pe Core 1 (izolata de Wi-Fi)
  xTaskCreatePinnedToCore(
    controlTask,
    "LFR_Control",
    8192,
    nullptr,
    configMAX_PRIORITIES - 2,
    nullptr,
    1
  );
}

void loop() {
  if (wifiEnabled) {
    dnsServer.processNextRequest();
    server.handleClient();
  }

  // Buton fizic BOOT (GPIO0): apasare scurta = START/STOP, apasare lunga >= 1.5s = Wi-Fi ON/OFF
  static bool btnPrev = HIGH;
  static uint32_t btnDownMs = 0;
  static bool longHandled = false;
  bool btnNow = digitalRead(PIN_BOOT_BTN);

  if (btnPrev == HIGH && btnNow == LOW) {
    btnDownMs = millis();
    longHandled = false;
  } else if (btnNow == LOW && !longHandled && (millis() - btnDownMs >= 1500)) {
    longHandled = true;
    if (wifiEnabled) stopWiFiAP();
    else             startWiFiAP();
  } else if (btnPrev == LOW && btnNow == HIGH && !longHandled && (millis() - btnDownMs >= 40)) {
    if (tel.running) cmdStopReq = true;
    else             cmdStartReq = true;
  }
  btnPrev = btnNow;

  vTaskDelay(pdMS_TO_TICKS(5));
}
