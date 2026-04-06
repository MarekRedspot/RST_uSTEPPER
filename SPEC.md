# Teensy 4.1 — Stepper Motor Ethernet Controller

## Cel projektu

Firmware dla Teensy 4.1 sterujący silnikiem krokowym przez driver step/dir. Pozycje zadawane są po Ethernet (TCP). Konfiguracja odbywa się przez panel webowy serwowany z Teensy.

---

## Hardware

| Element | Opis |
|---|---|
| MCU | Teensy 4.1 z wlutowanym Ethernet kit |
| Driver | Dowolny driver step/dir (np. DRV8825, TMC2209, DM542) |
| Silnik | Silnik krokowy NEMA17 / NEMA23 |
| Krańcówka | Opcjonalny switch do homingu (NO lub NC, konfigurowalne) |

### Domyślne piny

- STEP: pin 2
- DIR: pin 3  
- ENABLE: pin 4 (opcjonalny, -1 = nieużywany)
- LIMIT SWITCH: pin 5 (opcjonalny, -1 = brak)

Wszystkie piny konfigurowalne z panelu www i zapisywane w EEPROM.

---

## Architektura

```
[ Klient TCP ]  ──port 5000──►  ┌──────────────────────┐
                                 │     Teensy 4.1        │
[ Przeglądarka ] ──port 80───►  │                       │──STEP──► Driver ──► Silnik
                                 │  NativeEthernet       │──DIR───►
                                 │  Motion planner       │──ENA───►
                                 │  EEPROM config        │◄─LIMIT──
                                 └──────────────────────┘
```

Firmware działa w jednym loop() bez RTOS. Priorytet:
1. Generowanie kroków (najwyższy — IntervalTimer lub tight loop)
2. Obsługa TCP
3. Obsługa HTTP

---

## Biblioteki (PlatformIO lub Arduino IDE z Teensyduino)

- **NativeEthernet** — wbudowana w Teensyduino, Ethernet dla Teensy 4.1
- **EEPROM** — wbudowana, zapis ustawień
- **IntervalTimer** — wbudowana, timer sprzętowy do generowania kroków

NIE używaj AccelStepper — napisz własny motion planner (trapezoidalny profil prędkości), bo AccelStepper ma za małą wydajność dla Teensy 4.1 i nie obsługuje dobrze async.

---

## Generowanie kroków — Trapezoidalny profil prędkości

Ruch odbywa się w 3 fazach:
1. **Przyspieszanie** — od `start_speed` do `max_speed` z zadanym `acceleration`
2. **Stała prędkość** — `max_speed`
3. **Hamowanie** — od `max_speed` do zera z tym samym `acceleration`

Jeśli odcinek jest za krótki na osiągnięcie max_speed, profil jest trójkątny (przyspieszanie → hamowanie, bez fazy stałej).

### Implementacja

Użyj **IntervalTimer** Teensy do wywoływania ISR generującego impulsy STEP. W ISR:
- Oblicz aktualną fazę (accel / cruise / decel) na podstawie `stepsDone` vs `totalSteps`
- Oblicz bieżący `stepInterval` (czas między krokami w µs)
- Ustaw timer na nowy interval: `stepTimer.update(newInterval)`
- Wygeneruj impuls STEP (HIGH, krótki delay, LOW) — min 2µs pulse width

Parametry ruchu przeliczane ze skali mm na kroki przez `stepsPerMm`.

### Ważne

- Pulse width STEP: minimum 2µs HIGH (bezpieczne dla większości driverów)
- DIR setup time: minimum 5µs przed pierwszym STEP po zmianie kierunku
- ENABLE: active LOW (standard), ustaw LOW przed ruchem, opcjonalnie HIGH po zatrzymaniu (konfigurowalne)

---

## Protokół TCP — port 5000

Tekstowy, linia po linii (`\n` jako terminator). Klient łączy się, wysyła komendę, czeka na odpowiedź.

### Komendy (klient → Teensy)

| Komenda | Opis | Przykład |
|---|---|---|
| `G <mm>` | Ruch relatywny o zadaną ilość mm | `G 2.5` `G -10.0` |
| `GA <mm>` | Ruch absolutny do pozycji w mm | `GA 0` `GA 125.75` |
| `S` | Stop natychmiastowy (decel do zera) | `S` |
| `!` | Emergency stop (natychmiastowe zatrzymanie bez decel) | `!` |
| `?` | Zapytanie o pozycję i status | `?` |
| `ZERO` | Ustaw bieżącą pozycję jako 0.0000 mm | `ZERO` |
| `H` | Homing — jedź do krańcówki, ustaw zero | `H` |

### Odpowiedzi (Teensy → klient)

