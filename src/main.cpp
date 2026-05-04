#include <Adafruit_MCP4728.h>
#include <Wire.h>

// ---------- Піни ----------
const uint8_t PIN_THROTTLE = 7; // D7: вхід PWM (Throttle з Cube)

// ---------- Параметри PWM ----------
const int PWM_MIN = 1000;    // мкс
const int PWM_CENTER = 1500; // мкс
const int PWM_MAX = 2000;    // мкс
const int PWM_TOLER = 100;   // мкс (мертва зона ±100)

// ---------- Реальне живлення MCP4728 ----------
const float VDD_DAC = 5.00f; // дс 5В
const int DAC_MAX = 4095;

Adafruit_MCP4728 mcp;

// ---------- Захват імпульсу ----------
volatile uint32_t tRise = 0, tFall = 0;
volatile bool newPulse = false;
volatile int pulseUs = PWM_CENTER;

// ---------- Шкали ----------
const float POT_A_V_MIN = 0.50f;
const float POT_A_V_MAX = 3.00f;

const float POT_B_V_MIN = 0.25f;
const float POT_B_V_MAX = 1.54f;

const float POT_C_V_MIN = 0.50f;
const float POT_C_V_MAX = 3.00f;

const float POT_D_V_MIN = 0.25f;
const float POT_D_V_MAX = 1.54f;

// Neutral settings
const float NEUTRAL_THRESHOLD_PCT = 12;
const float NEUTRAL_IBR_PCT = 30.0f;
const int NEUTRAL_TAP_TIME = 2000;
unsigned long neutralTapStartTime = 0;
bool isNeutral = true;

// ---------- Helpers ----------
static inline float clampf(float x, float a = 0.0f, float b = 3.0f)
{
  return x < a ? a : (x > b ? b : x);
}

uint16_t voltsToCode(float v)
{
  v = clampf(v, 0.0f, VDD_DAC);
  return (uint16_t)((v / VDD_DAC) * DAC_MAX + 0.5f);
}

void setMcpChannelVoltage(channel id, float v)
{
  mcp.setChannelValue(id, voltsToCode(v));
}

float convertPctToVoltage(float pct, float vMin, float vMax)
{
  return vMin + (vMax - vMin) * (pct / 100.0f);
}

// ---------- % throttle ----------
float throttlePercentFromPulse(int us)
{
  if (us < PWM_MIN)
    us = PWM_MIN;
  if (us > PWM_MAX)
    us = PWM_MAX;

  int dev = abs(us - PWM_CENTER);
  if (dev <= PWM_TOLER)
    return 0.0f;

  float span = (PWM_MAX - PWM_CENTER) - PWM_TOLER;
  float pct = (dev - PWM_TOLER) / span * 100.0f;

  if (pct < 0)
    pct = 0;
  if (pct > 100)
    pct = 100;

  return pct;
}

// ---------- ISR ----------
void ISR_throttle()
{
  if (digitalRead(PIN_THROTTLE))
    tRise = micros();
  else
  {
    tFall = micros();
    int d = (int)(tFall - tRise);
    if (d >= 800 && d <= 2200)
    {
      pulseUs = d;
      newPulse = true;
    }
  }
}

void setThrottle(float pct = 0)
{
  // TODO: refactor
  float v1 = convertPctToVoltage(pct, POT_A_V_MIN, POT_A_V_MAX);
  float v2 = convertPctToVoltage(pct, POT_B_V_MIN, POT_B_V_MAX);

  // ОБМЕЖЕННЯ до 0..3.0 В
  v1 = clampf(v1);
  v2 = clampf(v2);

  setMcpChannelVoltage(MCP4728_CHANNEL_A, v1);
  setMcpChannelVoltage(MCP4728_CHANNEL_B, v2);
}

void setIBR(float pct = 0)
{
  float v3 = convertPctToVoltage(pct, POT_C_V_MIN, POT_C_V_MAX);
  float v4 = convertPctToVoltage(pct, POT_D_V_MIN, POT_D_V_MAX);

  v3 = clampf(v3);
  v4 = clampf(v4);

  setMcpChannelVoltage(MCP4728_CHANNEL_C, v3);
  setMcpChannelVoltage(MCP4728_CHANNEL_D, v4);
}

void releaseIBR()
{
  setIBR();

  neutralTapStartTime = 0;
}

void tapIBR()
{
  if (neutralTapStartTime == 0 && !isNeutral)
  {
    setIBR(NEUTRAL_IBR_PCT);
    neutralTapStartTime = millis();
  }

  if (neutralTapStartTime > 0 && millis() - neutralTapStartTime > NEUTRAL_TAP_TIME)
  {
    releaseIBR();
    isNeutral = true;
  }
}

void setup()
{
  Serial.begin(115200);
  delay(100);

  pinMode(PIN_THROTTLE, INPUT);

  attachInterrupt(digitalPinToInterrupt(PIN_THROTTLE), ISR_throttle, CHANGE);

  if (!mcp.begin())
  {
    Serial.println("MCP4728 not found\n");
  }

  Serial.println("MCP4728 set up\n");

  releaseIBR();
  setThrottle();
}

void loop()
{
  float pct = throttlePercentFromPulse((int)pulseUs);

  if (pct < NEUTRAL_THRESHOLD_PCT)
  {
    tapIBR();
  }
  else
  {
    releaseIBR();
    isNeutral = false;
  }

  setThrottle(pct);

  // Serial.print("isNeutral: ");
  // Serial.print(isNeutral);

  // Serial.print(" | pct: ");
  // Serial.print(pct);

  // Serial.print("\n");

  delay(50);
}