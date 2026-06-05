#include <Arduino.h>
#include <Wire.h>
#include <vl53l4cd_class.h>
#include "terminal.h"

// I2C buses
// VL53L4CD on default I2C (SDA=21, SCL=22)
// Display on second I2C bus
#define DISPLAY_SDA 17
#define DISPLAY_SCL 18
TwoWire Wire2 = TwoWire(1);

VL53L4CD sensor(&Wire, -1);

// Distance below which calibration starts (mm)
constexpr int NEAR_THRESHOLD_MM = 100;

// Timer & pulse variables
bool bip = false;
bool bipPrev = false;
bool calibrated = false;
int state = 0;
int delta = 20;
int calibration = 0;
int prevSensorValue = 0;
constexpr float alpha = 1.0f;

float prevTime = 0;
uint64_t nowTime = 0;
uint64_t lapseTime = 0;
uint64_t stopLockoutUntil = 0;

// --- Helper functions ---
bool blink(const int input) {
    return (input > calibration + delta || input < calibration - delta);
}

// bool pulse(bool bip, bool bipPrev) {
//     if (bip && !bipPrev) {
//         uint64_t t = esp_timer_get_time();
//         if (t - lastPulseTime >= pulseMinInterval) {
//             lastPulseTime = t;
//             return true;
//         }
//     }
//     return false;
// }

int readDistance() {
    uint8_t ready = 0;
    VL53L4CD_Result_t results;

    uint32_t start = millis();
    do {
        sensor.VL53L4CD_CheckForDataReady(&ready);
        if (millis() - start > 500) {
            Serial.println("Sensor timeout!");
            return prevSensorValue;  // bail out
        }
    } while (!ready);

    sensor.VL53L4CD_ClearInterrupt();
    sensor.VL53L4CD_GetResult(&results);
    if (results.range_status != 0) return prevSensorValue;
    return results.distance_mm;
}

void setup() {
    Wire.begin(21, 22);
    Wire2.begin(DISPLAY_SDA, DISPLAY_SCL);

    display.begin(0x3c, true);
    display.clearDisplay();
    display.setTextSize(4);
    display.setTextColor(SH110X_WHITE);

    sensor.begin();
    sensor.VL53L4CD_Off();
    sensor.InitSensor();
    sensor.VL53L4CD_SetRangeTiming(1, 0);
    sensor.VL53L4CD_StartRanging();

    if (readDistance() < 100) {
        terminalBootSequence();
    }
}

void loop() {
    const int sensorValue = readDistance();

    prevSensorValue = sensorValue;
    bip = blink(sensorValue);

    // --- Calibration with blinking text and alpha filter ---
    static uint64_t calibrationStartTime = 0;
    if (!calibrated) {
        if (calibrationStartTime == 0) calibrationStartTime = esp_timer_get_time();

        // Blinking "Calibrating..."
        static bool blinkState = false;
        if ((esp_timer_get_time() - calibrationStartTime) / 250000 % 2 == 0) blinkState = true;
        else blinkState = false;

        display.clearDisplay();
        display.setTextSize(1);
        display.setCursor(10, 30);
        if (blinkState) display.print("Starting timer...");
        display.display();

        // Alpha filter
        calibration = (1 - alpha) * calibration + alpha * sensorValue;

        // Finish calibration after 3 seconds
        if (esp_timer_get_time() - calibrationStartTime > 3000000) {
            calibrated = true;
            display.setTextSize(4);
            //Serial.print("Calibration finished: ");
            //Serial.println(calibration);
            delay(1000);
        }
        return; // skip rest of loop until calibrated
    }

    // --- Update calibration continuously ---
    calibration = (int)((1.0f - alpha) * calibration + alpha * sensorValue);

    // Rising edge detection
    bool risingEdge = bip && !bipPrev;

    // --- State machine ---
    switch (state) {

        // Waiting for first pulse
        case 0: {
            display.clearDisplay();
            display.setCursor(8, 20);

            const double time = prevTime / 1000000.0;

            if (time > 99.0)
                display.print(time, 1);
            else
                display.print(time, 2);

            display.display();

            if (risingEdge) {
                nowTime = esp_timer_get_time();

                // Start 1-second lockout
                stopLockoutUntil = nowTime + 1000000;

                state = 1;
            }

            break;
        }

        // Timer running
        case 1: {
            uint64_t currentTime = esp_timer_get_time();

            lapseTime = currentTime - nowTime;

            display.clearDisplay();
            display.setCursor(8, 20);
            display.print(lapseTime / 1000000.0, 2);

            // Show remaining lockout countdown
            if (currentTime < stopLockoutUntil) {
                display.setTextSize(1);
                display.setCursor(0, 0);

                float remaining =
                    (stopLockoutUntil - currentTime) / 1000000.0f;

                display.print("Wait ");
                display.print(remaining, 1);
                display.print("s");

                display.setTextSize(4);
            }

            display.display();

            if (risingEdge) {

                // Pulse occurred during lockout
                if (currentTime < stopLockoutUntil) {

                    // Reset countdown to 1 second
                    stopLockoutUntil = currentTime + 1000000;
                }
                else {

                    // Stop timer
                    prevTime = lapseTime;
                    state = 0;
                }
            }

            break;
        }

        default: {
            display.clearDisplay();
            display.setCursor(8, 20);
            display.print("The Emperor protects");
            display.display();
            break;
        }
    }

    bipPrev = bip;
}