| Odpowiedź | Kiedy | Znaczenie |
|---|---|---|
| `OK <pos_mm>` | Po zakończeniu ruchu G/GA/H | Ruch zakończony, aktualna pozycja |
| `POS <pos_mm> <status>` | Na `?` | Pozycja + status (IDLE/MOVING) |
| `STOPPED <pos_mm>` | Na `S` lub `!` | Zatrzymano, pozycja po zatrzymaniu |
| `ZEROED` | Na `ZERO` | Pozycja wyzerowana |
| `ERR BUSY` | Gdy komenda ruchu w trakcie innego ruchu | Silnik już jedzie |
| `ERR NO_LIMIT_SWITCH` | Na `H` gdy brak krańcówki | Homing niemożliwy |
| `ERR UNKNOWN_CMD` | Nieznana komenda | — |

### Zachowanie

- Komendy `G` i `GA` są **blokujące** — Teensy odpowiada `OK <pos>` dopiero po zakończeniu ruchu. Klient wie kiedy silnik dojechał.
- Komendy `?`, `S`, `!` odpowiadają natychmiast.
- Pozycje w odpowiedziach zawsze z 4 miejscami po przecinku (np. `OK 12.5000`).
- Jednocześnie obsługiwany jest tylko jeden klient TCP (nowe połączenie rozłącza stare).

### Przykładowa sesja

```
CLIENT: G 10.0
  (Teensy wykonuje ruch +10mm...)
TEENSY: OK 10.0000

CLIENT: ?
TEENSY: POS 10.0000 IDLE

CLIENT: G -5.0
  (ruch -5mm...)
TEENSY: OK 5.0000

CLIENT: GA 0
  (ruch do pozycji absolutnej 0...)
TEENSY: OK 0.0000

CLIENT: ZERO
TEENSY: ZEROED
```

---

## Panel webowy — port 80

Teensy serwuje stronę HTML na porcie 80. Cały HTML/CSS/JS w jednym pliku, osadzony w PROGMEM firmware'u.

### Sekcje panelu

#### 1. Status (na żywo)
- Aktualna pozycja [mm] — odświeżana co 500ms przez fetch/AJAX do `/api/status`
- Status: IDLE / MOVING
- Aktualny adres IP

#### 2. Sterowanie ręczne
- Input + przycisk "Jedź relatywnie" → wysyła POST do `/api/move` z `{"relative": 2.5}`
- Input + przycisk "Jedź absolutnie" → POST `/api/move` z `{"absolute": 10.0}`
- Przycisk "STOP"  → POST `/api/stop`
- Przycisk "Ustaw zero" → POST `/api/zero`
- Przycisk "Home" → POST `/api/home`

#### 3. Ustawienia ruchu
- Steps per mm (float, np. 800)
- Max speed [mm/s] (float, np. 50.0)
- Acceleration [mm/s²] (float, np. 200.0)
- Homing speed [mm/s] (float, np. 5.0)
- Invert direction (checkbox)

#### 4. Ustawienia pinów
- STEP pin (int)
- DIR pin (int)
- ENABLE pin (int, -1 = brak)
- Limit switch pin (int, -1 = brak)
- Limit switch type (NO / NC)

#### 5. Ustawienia sieci
- IP address
- Gateway
- Subnet mask
- MAC address

Przycisk "Zapisz" → POST `/api/settings` z JSON-em ustawień. Teensy waliduje, zapisuje do EEPROM, odpowiada `{"ok": true}`. Nowe ustawienia pinów i motion działają natychmiast (bez restartu, poza zmianą IP — ta wymaga restartu).

### REST API (dla panelu)

| Endpoint | Metoda | Opis |
|---|---|---|
| `/` | GET | Zwraca stronę HTML panelu |
| `/api/status` | GET | `{"pos": 12.5, "status": "IDLE", "speed": 0}` |
| `/api/settings` | GET | Zwraca bieżące ustawienia jako JSON |
| `/api/settings` | POST | Przyjmuje JSON z nowymi ustawieniami, zapisuje EEPROM |
| `/api/move` | POST | `{"relative": 2.5}` lub `{"absolute": 10.0}` |
| `/api/stop` | POST | Stop |
| `/api/zero` | POST | Zeruj pozycję |
| `/api/home` | POST | Homing |

Odpowiedzi API zawsze w JSON. Kody HTTP: 200 OK, 400 bad request, 409 busy (ruch w trakcie).

### Styl panelu

- Dark theme, industrialny/utilitarny — to panel CNC, nie landing page
- Monospace font dla wartości numerycznych
- Duże, czytelne wyświetlanie pozycji
- Kolorowe statusy: zielony = IDLE, pomarańczowy = MOVING, czerwony = ERROR
- Responsywny — działa na telefonie (szybki podgląd z hali)
- Cały HTML/CSS/JS w jednym stringu < 32 KB (limit PROGMEM jest duży na Teensy 4.1, ale trzymajmy się rozsądnego rozmiaru)

