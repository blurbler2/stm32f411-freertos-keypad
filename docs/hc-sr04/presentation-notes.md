# HC-SR04 – Vortragsnotizen

**Vorlesung:** 30.11.2026, Fortgeschrittener Microcontrollerkurs (5. Semester)
**Demo:** 03.12.2026
**Handout:** `HC-SR04 - Ultraschall-Abstandsmessung mit Timer-Hardware (Handout).docx`
**Folien-PDF:** `HC-SR04 - Abstand messen mit Timer-Hardware & FreeRTOS.pdf`

Ergänzende Notizen: [BMP180](../bmp180/presentation-notes.md)

---

## 1. Kernaussage für die Folie

> Der HC-SR04 liefert nur einen Puls. Die eigentliche Arbeit ist Zeitmessung – und die gehört in
> die Timer-Hardware, nicht in eine Warteschleife. Der Interrupt weckt den Task, der Task rechnet
> nur noch um.

Damit ist der HC-SR04 das Gegenstück zum BMP180:

| Sensor | Problem | Lösung im Projekt |
|---|---|---|
| BMP180 | Rohwerte müssen kalibriert werden | I2C, 11 Kalibrierkonstanten, Integer-Formeln |
| HC-SR04 | Pulsdauer muss exakt gemessen werden | TIM2-Trigger, TIM3-PWM-Input, Task-Notification |

---

## 2. Der Sensor in 60 Sekunden

| Eigenschaft | Wert |
|---|---|
| Versorgung | 5 V, ca. 15 mA |
| Messbereich | 2 cm … 400 cm |
| Ultraschall | 40 kHz, 8 Schwingungen pro Messung |
| Trigger | High-Puls ≥ 10 µs |
| Echo | High-Puls, Dauer proportional zum Abstand, **5-V-Pegel** |
| Messzyklus | ≥ 60 ms, damit sich Trigger und Echo nicht überlagern |
| Genauigkeit | herstellerseitig bis 3 mm bei glattem, ebenem Ziel |

### Messprinzip

1. Der STM32 zieht `Trig` für mindestens 10 µs auf High.
2. Der Sensor sendet 8 Schwingungen bei 40 kHz (Burst, ca. 200 µs).
3. `Echo` geht auf High.
4. Trifft das Echo auf den Empfänger, geht `Echo` wieder auf Low.
5. Die High-Dauer ist die Laufzeit **hin und zurück**.

\[
s = \frac{c \cdot t}{2}
\]

Mit \(c \approx 343\,\text{m/s}\) bei 20 °C gilt praktisch:

\[
s\,[\text{mm}] \approx t\,[\text{µs}] \cdot 0{,}1717
\]

| Abstand | Pulsdauer |
|---|---|
| 2 cm | 116 µs |
| 10 cm | 582 µs |
| 50 cm | 2 912 µs |
| 1 m | 5 824 µs |
| 4 m | 23 295 µs |

### Temperatur korrigiert die Schallgeschwindigkeit

\[
c = 331{,}3 + 0{,}606 \cdot T\,[^\circ\text{C}]\ \text{m/s}
\]

Bei 5 824 µs (ca. 1 m) ergibt das:

| Temperatur | c | Abstand |
|---|---|---|
| 0 °C | 331,3 m/s | 965 mm |
| 20 °C | 343,4 m/s | 1000 mm |
| 30 °C | 349,5 m/s | 1018 mm |

**20 °C Unterschied ≈ 3,5 cm bei 1 m** – mehr als die angegebene Genauigkeit. Deshalb übernimmt
unser HC-SR04-Task die Temperatur vom BMP180 (`airTemp_0p1`); ohne BMP180 wird mit 20,0 °C
gerechnet.

---

## 3. Warum keine Warteschleife?

Der naive Ablauf aus dem alten Treiber:

```c
HAL_GPIO_WritePin(TRIG, GPIO_PIN_SET);
delay_us(10);                       /* CPU wartet aktiv */
HAL_GPIO_WritePin(TRIG, GPIO_PIN_RESET);

while (ECHO == LOW) { }             /* kein Timeout */
TIMER_START();
while (ECHO == HIGH) { }            /* bis zu 38 ms blockiert */
usec = TIMER_READ();
```

