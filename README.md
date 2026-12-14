# Smart Lettuce Farm

A compact indoor lettuce farm (fits in a 40 × 40 × 40 cm box), controlled by an Arduino Uno and simulated in Tinkercad. It keeps the plants lit, misted and at the right temperature with almost no human attention, and fails safely when the tank runs empty, the box overheats or the lid is opened.

**Authors:** Yuv Dookheet (M01126453), Riyana Nursee (M01127632)

## Repository contents

| Path | What it is |
|---|---|
| `state_machine/state_machine.ino` | Main sketch: finite state machine, non-blocking, with hardware interrupts (SOB 3, 14, 16, 17) |
| `sequential/sequential.ino` | Same task written sequentially with `delay()` and `pulseIn()`, with comments showing how it would look as a state machine (SOB 3) |
| `docs/smart_lettuce_farm_report.pdf` | Full report: research targets, design, circuit, tests, references |

## Growing targets (sources in the report)

| Parameter | Target |
|---|---|
| Photoperiod | 14 h light / 10 h dark |
| Air temperature | 24 °C day, 20 °C night (±1 °C band) |
| Overheat fault | trips at 30 °C, clears at 28 °C |
| Misting | 2 min per hour by day, 2 min per 2 hours at night |
| Nutrient pH / EC | 5.5–6.5 / 1.3–1.8 dS m⁻¹ (set when filling the tank) |

## Hardware and pin map

| Pin | Part | Pin | Part |
|---|---|---|---|
| D2 (INT0) | Lid slide switch to GND | D9 | Cooling fan (DC motor via NPN) |
| D3 (INT1) | HC-SR04 echo | D10 | Heater (LED stand-in) |
| D5 (PWM) | Grow LEDs | D11 | Piezo buzzer |
| D6 | Mist pump (DC motor via NPN) | D12 | Red alarm LED |
| D8 | HC-SR04 trigger | A0 / A1 | TMP36 / LDR divider |

## States

| State | Light | Pump | Fan | Heater | Alarm |
|---|---|---|---|---|---|
| NORMAL | 255 by day (100 if room bright), 0 at night | mist on schedule | when cooling needed | when heating needed | off |
| TANK_EMPTY | as NORMAL | off | as NORMAL | as NORMAL | on |
| OVERHEAT | off | mist on schedule | on | off | on |
| LID_OPEN | off | off | off | off | on |

Priority on every transition: lid open > overheat > empty tank.

## Running it in Tinkercad

1. Build the circuit from the pin map (or open the shared Tinkercad design).
2. Paste `state_machine/state_machine.ino` into the Code panel (Text mode) and start the simulation.
3. Open the Serial Monitor. Type `d` to jump to day or `n` to jump to night.
4. Click the TMP36 to change temperature, click the HC-SR04 to change water distance, flip the slide switch to open the lid, and move the LDR slider to change room light.

Demo clock: 250 ms of real time = 1 farm minute, so a full day takes 6 minutes. Set `MS_PER_FARM_MIN` to 60000 for real time.

## Limitations

- Humidity, pH and EC are not measured (no suitable Tinkercad sensors).
- The heater is an LED stand-in; motors draw from the Uno 5 V pin, which is acceptable only in simulation.
- Temperature resolution is about 0.49 °C because of the 10-bit ADC.