---

## EEPROM — struktura ustawień

```c
struct Settings {
  uint32_t magic;            // 0xDEADBEEF = dane ważne
  float    stepsPerMm;       // np. 800.0
  float    maxSpeedMmS;      // np. 50.0
  float    accelerationMmS2; // np. 200.0
  float    homingSpeedMmS;   // np. 5.0
  uint8_t  stepPin;
  uint8_t  dirPin;
  int8_t   enablePin;        // -1 = nieużywany
  int8_t   limitSwitchPin;   // -1 = brak
  bool     limitSwitchNC;    // true = normally closed
  bool     invertDir;
  uint8_t  ip[4];
  uint8_t  gateway[4];
  uint8_t  subnet[4];
  uint8_t  mac[6];
};
```

Przy pierwszym uruchomieniu (magic ≠ 0xDEADBEEF) ładowane są wartości domyślne:
- stepsPerMm: 800
- maxSpeedMmS: 50.0
- accelerationMmS2: 200.0
- homingSpeedMmS: 5.0
- stepPin: 2, dirPin: 3, enablePin: 4
- limitSwitchPin: -1 (brak)
- invertDir: false
- IP: 192.168.1.100
- Gateway: 192.168.1.1
- Subnet: 255.255.255.0
- MAC: DE:AD:BE:EF:FE:ED

---

## Struktura plików projektu

```
stepper_controller/
├── platformio.ini            # Konfiguracja PlatformIO
├── src/
│   ├── main.cpp              # Entry point, setup/loop
│   ├── config.h              # Struct Settings, domyślne wartości, EEPROM read/write
│   ├── config.cpp
│   ├── motion.h              # Motion planner (trapezoidalny profil, ISR, start/stop)
│   ├── motion.cpp
│   ├── tcp_server.h          # TCP command handler (port 5000)
│   ├── tcp_server.cpp
│   ├── http_server.h         # HTTP server + REST API (port 80)
│   ├── http_server.cpp
│   ├── web_panel.h           # HTML panelu jako PROGMEM string
│   └── homing.h / homing.cpp # Logika homing (opcjonalna)
└── README.md
```

Preferowany build system: **PlatformIO** z `platform = teensy`, `board = teensy41`.

---

## Homing (opcjonalny)

Jeśli `limitSwitchPin != -1`:
1. Jedź w kierunku ujemnym z `homingSpeedMmS`
2. Gdy krańcówka aktywna → zatrzymaj
3. Cofnij 2mm (wolno)
4. Jedź ponownie do krańcówki (bardzo wolno, 1/4 homing speed)
5. Zatrzymaj, ustaw pozycję = 0
6. Zwróć `OK 0.0000`

Jeśli krańcówka nie zostanie trafiona w ciągu 300mm ruchu → `ERR HOMING_FAIL`.

---

## Priorytet wykonania w loop()

```
loop() {
  // 1. Motion update NIE jest w loop — jest w IntervalTimer ISR
  // 2. Sprawdź czy ruch się zakończył → wyślij OK do klienta TCP
  checkMotionComplete();
  // 3. Obsłuż przychodzące komendy TCP
  handleTcp();
  // 4. Obsłuż HTTP requesty
  handleHttp();
}
```

ISR (IntervalTimer) zajmuje się TYLKO:
- Toggle pinu STEP
- Inkrementacja/dekrementacja pozycji
- Obliczanie nowego intervalu (accel/decel)
- Ustawienie flagi `movementDone` gdy koniec

loop() reaguje na flagę i robi resztę (sieć, odpowiedzi).

---

## Bezpieczeństwo i edge case'y

- Komenda ruchu gdy silnik jedzie → `ERR BUSY` (nie kolejkuj)
- Emergency stop `!` → natychmiastowe zatrzymanie ISR (bez decel). Pozycja może być niedokładna.
- Soft stop `S` → deceleration do zera, pozycja dokładna
- Zmiana ustawień motion (speed, accel) w trakcie ruchu → zastosuj dopiero przy następnym ruchu
- Zmiana pinów → zastosuj natychmiast (ale nie w trakcie ruchu — zablokuj jeśli MOVING)
- Strata połączenia TCP w trakcie ruchu → ruch kontynuuje do końca (nie zatrzymuj)
- EEPROM write failure → log na Serial, odpowiedź `{"ok": false, "error": "eeprom_write_failed"}`

---

## Testowanie

Na Serial (USB) loguj:
- Każdą odebraną komendę TCP
- Start/stop ruchu z parametrami
- Zmianę ustawień
- Błędy

To pozwala debugować bez klienta TCP — wystarczy Serial Monitor.