Unter FreeRTOS ist das doppelt problematisch:

| Problem | Folge |
|---|---|
| Aktives Warten | bis zu 38 ms pro Messung; niedriger priorisierte Tasks kommen nicht dran |
| Keine Timeouts | fehlt der Sensor, hängt das Programm für immer |
| Software-Flanken | ein Taskwechsel zwischen Flanke und Timerstart verfälscht die Messung |
| 60-ms-Pause | bleibt dem Aufrufer überlassen; sonst überlagern sich Echos |

Die Lösung: **Der Timer misst, die CPU schläft.**

---

## 4. Timer-Hardware

### Trigger: TIM2 als PWM

| Register | Wert | Wirkung |
|---|---|---|
| PSC | 15 | 16 MHz / 16 = 1 MHz → 1 Tick = 1 µs |
| ARR | 59 999 | 60 000 µs = 60 ms Periode |
| CCR1 | 10 | 10 µs High |
| Modus | PWM mode 1 | High, solange CNT < CCR1 |

Die Vorlesung rechnet mit 100 MHz (PSC 99). Unser Projekt läuft mit **16 MHz** (HSI, APB1-Teiler 1),
deshalb **PSC 15**. Der Treiber berechnet den Prescaler aus `HAL_RCC_GetPCLK1Freq()`; bei einem
anderen Takt stimmen die µs sonst nicht.

### Echo: TIM3 als PWM-Input

| Baustein | Einstellung | Wirkung |
|---|---|---|
| CH1 | Capture, steigende Flanke, direct | CCR1 = Periode seit der letzten steigenden Flanke |
| CH2 | Capture, fallende Flanke, indirect (TI1) | CCR2 = High-Dauer = Pulsdauer in µs |
| Slave Mode | Reset Mode, Trigger TI1FP1 | Zähler beginnt bei jeder steigenden Flanke bei 0 |
| PSC | 15 | 1 Tick = 1 µs |
| ARR | 65 535 | 65,5 ms – länger als das längste Echo (ca. 38 ms) |
| Interrupt | Capture Compare 2 | meldet die fertige Pulsdauer |

Der Interrupt liest nur CCR2 und schickt den Wert an den Task:

```c
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (htim != &s_htim_echo || htim->Channel != HAL_TIM_ACTIVE_CHANNEL_2) return;

    uint32_t width_us = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(s_dev->task, width_us, eSetValueWithOverwrite, &woken);
    portYIELD_FROM_ISR(woken);
}
```

Der Task schläft, bis der Wert da ist:

```c
xTaskNotifyStateClear(NULL);                       /* alten Wert verwerfen */
if (xTaskNotifyWait(0, 0xFFFFFFFF, &width, pdMS_TO_TICKS(200)) != pdTRUE)
    return HCSR04_ERR_TIMEOUT;
```

**Vorteile:** Die Messung ist unabhängig davon, wann der Interrupt bearbeitet wird. Es gibt keinen
aktiven Warteanteil, und ohne Echo endet der Task nach 200 ms mit einem Fehler.

---

## 5. So ist es im Projekt umgesetzt

| Datei | Aufgabe |
|---|---|
| `Core/Inc/hcsr04.h`, `Core/Src/hcsr04.c` | Timer-/GPIO-Init, Capture-Callback, Notification, Timeout, Bereichsprüfung |
| `Core/Inc/hcsr04_math.h`, `Core/Src/hcsr04_math.c` | reine Umrechnung µs + Temperatur → mm (host-testbar) |
| `Core/Src/app.c` | `Hcsr04Task`, Anzeige in Zeile 4, Temperatur vom BMP180 |
| `tests/host/test_hcsr04.c` | 10 cm / 50 cm / 1 m, 2 cm / 4 m, 0 °C / 30 °C |

### Datenfluss

