#include <Arduino.h>

// Pins matching your diagram.json
const int PIR_PIN     = 27;  // pir1:OUT -> esp:27 (RISING interrupt)
const int GAS_ADC_PIN = 34;  // pot1:SIG -> esp:34 (Analog gas/smoke simulation)
const int RELAY_PIN   = 26;  // relay1:IN -> esp:26 (Normally Open fail-safe control)
const int BUZZER_PIN  = 25;  // bz1:2 -> esp:25 (bz1:1 -> GND.1)
const int RED_LED_PIN = 33;  // led1:A -> esp:33 (led1:C -> GND.3)

// Timing & Threshold Settings
const unsigned long PIR_DEBOUNCE_MS      = 80;     // > 50 ms debounce window
const unsigned long LIGHT_HOLD_MS        = 5000;   // Relay ON duration after motion
const unsigned long VALIDATION_WINDOW_MS = 300;    // Hazard confirmation window
const unsigned long FAULT_BLINK_MS       = 200;    // Fault LED/Buzzer toggle rate
const int           GAS_DANGER_THRESHOLD = 2200;   // Adjust slider (0-4095) to test fault

// ISR Shared State
volatile bool          pirMotionFlag      = false;
volatile unsigned long lastPirMicros      = 0;

enum ApplianceState {
  STATE_NORMAL,
  STATE_VALIDATING_HAZARD,
  STATE_FAULT_LOCKED
};

ApplianceState currentState      = STATE_NORMAL;
unsigned long  lastMotionMs      = 0;
unsigned long  validationStartMs = 0;
unsigned long  lastFaultToggleMs = 0;
bool           relayActive       = false;
bool           faultAlarmOn      = false;

// IRAM ISR: Fast, non-blocking, no Serial / delay / heap calls
void IRAM_ATTR onPirRisingISR() {
  unsigned long nowUs = micros();
  if ((nowUs - lastPirMicros) > (PIR_DEBOUNCE_MS * 1000UL)) {
    lastPirMicros = nowUs;
    pirMotionFlag = true;
  }
}

void setRelayState(bool on) {
  relayActive = on;
  // Active-HIGH for standard relay module; swap HIGH/LOW if active-LOW
  digitalWrite(RELAY_PIN, on ? HIGH : LOW);
}

void triggerFaultLockdown(int gasValue) {
  currentState = STATE_FAULT_LOCKED;
  setRelayState(false);  // Immediately cut normal lighting/load
  faultAlarmOn = true;
  lastFaultToggleMs = millis();
  digitalWrite(RED_LED_PIN, HIGH);
  digitalWrite(BUZZER_PIN, HIGH);

  Serial.print("[FAULT LOCKED] Gas/Smoke hazard validated (ADC=");
  Serial.print(gasValue);
  Serial.println("). Normal operation locked.");
}

void stressCpuBackground() {
  // Background computation load to test deterministic interrupt/override response
  volatile float result = 1.0002f;
  for (int i = 0; i < 20000; i++) {
    result = (result * 1.00002f) - 0.000015f;
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(PIR_PIN, INPUT_PULLUP);
  pinMode(GAS_ADC_PIN, INPUT);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_LED_PIN, OUTPUT);

  setRelayState(false);
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  attachInterrupt(digitalPinToInterrupt(PIR_PIN), onPirRisingISR, RISING);

  Serial.println("Project 4 Ready: PIR ISR + Gas Fail-Safe Override");
}

void loop() {
  unsigned long nowMs = millis();

  // Simulated background CPU workload
  stressCpuBackground();

  // Locked fault state: continuous buzzer + flashing red LED, lighting stays OFF
  if (currentState == STATE_FAULT_LOCKED) {
    setRelayState(false);
    if (nowMs - lastFaultToggleMs >= FAULT_BLINK_MS) {
      lastFaultToggleMs = nowMs;
      faultAlarmOn = !faultAlarmOn;
      digitalWrite(RED_LED_PIN, faultAlarmOn ? HIGH : LOW);
      digitalWrite(BUZZER_PIN, faultAlarmOn ? HIGH : LOW);
    }
    return;
  }

  int gasRaw = analogRead(GAS_ADC_PIN);

  // Safety override with multi-sample / time-bounded validation window
  if (currentState == STATE_NORMAL) {
    if (gasRaw >= GAS_DANGER_THRESHOLD) {
      currentState = STATE_VALIDATING_HAZARD;
      validationStartMs = nowMs;
      Serial.print("[ALERT] Gas threshold exceeded (ADC=");
      Serial.print(gasRaw);
      Serial.println("). Validating hazard...");
    }
  } else if (currentState == STATE_VALIDATING_HAZARD) {
    if (gasRaw >= GAS_DANGER_THRESHOLD) {
      if (nowMs - validationStartMs >= VALIDATION_WINDOW_MS) {
        triggerFaultLockdown(gasRaw);
        return;
      }
    } else {
      currentState = STATE_NORMAL;
      Serial.println("[INFO] Brief gas spike cleared; returned to NORMAL.");
    }
  }

  // Event-driven PIR lighting control
  if (pirMotionFlag) {
    noInterrupts();
    pirMotionFlag = false;
    interrupts();

    lastMotionMs = nowMs;
    setRelayState(true);
    Serial.println("[PIR] Motion detected -> Relay/Light ON");
  }

  if (relayActive && (nowMs - lastMotionMs >= LIGHT_HOLD_MS)) {
    setRelayState(false);
    Serial.println("[PIR] Hold time over -> Relay/Light OFF");
  }
}
