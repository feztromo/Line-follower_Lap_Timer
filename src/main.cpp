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

static uint64_t lastDisplayUpdate = 0;

// Timer & pulse variables
bool bip = false;
bool bipPrev = false;
bool calibrated = false;
bool waitingForSecondPulse = false;
int state = 0;
int delta = 20;
int calibration = 0;
int prevSensorValue = 0;
constexpr float alpha = 1.0f;

float prevTime = 0;
uint64_t nowTime = 0;
uint64_t lapseTime = 0;
uint64_t stopLockoutUntil = 0;
uint64_t restartLockUntil = 0;

// --- Helper functions ---
bool blink(const int input) {
    return (input > calibration + delta || input < calibration - delta);
}

void render(uint64_t currentTime, uint64_t lapseTime)
{
    display.clearDisplay();

    display.setTextSize(4);
    display.setCursor(8, 20);

    const double time = lapseTime / 1000000.0;

    if (time > 99.0)
        display.print(time, 1);
    else
        display.print(time, 2);

    if (state == 1 && currentTime < stopLockoutUntil) {

        display.setTextSize(1);
        display.setCursor(0, 0);
        display.print("WAIT");

        display.setTextSize(4); // restore
    }

    display.display();
}

bool readDistance(int &outDistance)
{
    uint8_t ready = 0;
    VL53L4CD_Result_t results;

    sensor.VL53L4CD_CheckForDataReady(&ready);

    if (!ready) {
        return false; // no new data this loop
    }

    sensor.VL53L4CD_ClearInterrupt();
    sensor.VL53L4CD_GetResult(&results);

    if (results.range_status != 0) {
        outDistance = prevSensorValue;
    } else {
        outDistance = results.distance_mm;
    }

    return true;
}

void setup() {
    Wire.begin(21, 22);
    Wire2.begin(DISPLAY_SDA, DISPLAY_SCL);

    Wire.setClock(1000000);
    Wire2.setClock(1000000);



    display.begin(0x3c, true);
    display.clearDisplay();
    display.setTextSize(4);
    display.setTextColor(SH110X_WHITE);

    sensor.begin();
    sensor.VL53L4CD_Off();
    sensor.InitSensor();
    sensor.VL53L4CD_SetRangeTiming(1, 0);
    sensor.VL53L4CD_StartRanging();

    int sensorValue = 0;
    bool gotFirst = false;

    uint64_t start = esp_timer_get_time();

    while (!gotFirst && esp_timer_get_time() - start < 2000000) {
        if (readDistance(sensorValue)) {
            gotFirst = true;
        }
    }

    prevSensorValue = sensorValue;

    if (sensorValue < 100) {
        terminalBootSequence();
    }
}

void loop()
{
    int sensorValue = prevSensorValue;

    if (readDistance(sensorValue)) {
        prevSensorValue = sensorValue;
    }

    bip = blink(sensorValue);

    if (!calibrated) {

        calibration = (1 - alpha) * calibration + alpha * sensorValue;

        static uint64_t t0 = esp_timer_get_time();

        if (esp_timer_get_time() - t0 > 3000000) {
            calibrated = true;
        }

        bipPrev = bip;
        return;
    }

    calibration = (int)((1.0f - alpha) * calibration + alpha * sensorValue);

    bool risingEdge = bip && !bipPrev;

    uint64_t now = esp_timer_get_time();

    // -------------------------
    // STATE MACHINE (NO DISPLAY)
    // -------------------------

    switch (state) {

        case 0: {
            if (risingEdge) {

                // cooldown active -> ignore pulses
                if (now < restartLockUntil) {
                    break;
                }

                if (!waitingForSecondPulse) {
                    waitingForSecondPulse = true;
                } else {
                    waitingForSecondPulse = false;

                    nowTime = now;
                    stopLockoutUntil = now + 3000000;

                    state = 1;
                }
            }
            break;
        }

        case 1: {
            lapseTime = now - nowTime;

            if (risingEdge) {

                if (now < stopLockoutUntil) {
                    stopLockoutUntil = now + 1000000;
                } else {

                    if (!waitingForSecondPulse) {
                        waitingForSecondPulse = true;
                    } else {
                        waitingForSecondPulse = false;

                        prevTime = lapseTime;
                        state = 0;

                        // 3 second cooldown before next start
                        restartLockUntil = now + 3000000;
                    }
                }
            }

            break;
        }
    }

    // DISPLAY (SLOW, INDEPENDENT)

    if (now - lastDisplayUpdate >= 50000) { // 20 Hz display

        render(now, lapseTime);

        lastDisplayUpdate = now;
    }

    bipPrev = bip;
}