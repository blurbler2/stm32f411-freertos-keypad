# BMP180 – Vortragsnotizen

**Vorlesung:** 30.11.2026, Fortgeschrittener Microcontrollerkurs (5. Semester)
**Demo:** 03.12.2026
**Handout:** `BMP180 - Hardware & Umrechnung der Rohdaten (Handout).docx`
**Folien-PDF:** `BMP180 - vom Rohwert zum Messwert & Treiber für FreeRTOS.pdf`

Diese Notizen sind als Sprechgrundlage gedacht: oben die Kernaussagen für die Folie, darunter die
Details, die auf Nachfrage kommen.

Ergänzende Notizen: [HC-SR04](../hc-sr04/presentation-notes.md)

---

## 1. Worum ging es in der Vorlesung?

Zwei Sensortypen, zwei unterschiedliche Aufgaben für die Software:

| Sensor | Schnittstelle | Aufgabe der Software |
|---|---|---|
| BMP180 | I2C (`0x77`) | Rohwerte + 11 Kalibrierkonstanten → °C und hPa, rein ganzzahlig |
| HC-SR04 | 2 GPIO/Timer-Pins | Trigger erzeugen, Echo-Puls messen → Abstand |

Die gemeinsamen RTOS-Themen: **Bus-Mutex**, **endliche Timeouts**, **keine Warteschleifen**,
**Hardware erledigt das Timing**, **Tasks schlafen und werden vom Interrupt geweckt**.

**Kernaussage für die Folie:**
> Der Sensor liefert nur Rohdaten. Kalibrierung, Kompensation und Plausibilitätsprüfung sind
> Software-Aufgaben – und ein geteilter Bus braucht einen Mutex, keinen zweiten Treiber.

---

## 2. Der BMP180 in 60 Sekunden

| Eigenschaft | Wert |
|---|---|
| Messbereich | 300 … 1100 hPa (ca. +9000 m … −500 m) |
| Auflösung | 0,01 hPa / 0,1 °C (herstellerabhängig) |
| Versorgung | 1,8 … 3,6 V am Chip; GY-68-Module haben meist einen 3,3-V-Regler |
| Adresse | `0x77` (7 Bit), HAL: `0xEE` |
| Chip-ID | Register `0xD0` liefert `0x55` |
| Messung | erst Temperatur, dann Druck; Druck braucht das Temperatur-Zwischenergebnis B5 |
| Rechenart | 32-Bit-Integer, kein `float` |

### Messprinzip

1. Eine Siliziummembran wird vom Luftdruck gebogen.
2. Piezowiderstände auf der Membran ändern ihren Widerstand.
3. Eine Wheatstone-Brücke liefert eine kleine Spannung, die auch von der Temperatur abhängt.
4. Der ADC liefert abwechselnd **UT** (Temperatur-Rohwert) oder **UP** (Druck-Rohwert).
5. Die 11 Kalibrierkonstanten (AC1…AC6, B1, B2, MB, MC, MD) stehen im EEPROM ab `0xAA`.

**Wichtig:** Der Sensor rechnet nichts. Er liefert UT, UP und Kalibrierdaten; die Umrechnung
passiert im STM32.

---

## 3. Der Rechenweg (das Herzstück)

### Temperatur

```c
X1 = ((UT - AC6) * AC5) >> 15;
X2 = (MC << 11) / (X1 + MD);
B5 = X1 + X2;                 /* Temperatur in 1/160 °C, wird für den Druck gebraucht */
T  = (B5 + 8) >> 4;           /* 0,1 °C: 150 = 15,0 °C */
```

### Druck

```c
B6 = B5 - 4000;                                  /* Abweichung von 25 °C */
X1 = (B2 * ((B6 * B6) >> 12)) >> 11;
X2 = (AC2 * B6) >> 11;
B3 = ((((AC1 * 4) + X1 + X2) << oss) + 2) / 4;   /* Offset */

X1 = (AC3 * B6) >> 13;
X2 = (B1 * ((B6 * B6) >> 12)) >> 16;
B4 = (AC4 * (((X1 + X2 + 2) >> 2) + 32768)) >> 15;  /* Empfindlichkeit */

B7 = ((uint32_t)UP - B3) * (50000 >> oss);
p  = (B7 < 0x80000000UL) ? (B7 * 2) / B4 : (B7 / B4) * 2;  /* Pa */
```

Danach die Linearisierung mit den festen Konstanten 3038, −7357 und 3791.

**Datentypen sind Teil der Formel:**
- AC4, AC5, AC6 sind `uint16_t`; alle anderen Kalibrierwerte `int16_t`.
- B4 und B7 sind `uint32_t`, der Rest `int32_t`.
- Ein falscher Typ ergibt plausible, aber falsche Werte.

### Testfall aus dem Datenblatt

| Eingabe | Wert |
|---|---|
| AC1…AC6 | 408, −72, −14383, 32741, 32757, 23153 |
| B1, B2, MB, MC, MD | 6190, 4, −32768, −8711, 2868 |
| UT, UP, oss | 27898, 23843, 0 |

Ergebnis: **T = 150 (15,0 °C)**, **p = 69964 Pa (699,64 hPa)** ±1.
Unser Host-Test prüft genau das: `tests/host/test_bmp180.c`.

---

## 4. So ist es im Projekt umgesetzt

| Datei | Aufgabe |
|---|---|
| `Core/Inc/bmp180.h`, `Core/Src/bmp180.c` | Registerzugriff, Chip-ID, Kalibrierdaten, Messablauf |
| `Core/Inc/bmp180_math.h`, `Core/Src/bmp180_math.c` | reine Kompensation, ohne HAL/RTOS → host-testbar |
| `Core/Src/app.c` | `Bmp180Task`, Anzeige, Weitergabe der Temperatur an den HC-SR04 |
| `tests/host/test_bmp180.c` | Datenblatt-Testfall |