```mermaid
flowchart LR
    T2[TIM2 PWM<br/>10 µs / 60 ms] --> TRIG[Trig PA15]
    ECHO[Echo PC6] --> T3[TIM3 PWM-Input]
    T3 -- CC2-IRQ --> N[xTaskNotifyFromISR]
    N --> TASK[Hcsr04Task]
    B[BMP180-Task] -- airTemp_0p1 --> TASK
    TASK -- "d: 91.0 cm" --> LCD[LCD Zeile 4]
```

- **Trigger läuft dauerhaft** mit 60 ms Periode, ohne CPU-Last.
- **Capture-Interrupt** schickt die Pulsdauer per Task-Notification (overwrite = immer der neueste
  Wert).
- **Task** wartet höchstens 200 ms, verwirft die erste (evtl. angeschnittene) Messung, prüft
  116…23 300 µs und rechnet in mm.
- **Anzeige:** `d: 42.7 cm`; Fehler als `d: no echo` bzw. `d: out of range`.
- **Priorität:** TIM3-IRQ = 5 (≥ `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`), damit
  `xTaskNotifyFromISR` erlaubt ist.

### Umrechnung

```c
/* c4 = c * 10000, Temperatur in 0.1 °C */
int64_t c4 = 3313000 + 606 * (int64_t)airTemp_0p1;
uint32_t mm = (uint32_t)(((int64_t)echo_us * c4 + 10000000) / 20000000);
```

Bei 20,0 °C und 5 824 µs ergibt das exakt 1 000 mm.

---

## 6. Verdrahtung

| HC-SR04 | Anschluss |
|---|---|
| VCC | 5 V (P2 Pin 3/4) |
| GND | GND (gemeinsame Masse mit STM32, Shifter, LCD) |
| Trig | PA15 (P2 Pin 40), direkt – 3,3 V High genügt |
| Echo | PC6 (P2 Pin 47), **nicht direkt**: 5-V-Ausgang |

Für das Echo: Level-Shifter-Kanal 3 (`HV3` = Echo, `LV3` = PC6) oder ein Spannungsteiler
1 kΩ / 2 kΩ auf 3,3 V. PC6 ist ein Timer-Eingang ohne internen Pull-up.

**PA15 ist nach dem Reset JTDI.** Mit Debug „Serial Wire“ (nur SWD) ist der Pin frei; die
`.ioc`-Konfiguration nutzt SWD, deshalb funktioniert der Trigger.

---

## 7. Verifikation

### Host-Tests

`tests/host/test_hcsr04.c` prüft:

| Echo | Temperatur | Erwartung |
|---|---|---|
| 582 µs | 20,0 °C | 100 mm |
| 2 912 µs | 20,0 °C | 500 mm |
| 5 824 µs | 20,0 °C | 1 000 mm |
| 5 824 µs | 0,0 °C | 965 mm |
| 5 824 µs | 30,0 °C | 1 018 mm |
| 116 µs | 20,0 °C | 20 mm (Minimum) |
| 23 295 µs | 20,0 °C | 4 000 mm (Maximum) |

### Auf dem Board

- TIM2: `PSC = 15`, `ARR = 59 999`, `CCR1 = 10`, `CEN = 1`.
- TIM3: `SMCR = 0x54` (Reset, TI1FP1), `CCMR1 = 0x201` (CH1 direct, CH2 indirect),
  `CCER = 0x31` (CH1 steigend, CH2 fallend), `DIER = 0x04` (CC2-Interrupt).
- `CCR2 = 5 268 µs` bei `23,1 °C` → **91,0 cm** auf dem LCD.
- Foto `docs/3-12-26-lecture-demo.jpg`: **10,9 cm** mit der Hand vor dem Sensor.
- Sensor abgezogen → `d: no echo`; außerhalb des Bereichs → `d: out of range`; kein Hänger.

---

## 8. Stolpersteine und Learnings

1. **Echo ist 5 V.** Nie direkt auf PC6, sondern über den Shifter oder einen Teiler. Der Trigger
   darf dagegen direkt mit 3,3 V angesteuert werden.
