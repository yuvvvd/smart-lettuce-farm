// SMART LETTUCE FARM - SEQUENTIAL version (SOB 3)
// Same farm and same wiring as the state-machine sketch, written the
// traditional way: loop() runs top to bottom, WAITS with delay() and pulseIn(),
// and re-decides everything from scratch on every pass. There is no
// "current state" variable and no interrupt.

const byte LID_PIN = 2, ECHO_PIN = 3, LIGHT_PIN = 5, PUMP_PIN = 6, TRIG_PIN = 8;
const byte FAN_PIN = 9, HEATER_PIN = 10, BUZZER_PIN = 11, ALARM_PIN = 12;
const byte TEMP_PIN = A0, LDR_PIN = A1;

const float DAY_TEMP = 24.0, NIGHT_TEMP = 20.0, OVERHEAT_C = 30.0;
const unsigned int DAY_MINUTES = 14 * 60;
const float TANK_EMPTY_CM = 10.0;
const int BRIGHT = 700;
unsigned int farmMinute = 0;   // 1 farm minute = 250 ms (demo clock)

void setup() {
  pinMode(LID_PIN, INPUT_PULLUP);
  pinMode(ECHO_PIN, INPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(LIGHT_PIN, OUTPUT);
  pinMode(PUMP_PIN, OUTPUT);
  pinMode(FAN_PIN, OUTPUT);
  pinMode(HEATER_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ALARM_PIN, OUTPUT);
  Serial.begin(9600);
}

void loop() {
  // 1. Read every sensor, one after another, every pass.
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);                          // BLOCKS for 10 us
  digitalWrite(TRIG_PIN, LOW);
  long echoUs = pulseIn(ECHO_PIN, HIGH, 30000);   // BLOCKS until the echo returns (up to 30 ms)
  float distanceCm = echoUs * 0.0343 / 2.0;
  bool tankEmpty = (echoUs == 0 || distanceCm > TANK_EMPTY_CM);  // no echo = fail safe

  float tempC = (analogRead(TEMP_PIN) * 5.0 / 1024.0 - 0.5) * 100.0;
  bool overheat = (tempC > OVERHEAT_C || tempC < 0);
  bool roomBright = analogRead(LDR_PIN) > BRIGHT;
  bool lidOpen = (digitalRead(LID_PIN) == HIGH);  // polled: a flick shorter than one pass is missed

  bool isDay = farmMinute < DAY_MINUTES;
  float target = isDay ? DAY_TEMP : NIGHT_TEMP;
  unsigned int mistTime = isDay ? farmMinute % 60 : (farmMinute - DAY_MINUTES) % 120;

  // 2. One if / else-if chain decides ALL outputs again on every pass.
  // STATE MACHINE VERSION: each branch becomes a state (NORMAL, TANK_EMPTY,
  // OVERHEAT, LID_OPEN) inside switch(state). The conditions below become the
  // TRANSITIONS between states, each state lists only its own exits, and the
  // outputs sit inside the state that owns them instead of being re-written here.
  if (lidOpen) {                                  // would be: state LID_OPEN
    analogWrite(LIGHT_PIN, 0);
    digitalWrite(PUMP_PIN, LOW);
    digitalWrite(FAN_PIN, LOW);
    digitalWrite(HEATER_PIN, LOW);
    digitalWrite(ALARM_PIN, HIGH);
  } else if (overheat) {                          // would be: state OVERHEAT
    analogWrite(LIGHT_PIN, 0);
    digitalWrite(PUMP_PIN, LOW);
    digitalWrite(FAN_PIN, HIGH);
    digitalWrite(HEATER_PIN, LOW);
    digitalWrite(ALARM_PIN, HIGH);
  } else if (tankEmpty) {                         // would be: state TANK_EMPTY
    analogWrite(LIGHT_PIN, isDay ? 255 : 0);
    digitalWrite(PUMP_PIN, LOW);
    digitalWrite(FAN_PIN, tempC > target + 1);
    digitalWrite(HEATER_PIN, tempC < target - 1);
    digitalWrite(ALARM_PIN, HIGH);
  } else {                                        // would be: state NORMAL
    analogWrite(LIGHT_PIN, isDay ? (roomBright ? 100 : 255) : 0);
    digitalWrite(PUMP_PIN, mistTime < 2);
    // No hysteresis memory here: a sequential pass cannot "remember" that the fan was
    // already on, so the fan can flutter around the threshold. The state machine version
    // keeps cooling/heating flags to prevent that.
    digitalWrite(FAN_PIN, tempC > target + 1);
    digitalWrite(HEATER_PIN, tempC < target - 1);
    digitalWrite(ALARM_PIN, LOW);
  }

  // 3. Advance the demo clock and WAIT.
  farmMinute = (farmMinute + 1) % 1440;
  delay(250);   // BLOCKS: nothing else can run for 250 ms. A lid opened and closed inside
                // this window is never seen. STATE MACHINE VERSION: replace with
                // millis() timing so every state is checked on every pass.
}