### Ablauf

```mermaid
flowchart LR
    T[Bmp180Task<br/>1× pro Sekunde] -- Mutex --> B[I2C1]
    B --> S[BMP180<br/>0x77]
    T --> L[LCD Zeile 3<br/>T:23.1C p:1013.0hPa]
    T -- airTemp_0p1 --> H[Hcsr04Task<br/>Schallgeschwindigkeit]
```

- **Init im Task**, nicht in `main()`: `bmp180_init()` liest `0xD0` und die 22 Kalibrierbytes.
- **Mutex nur um den Transfer:** nehmen → `HAL_I2C_Mem_Read/Write` → sofort freigeben.
  Während der 4,5…25,5 ms Wandlung gehört der Bus dem LCD.
- **`vTaskDelay(pdMS_TO_TICKS(ms) + 1)`**: `vTaskDelay(n)` wartet nur n−1…n Ticks; bei 1 kHz
  wären 5 ms sonst zu kurz für die 4,5 ms Temperaturwandlung.
- **Endliche Timeouts:** 50 ms für den Mutex, 10 ms für den HAL-Transfer.
- **Kein Hänger:** fehlt der Sensor, zeigt Zeile 3 `BMP180: not found`, Retry alle 2 s.
- **`oss = 1`** (Standard): Befehl `0x74`, 2× interne Mittelung, ca. 7,5 ms Wartezeit.

### Anzeige

Dritte LCD-Zeile: `T:23.1C p:1013.0hPa` (eine Zeile, 20 Spalten).
Die Temperatur wird zusätzlich als `airTemp_0p1` für den HC-SR04 gespeichert.

---

## 5. Stolpersteine und Learnings

1. **5 V vs. 3,3 V ist der Klassiker.**
   Das LCD-Backpack zieht SDA/SCL über seine Pull-ups auf 5 V; der BMP180 verträgt nur 3,6 V.
   Deshalb hängt das LCD auf der 5-V-Seite des Shifter, STM32 und BMP180 auf der 3,3-V-Seite.
   Ohne Shifter funktioniert das LCD direkt (PB7/PB8 sind 5-V-tolerant), aber dann darf der
   BMP180 nicht an denselben Bus.
2. **Mutex nicht über die Wandlung halten.**
   Sonst blockiert der Sensor 13 ms lang das Display. Der Bus-Mutex schützt den Bus, nicht den
   Sensor.
3. **Kalibrierdaten validieren.**
   `0x0000` oder `0xFFFF` in einer Konstanten bedeutet: Übertragung gestört oder Sensor defekt.
4. **Integer-Typen ernst nehmen.**
   AC4/AC5/AC6 unsigned, B4/B7 unsigned – sonst kippt das Vorzeichen.
5. **Fehler sichtbar machen statt hängen.**
   Timeouts, Retry, Anzeige `BMP180: not found`; der Rest des Systems läuft weiter.

---

## 6. Demo-Ablauf (ca. 2 Minuten)

1. LCD zeigt `T:…C p:…hPa`; kurz auf die Werte eingehen (Zimmertemperatur, ca. 970–1010 hPa in
   Wien; 1013 hPa ist ein Hochdrucktag).
2. BMP180 abziehen → nach spätestens 2 s `BMP180: not found`.
3. Wieder anstecken → Werte kommen ohne Reset zurück (Retry-Schleife).
4. Auf die gemeinsame Busnutzung hinweisen: Das LCD läuft während der Messung weiter.

Messwerte aus dem Debugger (SWD): `T = 23,1 °C`, `p = 1013,0 hPa`.

---

## 7. Mögliche Fragen

| Frage | Kurzantwort |
|---|---|
| Warum kein `float`? | Die Datenblattformeln sind für 32-Bit-Integer ausgelegt; das ist schnell, deterministisch und braucht keinen FPU-Kontext. |
| Warum oss = 1? | Kompromiss aus Rauschen und Messzeit; 2× Mittelung, ca. 7,5 ms. |
| Warum erst Temperatur? | Die Druckformel braucht B5 aus der Temperaturmessung. |
| Warum ein eigener Mutex? | Nur der Mutex hat Priority Inheritance; ein binäres Semaphor hätte Prioritätsinversion. |
| Was passiert ohne Sensor? | Timeout/Fehler, Anzeige `BMP180: not found`, Retry alle 2 s — kein Hänger. |
| Warum ist der Druck nicht der Wetterbericht? | Der Wetterbericht ist auf Meeresniveau umgerechnet; der Sensor misst den Stationsdruck (Wien ca. 200 m → ca. 24 hPa weniger). |

---

## 8. Folienvorschlag

1. **Titel:** BMP180 – vom Rohwert zum Messwert (Foto der Gesamtanlage).
2. **Sensor:** Messprinzip, 11 Kalibrierkonstanten, UT/UP.
3. **Rechnung:** Temperatur- und Druckformel, Datentypen, Testfall 150 / 69964.
4. **RTOS:** Task, Bus-Mutex pro Transfer, `vTaskDelay` + 1 Tick, Retry.
5. **Ergebnis:** LCD-Zeile, Messwerte, kurze Demo.
6. **Learnings:** 3,3/5 V, Mutex-Scope, Integer-Typen, Fehlerpfade.

**Quellen:** Handouts im Ordner, Bosch BMP180-Datenblatt, FreeRTOS-Dokumentation zu
Task-Notifications.
