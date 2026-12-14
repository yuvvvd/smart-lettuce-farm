// SMART LETTUCE FARM - Arduino Uno (Tinkercad)
// SOB 3 : finite state machine (switch/case, transitions per state)
// SOB 14: "EXPECTED / OBSERVED" comments describe the physical behaviour
// SOB 16: polling state-change detection, no delay(), no pulseIn()
// SOB 17: hardware interrupts (lid switch on D2, ultrasonic echo on D3)

// ---------- Pins ----------
const byte LID_PIN    = 2;   // slide switch to GND, INPUT_PULLUP: LOW = closed, HIGH = open
const byte ECHO_PIN   = 3;   // HC-SR04 echo (interrupt pin)
const byte LIGHT_PIN  = 5;   // grow LEDs (PWM)
const byte PUMP_PIN   = 6;   // mist pump (via NPN)
const byte TRIG_PIN   = 8;   // HC-SR04 trigger
const byte FAN_PIN    = 9;   // cooling fan (via NPN)
const byte HEATER_PIN = 10;  // LED standing in for a heater
const byte BUZZER_PIN = 11;  // piezo (tone() uses Timer2: no PWM on D3/D11, neither is used for PWM)
const byte ALARM_PIN  = 12;  // red alarm LED
const byte TEMP_PIN   = A0;  // TMP36
const byte LDR_PIN    = A1;  // room light, OUTSIDE the box

// ---------- Targets (sources in the report) ----------
const float DAY_TEMP = 24.0, NIGHT_TEMP = 20.0;
const unsigned int DAY_MINUTES = 14 * 60;            // 14 h light / 10 h dark
const unsigned int MIST_ON_MIN = 2;                  // design choice: 2 min per cycle
const unsigned int DAY_CYCLE = 60, NIGHT_CYCLE = 120;
const float BAND = 1.0;                              // design choice (hysteresis band)
const float OVERHEAT_ON = 30.0, OVERHEAT_OFF = 28.0; // design choice
const float TANK_EMPTY_CM = 10.0, TANK_OK_CM = 8.0;  // distance sensor-to-water; measure your own tank
const int BRIGHT_ON = 700, BRIGHT_OFF = 600;         // LDR thresholds, calibrate in Serial

// Demo clock: 250 ms = 1 farm minute. Real farm: 60000
const unsigned long MS_PER_FARM_MIN = 250;

// ---------- State machine ----------
enum State : byte { NORMAL, TANK_EMPTY, OVERHEAT, LID_OPEN };
State state = NORMAL;
State lastState = (State)255;   // forces the first change report

// ---------- Shared with interrupts: must be volatile ----------
volatile bool lidTripped = false;          // set by ISR, cleared by loop()
volatile unsigned int lidOpenCount = 0;    // SOB 17: counts lid openings
volatile unsigned long lastLidIsrMs = 0;
volatile unsigned long echoStart = 0, echoWidth = 0;
volatile bool echoReady = false;

// ---------- Memory ----------
unsigned int farmMinute = 0;
unsigned long lastMinuteMs = 0, lastPingMs = 0, lastEchoMs = 0;
unsigned long lastPrintMs = 0, lidClosedSince = 0;
bool trigHigh = false;
float distanceCm = -1, tempC = 20;
bool tankEmpty = true;                     // fail-safe: empty until proven full
bool tooHot = false, roomBright = false, lidOpen = false;
bool heating = false, cooling = false;
bool lastTankEmpty = true, lastRoomBright = false;
unsigned int lastLidCount = 0;

// ---------- Interrupt service routines ----------
void lidISR() {                            // runs the instant the lid opens (RISING edge)
  lidTripped = true;
  unsigned long t = millis();              // millis() can be READ here, it just does not advance
  if (t - lastLidIsrMs > 50) {             // ignore contact bounce when counting
    lidOpenCount++;
    lastLidIsrMs = t;
  }
  digitalWrite(PUMP_PIN, LOW);             // EXPECTED: everything stops at once
  digitalWrite(LIGHT_PIN, LOW);
  digitalWrite(FAN_PIN, LOW);
  digitalWrite(HEATER_PIN, LOW);
  digitalWrite(ALARM_PIN, HIGH);
}

