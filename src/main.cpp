#include <Arduino.h>
#include <Wire.h>
#include <vl53l4cd_class.h>

// Pass -1 if XSHUT is not wired, or the pin number if it is
VL53L4CD sensor(&Wire, -1);

void setup() {
    Serial.begin(115200);
    Serial.println("Starting...");

    Wire.begin(); // Wire.begin(SDA, SCL) if using non-default pins

    sensor.begin();
    sensor.VL53L4CD_Off();       // reset the sensor
    sensor.InitSensor();
    sensor.VL53L4CD_SetRangeTiming(200, 0);  // 200ms budget
    sensor.VL53L4CD_StartRanging();
}

void loop() {
    uint8_t ready = 0;
    VL53L4CD_Result_t results;

    do {
        sensor.VL53L4CD_CheckForDataReady(&ready);
    } while (!ready);

    sensor.VL53L4CD_ClearInterrupt();
    sensor.VL53L4CD_GetResult(&results);

    Serial.print("Status = ");
    Serial.print(results.range_status);
    Serial.print(", Distance = ");
    Serial.print(results.distance_mm);
    Serial.println(" mm");
}