2. **Nicht denselben Timer für Trigger und Echo.** Der PWM-Input belegt beide Kanäle; der Trigger
   braucht einen zweiten Timer.
3. **Prescaler aus dem echten Takt berechnen.** Die Vorlesung nimmt 100 MHz, unser Board 16 MHz –
   sonst sind alle Abstände um Faktor 6,25 falsch.
4. **Slave Reset Mode nicht vergessen.** Ohne TI1FP1-Reset zählt der Timer durch und die Werte
   springen.
5. **Kanal 2 auf fallende Flanke.** Sonst steht in CCR2 die Periode statt der Pulsdauer.
6. **Erste Messung verwerfen.** Startet der Trigger mitten in einem Echo, ist der erste Puls
   angeschnitten.
7. **Timeout statt Endlosschleife.** Ohne Echo nach 200 ms ein Fehler; der Rest des Systems läuft
   weiter.
8. **60-ms-Periode einhalten.** Sonst überlagern sich Trigger und Echo der vorigen Messung.

---

## 9. Demo-Ablauf (ca. 2 Minuten)

1. LCD Zeile 4 zeigt den Abstand; Hand vor den Sensor → Wert fällt (z. B. 10,9 cm).
2. Hand entfernen → Wert steigt wieder.
3. Sensor abziehen → nach 200 ms `d: no echo`; wieder anstecken → Werte kommen zurück.
4. Auf die Temperaturkorrektur hinweisen: Zeile 3 kommt vom BMP180, Zeile 4 nutzt sie für die
   Schallgeschwindigkeit.
5. Optional: mit dem Maßband 10 cm / 50 cm / 1 m vergleichen.

---

## 10. Mögliche Fragen

| Frage | Kurzantwort |
|---|---|
| Warum Timer statt GPIO-Polling? | Die Flanken werden von Hardware festgehalten; Taskwechsel und Interrupt-Latenz verfälschen die Messung nicht. |
| Warum zwei Timer? | PWM-Input belegt CH1 und CH2; der Trigger braucht einen eigenen Timer. |
| Warum PSC 15? | 16 MHz APB1-Timer-Takt / 16 = 1 MHz → 1 µs pro Tick. |
| Warum 60 ms? | Herstellervorgabe; sonst überlagern sich die Echos. |
| Was passiert ohne Objekt? | Viele Module liefern ca. 38 ms; der Bereichsfilter meldet „out of range“, der Timeout greift. |
| Warum Task-Notification statt Semaphor? | Ein Wert (Pulsdauer) passt direkt in die Notification; kein zusätzliches globales Variable nötig. |
| Warum `eSetValueWithOverwrite`? | Ist der Task einmal langsamer, zählt die neueste Messung, nicht eine alte. |
| Warum erst die erste Messung verwerfen? | Der Trigger läuft frei; die erste Flanke kann mitten im Puls liegen. |
| Warum Echo über Shifter? | Der Sensor liefert 5 V, der STM32-Eingang soll 3,3 V sehen. |

---

## 11. Folienvorschlag

1. **Titel:** HC-SR04 – Abstand messen mit Timer-Hardware (Foto der Gesamtanlage).
2. **Prinzip:** Burst, Echo-Puls, \(s = c \cdot t / 2\), Zahlen 2 cm…4 m.
3. **Problem:** Warteschleife blockiert, kein Timeout, Taskwechsel verfälscht.
4. **Lösung:** TIM2-Trigger-PWM + TIM3-PWM-Input, CC2-IRQ → Task-Notification.
5. **Umsetzung:** Task, Bereichsprüfung, Temperatur vom BMP180, LCD-Zeile.
6. **Verifikation:** Host-Tests, CCR2 = 5 268 µs → 91,0 cm, Fehlerpfade.
7. **Learnings:** 5 V Echo, zwei Timer, PSC aus echtem Takt, Timeout.

**Quellen:** Handouts im Ordner, STM32F411-Referenzhandbuch (PWM-Input-Modus), FreeRTOS-
Dokumentation zu Task-Notifications, HC-SR04-Datenblatt.