void echoISR() {                           // times the echo pulse without pulseIn()
  if (digitalRead(ECHO_PIN) == HIGH) {
    echoStart = micros();
  } else {
    echoWidth = micros() - echoStart;
    echoReady = true;
  }
}

void setup() {
  pinMode(LID_PIN, INPUT_PULLUP);
  pinMode(ECHO_PIN, INPUT);
  pinMode(LIGHT_PIN, OUTPUT);
  pinMode(PUMP_PIN, OUTPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(FAN_PIN, OUTPUT);
  pinMode(HEATER_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(ALARM_PIN, OUTPUT);
  attachInterrupt(digitalPinToInterrupt(LID_PIN), lidISR, RISING);
  attachInterrupt(digitalPinToInterrupt(ECHO_PIN), echoISR, CHANGE);
  Serial.begin(115200);                    // fast baud: a Serial.print never waits long for buffer space
  Serial.println(F("Type d = day, n = night"));
}

void loop() {
  unsigned long now = millis();
  updateClock(now);
  readTank(now);
  readSensors();
  checkLid(now);
  updateState();      // SOB 3: transitions
  reportChanges();    // SOB 16: change detection
  driveOutputs();     // SOB 3: outputs of the current state
  printStatus(now);
}

void updateClock(unsigned long now) {
  if (now - lastMinuteMs >= MS_PER_FARM_MIN) {
    lastMinuteMs = now;
    farmMinute = (farmMinute + 1) % 1440;
  }
  if (Serial.available()) {                // test shortcut
    char c = Serial.read();
    if (c == 'd') farmMinute = 0;
    if (c == 'n') farmMinute = DAY_MINUTES;
  }
}

void readTank(unsigned long now) {
  // Trigger pulse spread over two loop passes (no delay needed)
  if (trigHigh) {
    digitalWrite(TRIG_PIN, LOW);
    trigHigh = false;
  } else if (now - lastPingMs >= 200) {
    lastPingMs = now;
    digitalWrite(TRIG_PIN, HIGH);
    trigHigh = true;
  }

  if (echoReady) {
    noInterrupts();                        // copy safely (4-byte value)
    unsigned long width = echoWidth;
    echoReady = false;
    interrupts();
    distanceCm = width * 0.0343 / 2.0;
    lastEchoMs = now;
    if (distanceCm > TANK_EMPTY_CM) tankEmpty = true;
    else if (distanceCm < TANK_OK_CM) tankEmpty = false;
  }
  if (now - lastEchoMs > 1000) tankEmpty = true;   // sensor failed: fail safe
}

void readSensors() {
  tempC = (analogRead(TEMP_PIN) * 5.0 / 1024.0 - 0.5) * 100.0;
  bool sensorFault = (tempC < 0 || tempC > 50);    // impossible reading = broken sensor
  if (sensorFault || tempC > OVERHEAT_ON) tooHot = true;   // fail safe: treat as overheat
  else if (tempC < OVERHEAT_OFF) tooHot = false;

  int light = analogRead(LDR_PIN);
  if (light > BRIGHT_ON) roomBright = true;
  else if (light < BRIGHT_OFF) roomBright = false;
}

void checkLid(unsigned long now) {
  bool tripped;
  noInterrupts();                          // read and clear the ISR flag without a race
  tripped = lidTripped;
  if (digitalRead(LID_PIN) == LOW) lidTripped = false;
  interrupts();

  if (digitalRead(LID_PIN) == HIGH || tripped) {
    lidOpen = true;                        // open now, or opened briefly since the last pass
    lidClosedSince = now;
  } else if (now - lidClosedSince >= 500) {
    lidOpen = false;                       // closed steadily for 0.5 s
  }
}

// SOB 3: finite state machine. What happens next depends on the CURRENT state.
// Priority on every exit: lid open > overheat > empty tank.
void updateState() {
  switch (state) {
    case NORMAL:
      if (lidOpen) state = LID_OPEN;
      else if (tooHot) state = OVERHEAT;
      else if (tankEmpty) state = TANK_EMPTY;
      break;
    case TANK_EMPTY:
      if (lidOpen) state = LID_OPEN;
      else if (tooHot) state = OVERHEAT;
      else if (!tankEmpty) state = NORMAL;
      break;
    case OVERHEAT:
      if (lidOpen) state = LID_OPEN;
      else if (!tooHot) state = tankEmpty ? TANK_EMPTY : NORMAL;
      break;
    case LID_OPEN:
      if (!lidOpen) state = tooHot ? OVERHEAT : (tankEmpty ? TANK_EMPTY : NORMAL);
      break;
  }
}

void printStateName(byte s) {
  if (s == NORMAL) Serial.print(F("NORMAL"));
  else if (s == TANK_EMPTY) Serial.print(F("TANK_EMPTY"));
  else if (s == OVERHEAT) Serial.print(F("OVERHEAT"));
  else Serial.print(F("LID_OPEN"));
}

void reportChanges() {                     // SOB 16: act only when something CHANGES
  if (tankEmpty != lastTankEmpty) {
    Serial.println(tankEmpty ? F(">> Tank empty") : F(">> Tank refilled"));
    lastTankEmpty = tankEmpty;
  }
  if (roomBright != lastRoomBright) {
    Serial.println(roomBright ? F(">> Room bright: dim") : F(">> Room dark: full"));
    lastRoomBright = roomBright;
  }

  noInterrupts();
  unsigned int count = lidOpenCount;
  interrupts();
  if (count != lastLidCount) {
    Serial.print(F(">> Lid opened, total = "));
    Serial.println(count);
    lastLidCount = count;
  }

  if (state != lastState) {
    Serial.print(F(">> State: "));
    printStateName(state);
    Serial.println();
    if (state == NORMAL) noTone(BUZZER_PIN);
    else tone(BUZZER_PIN, 1000, 300);      // non-blocking beep
    lastState = state;
  }
}

void driveOutputs() {
  bool isDay = farmMinute < DAY_MINUTES;
  float target = isDay ? DAY_TEMP : NIGHT_TEMP;
  unsigned int mistTime = isDay ? farmMinute % DAY_CYCLE
                                : (farmMinute - DAY_MINUTES) % NIGHT_CYCLE;

  // Hysteresis stops rapid on/off chatter
  if (tempC > target + BAND) cooling = true;
  else if (tempC <= target) cooling = false;
  if (tempC < target - BAND) heating = true;
  else if (tempC >= target) heating = false;

  bool mistDue = (mistTime < MIST_ON_MIN);
  int light = isDay ? (roomBright ? 100 : 255) : 0;   // LDR dims LEDs when the room is bright
  bool pump = false, fan = false, heat = false;

  switch (state) {                         // outputs belong to the state
    case NORMAL:
      pump = mistDue; fan = cooling; heat = heating;
      break;
    case TANK_EMPTY:                       // pump stops, plants keep light and temperature control
      pump = false; fan = cooling; heat = heating;
      break;
    case OVERHEAT:                         // light off, fan on, heater off
      pump = mistDue; fan = true; heat = false; light = 0;
      break;
    case LID_OPEN:                         // everything off
      pump = false; fan = false; heat = false; light = 0;
      break;
  }
  bool alarm = (state != NORMAL);

  noInterrupts();                          // the lid flag is checked in the same instant as the writes,
  if (lidTripped) {                        // so an ISR cannot be overwritten by a stale decision
    pump = false; fan = false; heat = false; light = 0; alarm = true;
  }
  analogWrite(LIGHT_PIN, light);
  digitalWrite(PUMP_PIN, pump);
  digitalWrite(FAN_PIN, fan);
  digitalWrite(HEATER_PIN, heat);
  digitalWrite(ALARM_PIN, alarm);
  interrupts();
}

void printStatus(unsigned long now) {
  if (now - lastPrintMs < 1000) return;
  lastPrintMs = now;
  Serial.print(farmMinute / 60); Serial.print(F("h "));
  printStateName(state);
  Serial.print(F(" ")); Serial.print(tempC, 1);
  Serial.print(F("C ")); Serial.print(distanceCm, 1);
  Serial.print(F("cm L=")); Serial.print(analogRead(LDR_PIN));
  Serial.print(F(" P=")); Serial.print(digitalRead(PUMP_PIN));
  Serial.print(F(" F=")); Serial.print(digitalRead(FAN_PIN));
  Serial.print(F(" H=")); Serial.println(digitalRead(HEATER_PIN));
}
