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

float filtUs = PWM_CENTER;
const float ALPHA = 0.3f;

// ---------- Шкали ----------
const float POT_A_V_MIN = 0.50f;
const float POT_A_V_MAX = 3.00f;

const float POT_B_V_MIN = 0.25f;
const float POT_B_V_MAX = 1.54f;

const float POT_C_V_MIN = 0.50f;
const float POT_C_V_MAX = 3.00f;

const float POT_D_V_MIN = 0.25f;
const float POT_D_V_MAX = 1.54f;

const float NEUTRAL_THRESHOLD_PCT = 5;
const float NEUTRAL_IBR_PCT = 27;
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

void setAllMcpChannelsVoltage(float vA = POT_A_V_MIN, float vB = POT_B_V_MIN, float vC = POT_C_V_MIN, float vD = POT_D_V_MIN)
{
  mcp.setChannelValue(MCP4728_CHANNEL_A, voltsToCode(vA));
  mcp.setChannelValue(MCP4728_CHANNEL_B, voltsToCode(vB));
  mcp.setChannelValue(MCP4728_CHANNEL_C, voltsToCode(vC));
  mcp.setChannelValue(MCP4728_CHANNEL_D, voltsToCode(vD));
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

void handleThrottle(float throttlePct)
{
  // TODO: refactor
  float v1 = convertPctToVoltage(throttlePct, POT_A_V_MIN, POT_A_V_MAX);
  float v2 = convertPctToVoltage(throttlePct, POT_B_V_MIN, POT_B_V_MAX);

  // ОБМЕЖЕННЯ до 0..3.0 В
  v1 = clampf(v1);
  v2 = clampf(v2);

  setAllMcpChannelsVoltage(v1, v2);
}

void tapIBR()
{
  float v3 = convertPctToVoltage(NEUTRAL_IBR_PCT, POT_C_V_MIN, POT_C_V_MAX);
  float v4 = convertPctToVoltage(NEUTRAL_IBR_PCT, POT_D_V_MIN, POT_D_V_MAX);

  v3 = clampf(v3);
  v4 = clampf(v4);

  setMcpChannelVoltage(MCP4728_CHANNEL_C, v3);
  setMcpChannelVoltage(MCP4728_CHANNEL_D, v4);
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

  setAllMcpChannelsVoltage();
}

void loop()
{
  if (newPulse)
  {
    newPulse = false;
    filtUs = ALPHA * pulseUs + (1.0f - ALPHA) * filtUs;
  }

  float pct = throttlePercentFromPulse((int)filtUs);

  if (pct < NEUTRAL_THRESHOLD_PCT)
  {
    if (!isNeutral)
    {
      tapIBR();
      delay(1000);
    }

    isNeutral = true;
  }
  else
  {
    isNeutral = false;
  }

  handleThrottle(pct);

  Serial.print("isNeutral: ");
  Serial.print(isNeutral);

  Serial.print(" | pct: ");
  Serial.print(pct);

  Serial.print("\n");

  delay(50);
}