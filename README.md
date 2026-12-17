# Edge-Computing-Smart-Home-Appliance-Interrupts-Safety-
Built an interrupt-driven, fail-safe smart home controller on ESP32 using C++ and Wokwi, combining rising-edge PIR hardware interrupts with debounce, time-bounded analog gas/smoke hazard validation, and a fault-locked alarm state using a relay, buzzer, and LED.

![Platform](https://img.shields.io/badge/Platform-ESP32-blue)
![Simulator](https://img.shields.io/badge/Simulator-Wokwi-green)
![Language](https://img.shields.io/badge/Language-C%2B%2B%20%2F%20Arduino-orange)
![Program](https://img.shields.io/badge/DecodeLabs-2026%20Industrial%20Training-red)

## 📌 Project Overview
This project implements an **interrupt-driven, fail-safe smart home appliance controller** on an **ESP32 DevKitC v4** as part of the **DecodeLabs Industrial Training Kit (Batch 2026)** optional mastery phase.

Instead of relying on slow, sequential polling loops that create blind spots during critical events, this system combines:
- **Hardware Interrupts (ISRs)** for instant, event-driven smart lighting using a PIR motion sensor.
- **Multi-Sensor Safety Preemption** with a deterministic validation window for analog gas/smoke detection.
- **Locked Fault State & Audio-Visual Alerting** that cuts power to the controlled load and prevents unsafe auto-resumption until manually reset.

---

## 🏗️ System Architecture: The Triad of Edge Logic

1. **Convenience (Event-Driven Lighting):**  
   A PIR motion sensor triggers a hardware interrupt on the `RISING` edge to switch on the smart lighting relay immediately without polling overhead.
2. **Criticality (Safety Preemption):**  
   An analog gas/smoke input (simulated via a slide potentiometer in Wokwi) is continuously monitored. When readings cross the danger threshold, a `300 ms` validation window filters out transient spikes before confirming a real hazard.
3. **Actuation (Fail-Safe Cutoff & Alarm):**  
   A validated hazard immediately forces the system into `STATE_FAULT_LOCKED`, de-energizes the Normally Open (NO) relay, flashes a red LED, and sounds a buzzer.

---

## 🔌 Hardware Components & Pin Mapping (Wokwi)

| Component | Wokwi ID | Component Pin | ESP32 Pin | Function |
| :--- | :--- | :--- | :--- | :--- |
| **ESP32 DevKitC v4** | `esp` | Main MCU | — | Runs ISR logic, ADC sampling, and state machine |
| **PIR Motion Sensor** | `pir1` | `VCC` / `GND` / `OUT` | `5V` / `GND.1` / **`GPIO 27`** | Hardware interrupt (`RISING` edge, `INPUT_PULLUP`) |
| **Slide Potentiometer** | `pot1` | `VCC` / `GND` / `SIG` | `5V` / `GND.3` / **`GPIO 34`** | Simulates analog gas/smoke sensor (ADC1 input) |
| **Relay Module (NO)** | `relay1` | `VCC` / `GND` / `IN` | `5V` / `GND.2` / **`GPIO 26`** | Controls smart lighting/appliance load |
| **Buzzer** | `bz1` | `1` (-) / `2` (+) | `GND.1` / **`GPIO 25`** | Audible alarm during fault lockdown |
| **Red LED** | `led1` | `A` (+) / `C` (-) | **`GPIO 33`** / `GND.3` | Visual flashing fault alert indicator |

> **Hardware Safety Note (Real-World Deployment):**  
> Use a **Normally Open (NO)** relay configuration so that power loss or MCU failure defaults the load to an OFF/safe state. Remove the **JD-VCC jumper** on relay modules to achieve optical isolation between the ESP32 logic domain and the relay coil/AC load domain. Place a `220 Ω` current-limiting resistor in series with the LED and power the potentiometer/sensor within the ESP32 ADC's `0–3.3 V` input range.

---

## ⚙️ Firmware Engineering Highlights

- **`IRAM_ATTR` Interrupt Service Routine:** The PIR ISR is placed in fast internal instruction RAM (`IRAM_ATTR`) to avoid flash cache latency spikes.
- **Strict ISR Constraints:** No blocking calls inside the ISR—no `Serial.print()`, no `delay()`, and no dynamic memory allocation (`malloc()`).
- **`volatile` Shared State:** Flags and timestamps shared between the ISR and main loop (`pirMotionFlag`, `lastPirMicros`) are declared `volatile` to prevent stale CPU register caching.
- **Software Debounce Lockout:** An `80 ms` (`> 50 ms`) debounce window inside the ISR filters out transient false triggers.
- **Deterministic Validation Window:** A `300 ms` hazard confirmation window prevents false lockdowns from single noisy ADC spikes while ensuring persistent hazards trigger an immediate override.
- **CPU Stress Resilience:** A background floating-point workload runs inside `loop()` to demonstrate responsive interrupt capture and safety override under heavy CPU utilization.

---

## 🔄 Finite State Machine (FSM)

```text
STATE_NORMAL
   ├── PIR Rising Edge (ISR) ──► Turn Relay ON (5s Hold Timer)
   └── Gas ADC >= 2200 ────────► STATE_VALIDATING_HAZARD (300 ms window)
                                       ├── Drops below 2200 ──► STATE_NORMAL (Transient Spike Logged)
                                       └── Stays >= 2200 ─────► STATE_FAULT_LOCKED
                                                                   ├── Relay OFF (Locked)
                                                                   ├── Red LED Flashing (200 ms)
                                                                   └── Buzzer Pulsing (200 ms)
