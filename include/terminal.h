#pragma once
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <Wire.h>

extern Adafruit_SH1106G display;  // defined in terminal.cpp

void typeText(const char* text, int delayMs);
void typeLine(const char* text, int y, int delayMs);
void terminalBootSequence();