#include <Adafruit_MCP4728.h>
#include <Wire.h>

// ----------------------------------------------------------
#define PIN_THROTTLE 7

#define DAC_LOW_MIN 215   // 0.25V
#define DAC_LOW_MAX 1250  // 1.54V
#define DAC_HIGH_MIN 420  // 0.5V
#define DAC_HIGH_MAX 2450 // 3V

#define PWM_MIN 1500
#define PWM_MAX 2000

#define NEUTRAL_THRESHOLD_PWM 1550
#define NEUTRAL_ACTIVATION_PWM 1650

#define NEUTRAL_TAP_TIME 1500
// ----------------------------------------------------------

// ---------- Захват імпульсу ----------
volatile int pulseUs = PWM_MIN;
volatile bool newPulse = false;
volatile unsigned long neutralTapStartTime = micros();
volatile unsigned long pulseBeginTime = micros(), pulseEndTime = micros();

volatile bool isNeutral = true;

Adafruit_MCP4728 mcp;

void printLogs(int pwm, int high, int low)
{
  Serial.print("pulseUs: ");
  Serial.print(pulseUs);
  // Serial.print("| pwm: ");
  // Serial.print(pwm);
  // Serial.print("| high: ");
  // Serial.print(high);
  // Serial.print("| low: ");
  // Serial.print(low);
  // Serial.print("| isNeutral: ");
  // Serial.print(isNeutral);
  Serial.print("\r\n");
}

static inline int clampf(unsigned long x, unsigned long a, unsigned long b)
{
  return x < a ? a : (x > b ? b : x);
}

void setMcpChannelVoltage(channel id, unsigned long v)
{
  mcp.setChannelValue(id, v);
}

int convertPwmToValue(unsigned long pwm, unsigned long min, unsigned long max)
{
  return min + (((pwm - PWM_MIN) * (max - min)) / (PWM_MAX - PWM_MIN));
}

void setMCPChannel(unsigned long pwm, channel chHigh, channel chLow)
{
  int high = convertPwmToValue(pwm, DAC_HIGH_MIN, DAC_HIGH_MAX);
  int low = convertPwmToValue(pwm, DAC_LOW_MIN, DAC_LOW_MAX);

  high = clampf(high, DAC_HIGH_MIN, DAC_HIGH_MAX);
  low = clampf(low, DAC_LOW_MIN, DAC_LOW_MAX);

  printLogs(pwm, high, low);

  mcp.setChannelValue(chHigh, high);
  mcp.setChannelValue(chLow, low);
}

void setThrottle(unsigned long pwm = PWM_MIN)
{
  Serial.print("Throttle | ");
  setMCPChannel(pwm, MCP4728_CHANNEL_A, MCP4728_CHANNEL_B);
}

void setIBR(unsigned long pwm = PWM_MIN)
{
  Serial.print("iBR      | ");

  setMCPChannel(pwm, MCP4728_CHANNEL_C, MCP4728_CHANNEL_D);
}

void releaseIBR()
{
  setIBR();
}

void tapIBR()
{
  if (!isNeutral)
  {
    setIBR(NEUTRAL_ACTIVATION_PWM);
    neutralTapStartTime = millis();
    isNeutral = true;
  }

  if (millis() - neutralTapStartTime > NEUTRAL_TAP_TIME)
  {
    releaseIBR();
  }
}

void ISR_throttle()
{
  if (digitalRead(PIN_THROTTLE) == HIGH)
    pulseBeginTime = micros();
  else
  {
    pulseUs = micros() - pulseBeginTime;
    newPulse = true;
  }
}

void setup()
{
  Serial.begin(115200);
  delay(10);

  pinMode(PIN_THROTTLE, INPUT_PULLUP);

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
  if (newPulse)
  {
    if (pulseUs < NEUTRAL_THRESHOLD_PWM)
    {
      pulseUs = PWM_MIN;
      tapIBR();
    }
    else
    {
      releaseIBR();
      isNeutral = false;
    }

    setThrottle(pulseUs);
  }
}