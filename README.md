# Line Follower v2 · God of Cheese

![ESP32-S3](https://img.shields.io/badge/MCU-ESP32--S3--N16R8-blue)
![Arduino IDE](https://img.shields.io/badge/Firmware-Arduino%20IDE-00979D)
![KiCad 10](https://img.shields.io/badge/Hardware-KiCad%2010.0-orange)
![Battery 2S](https://img.shields.io/badge/Battery-2S%20Li--Po-green)

Robot complet **Line Follower v2 ("God of Cheese")** — firmware avansat pentru **ESP32-S3** în Arduino IDE, control wireless de pe telefon, proiect hardware **KiCad 10**, modele mecanice 3D și documentație completă pentru dezvoltare ulterioară.

| Vedere de sus | Vedere laterală | Test pe podea |
| :---: | :---: | :---: |
| ![Vedere de sus](media/robot_top_view.jpeg) | ![Vedere laterală](media/robot_side_view.jpeg) | ![Test pe podea](media/robot_test_floor.png) |

---

## Firmware (Evidențiat) — [`God_of_Cheese_LFR/`](God_of_Cheese_LFR/)

Codul principal se află în [**`God_of_Cheese_LFR/God_of_Cheese_LFR.ino`**](God_of_Cheese_LFR/God_of_Cheese_LFR.ino) împreună cu interfața web [**`God_of_Cheese_LFR/web_ui.h`**](God_of_Cheese_LFR/web_ui.h) (fără biblioteci externe necesare; testat și compilat cu `arduino-cli` + `esp32 4.0.0`).

### Ce include firmware-ul
- **Arhitectură Dual-Core FreeRTOS**:
  - **Core 1**: buclă deterministă de mare viteză (`500+ Hz`) pentru citire paralelă pe registre GPIO a celor 16 senzori `QTR-MD-16RC`, calcul PID anticipativ și control PWM `20 kHz` (Slow-Decay) pe `DRV8833`.
  - **Core 0**: Wi-Fi SoftAP + Portal Captiv + Dashboard Web mobil + buton fizic `BOOT`.
- **Control complet de pe telefon**:
  - Conectare la Wi-Fi **`GodOfCheese-LFR`** (parola: **`cheese1234`**) → **`http://192.168.4.1`**.
  - **START / STOP**, **Calibrare Auto (Sweep 2.4s)** / **Manuală (4s)**, grafic live cu cei 16 senzori și eroarea liniei.
  - **Limitare & compensare tensiune motoare (`3.0V – 8.4V`)** față de bateria 2S citită pe `GPIO4`.
  - **Reglaj live**: Viteză maximă, Viteză minimă în curbe, `Kp`, `Ki`, `Kd`, `Kff` (anticipare neliniară), `Curvature Brake`, inversare motoare, polaritate linie și salvare permanentă în Flash (`NVS / Preferences`).
  - **Mod Auto-Learn PID** (oprit implicit, activabil din telefon — tuner adaptiv online pe cost).
  - **Wi-Fi ON/OFF** din telefon sau prin apăsare lungă (`>= 1.5s`) pe butonul `BOOT` (`GPIO0`) pentru mod cursă & economie de baterie.
- **PID Anticipativ, Curbe 90° & Siguranță**:
  - Frânare predictivă la intrarea în curbă, detector de viraje strânse `>= 90°`, traversare inteligentă a intersecțiilor/liniilor de start.
  - Recuperare la pierderea liniei în 2 etape (`LOST_SEARCH` → `LOST_BACKTRACK` din buffer-ul de mișcare) + **oprire automată de siguranță** dacă iese de pe pistă, este ridicat în aer sau bateria 2S scade sub `6.40V`.

### Setări recomandate în Arduino IDE
- **Board**: `ESP32S3 Dev Module`
- **USB CDC On Boot**: `Enabled`
- **Flash Size**: `16MB (128Mb)`
- **PSRAM**: `OPI PSRAM`
- **CPU Frequency**: `240MHz (WiFi)`

### Constante implicite optimizate prin simulare cinematică
`targetV = 6.0V` | `maxSpd = 75%` | `cornerSpd = 38%` | `Kp = 1.05` | `Ki = 0.05` | `Kd = 0.042` | `Kff = 0.30` | `curvGain = 0.85`

---

## Documentație & Fișiere Ajutătoare pentru Intervenții Ulterioare

Toate ghidurile detaliate pentru modificări viitoare de cod, pinout și tuning se află în folderul [`notes/`](notes/):
- [`notes/01_conexiuni_si_specificatii.txt`](notes/01_conexiuni_si_specificatii.txt) — Pinout complet `YD-ESP32-S3`, conector `J3` (`QTR-MD-16RC`), driver `DRV8833`, divizor baterie `2S` și funcționarea fiecărei piese.
- [`notes/02_ghid_interventii_cod.txt`](notes/02_ghid_interventii_cod.txt) — Harta codului, sincronizarea Dual-Core, pini liberi/interziși și rețete rapide pentru extinderea firmware-ului.
- [`notes/03_tuning_si_diagnostic.txt`](notes/03_tuning_si_diagnostic.txt) — Procedură de testare, reglaj PID pe pistă, utilizarea `Auto-Learn` și tabel de diagnostic.
- [`datasheets/`](datasheets/) — Datasheet-urile oficiale PDF (`esp32-s3_datasheet_en.pdf`, `drv8833.pdf`).

---

## Structura completă a repository-ului

| Cale | Conținut |
| --- | --- |
| [`God_of_Cheese_LFR/`](God_of_Cheese_LFR/) | **Firmware Arduino IDE** (`.ino` + `web_ui.h`) |
| [`notes/`](notes/) | **Fișiere `.txt` ajutătoare** (conexiuni, ghid intervenții cod, tuning & diagnostic) |
| [`datasheets/`](datasheets/) | Datasheet-uri PDF ale componentelor principale |
| [`media/`](media/) | Fotografii reale ale robotului asamblat |
| [`3dmodels/`](3dmodels/) | Modele mecanice 3D (`.step`, `.stp`, `.stl`) + [`custom_prints/`](3dmodels/custom_prints/) (suport teflon & roți `.3mf`) |
| `God_of_cheeseLFR.kicad_*` | Proiectul **KiCad 10.0** (schemă electrică & PCB) |
| `*.pretty/`, `symbols/` | Amprente și simboluri KiCad personalizate |
| [`docs/`](docs/) | Exporturi PCB SVG (`pcb-front.svg`, `pcb-back.svg`), schemă PDF/PNG și rapoarte ERC/DRC |
| [`Gerber/`](Gerber/), [`production/`](production/) | Fișiere de fabricație PCB (Gerber, BOM, positions, netlist) |

---

## Hardware — Schemă & PCB

| Față PCB | Spate PCB (în oglindă) |
| :---: | :---: |
| ![PCB Front](docs/pcb-front.svg) | ![PCB Back](docs/pcb-back.svg) |

[Vezi schema electrică PDF](docs/schematic.pdf) · [Vezi schema PNG](docs/schematic.png)
