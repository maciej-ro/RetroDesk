# RetroDesk

Mały pulpit w stylu retro dla płytek ESP32 z ekranem AMOLED: okna, menu Start, pasek zadań, motywy i aplikacje, obsługiwany myszką Bluetooth (albo palcem po ekranie). Własny window manager i własne rysowanie – bez LVGL.

Główna płytka: **Waveshare ESP32-C6-Touch-AMOLED-2.16** (480×480). Druga obsługiwana: Waveshare ESP32-S3-Touch-AMOLED-2.41 (600×450).

**Strona projektu i instalacja z przeglądarki (Chrome / Edge): https://maciej-ro.github.io/RetroDesk/**

![Pulpit](docs/c6_26_desktop_all.png) ![Pictures](docs/c6_28_pictures_jpeg.png)
![Web](docs/c6_25_browser_page.png) ![Settings](docs/c6_07_settings.png)
![Paint](docs/c6_16b_paint_drawn.png) ![Sheet](docs/c6_17_sheet.png)
![Breakout](docs/c6_19_breakout.png) ![VScript](docs/c6_21b_vscript_hello.png)
![Files](docs/c6_10_files.png) ![Wi-Fi](docs/c6_14_wifi_connected.png)

> Zrzuty pochodzą z symulatora (`sim/`), który uruchamia ten sam kod pulpitu i aplikacji na komputerze.

## Stan projektu

**Krok 4 (ta wersja, 0.4.0):**

- **Pictures** – przeglądarka obrazków z karty: JPEG, PNG (do 1024 px szerokości) i BMP, poprzedni / następny (też kółkiem myszy), **Full** – pełny ekran w pełnej jakości (klik lub dotyk w prawą połowę = następny, w lewą = poprzedni, prawy lub środkowy przycisk = powrót), **Slides** – pokaz slajdów co 5 s. Obrazki z Files otwierają się w Pictures. Zdjęcia są dekodowane paskami i od razu skalowane, więc działa to też bez PSRAM: na C6 podgląd w oknie ma większe piksele, a pełny ekran jest ostry.
- **Dźwięk** przez głośnik płytki (kodek ES8311): melodia startowa, otwieranie / zamykanie / minimalizowanie okien, menu, komunikaty, klawiatura ekranowa, kosz w Files, połączenie z Wi-Fi oraz dźwięki w grach (Breakout, Star Shooter, Minesweeper). Mały syntezator w stylu konsol 8-bit (4 głosy). W Settings: głośność i przełącznik **Desktop sounds** (dźwięki pulpitu; gry grają zawsze, chyba że głośność = 0). VScript: `beep 440, 200` i `sound "win"`.
- **Web**: naprawiony restart płytki przy otwieraniu stron – za mały stos zadania pobierania dla HTTPS, wyciek pamięci przy każdej stronie i nieobsłużone kodowanie „chunked”. Strona jest teraz ograniczana do 1/3 wolnej pamięci, a poprzednia zwalniana przed pobraniem nowej. Web otwiera też pliki `.html` z karty (bez Wi-Fi).
- Ekran startowy pokazuje, jeśli poprzedni restart był awarią (panic / watchdog / spadek napięcia).

**Krok 3 (0.3.0):**

- **Web** – lekka przeglądarka tekstowa: strony HTTP i HTTPS pobierane w tle, nagłówki, listy, pogrubienia i klikalne linki, polskie znaki z encji HTML, przewijanie kółkiem lub palcem. Pasek adresu przyjmuje adres albo słowa do wyszukania (DuckDuckGo Lite). Przyciski Back / Home / Lite / Go; **Lite** otwiera ciężką stronę przez FrogFind, który ją upraszcza. Bez obrazków, skryptów i CSS – celowo. Strona jest obcinana do 32 KB na C6 (bez PSRAM) i 160 KB na S3.
- **Text Edit** – edytor tekstu z klawiaturą ekranową i kursorem, New / Open / Save (pliki do 16 KB), pytanie o zapis przy zamykaniu. Pliki tekstowe z Files otwierają się w nim.
- **Paint** – ołówek, pędzel, linia, prostokąt, pełny prostokąt, elipsa, wypełnianie, gumka, cofnij, 16 kolorów; zapis i odczyt 16-kolorowych BMP w `/Pictures`.
- **Sheet** – arkusz A–F × 40 wierszy: liczby, tekst, formuły (`=B2*C2`, `SUM`, `AVG`, `MIN`, `MAX`, `COUNT`, `ABS`, `SQRT`, `ROUND`), zapis i odczyt CSV.
- **Gry**: Minesweeper, Breakout, Star Shooter.
- **VScript** – własny prosty język skryptowy (pliki `.vs` w `/Scripts`): zmienne, `if/elif/else`, `while`, `for`, funkcje, okno z rysowaniem, przyciski, kliknięcia i timer. Przykłady w aplikacji i w `sd_card/Scripts`.
- **Screen Saver** – Starfield, Matrix, wirujące logo; czas bezczynności 1–30 min, podgląd.
- **Startup** – wybór aplikacji otwieranych po starcie.

**Muzyka (MP3) i Internet Radio** będą w następnym kroku – sterownik głośnika już jest.

**Krok 2 (0.2.0):**

- **Files** – menedżer plików karty SD: przeglądanie folderów, kopiuj / wytnij / wklej (kopiowanie w tle z postępem), zmień nazwę, usuń (z pytaniem), nowy folder, menu pod prawym przyciskiem, kółko i pasek przewijania, środkowy przycisk = folder wyżej. Pliki tekstowe (.txt, .md, .csv, .json, .vs…) otwierają się w przeglądarce tekstu.
- **Wi-Fi** – lista sieci z siłą sygnału i kłódką, hasło wpisywane klawiaturą ekranową, sieć jest zapamiętywana i RetroDesk łączy się z nią przy starcie; zegar ustawia się z internetu (NTP) i zapisuje w RTC. Ikona Wi-Fi w zasobniku.
- **Klawiatura ekranowa** (litery, polskie znaki, symbole) i okna dialogowe: pytanie Tak/Nie, wpisywanie tekstu.
- Nowe logo.

**Krok 1 (0.1.0)** – działający pulpit:

- ekran startowy z logo i listą uruchamianych komponentów z czasami,
- pulpit z ikonami (podwójne kliknięcie otwiera aplikację),
- okna: pasek tytułu, przesuwanie, minimalizacja, zamykanie, aktywne/nieaktywne,
- pasek zadań: Start, przyciski otwartych okien (klik = przywróć/zminimalizuj, prawy klik = menu), stan myszy, bateria, zegar,
- menu Start z grupami Games / Utilities / Media / System (podmenu),
- menu kontekstowe pulpitu (prawy przycisk): motyw, ułóż okna, zminimalizuj wszystkie,
- motywy: **Retro grey**, **Dark modern**, **Custom** (wybór kolorów pulpitu i okien),
- mysz Bluetooth LE: automatyczne parowanie, lewy/prawy przycisk, kółko, **środkowy = zamknij okno / wstecz**, przyspieszenie kursora,
- dotyk jako zapasowy wskaźnik (stuknięcie = lewy przycisk),
- aplikacje: **Calculator**, **System** (CPU, RAM, PSRAM, temperatura, bateria, karta SD, mysz), **Settings** (motyw, jasność, głośność, prędkość kursora, „zapomnij mysz”), **About**.

Music i Internet Radio są już w menu Start (wyszarzone) – plan w [docs/ROADMAP.md](docs/ROADMAP.md).

**Stan testów:** wersja 0.3 działa na płytce C6 (pulpit, aplikacje, gry). Nowości z 0.4.0 (dźwięk, Pictures, poprawka przeglądarki) są sprawdzone w symulatorze i czekają na test na płytce. Płytka S3 2.41 jest budowana, ale nie była jeszcze testowana. W razie problemów podejrzyj log w Serial Monitorze (115200).

## Sprzęt

| | ESP32-C6-Touch-AMOLED-2.16 (domyślna) | ESP32-S3-Touch-AMOLED-2.41 |
|---|---|---|
| Ekran | 2,16" AMOLED 480×480 (CO5300, QSPI) | 2,41" AMOLED 600×450 poziomo (RM690B0, QSPI) |
| Procesor | 1 rdzeń RISC-V 160 MHz | 2 rdzenie Xtensa 240 MHz |
| Pamięć | 512 KB SRAM, **bez PSRAM** → rysowanie paskami | 8 MB PSRAM → pełny bufor ekranu |
| Dotyk | CST9220 | FT6336 |
| Zasilanie | AXP2101 (bateria, reset ekranu) | ADC baterii |
| Karta | TF w trybie SPI, na wspólnej magistrali z ekranem (`/sd`) | TF w trybie SPI (`/sd`) |
| Dźwięk | ES8311 + głośnik (I2C 0x18, I2S: MCLK 19, BCLK 20, WS 22, DOUT 23) | na razie bez dźwięku (MAX98357A w planie) |

Mysz: dowolna mysz **Bluetooth LE** (ESP32-C6 i ESP32-S3 nie mają klasycznego Bluetootha), np. Logitech M240, Pebble M350s.

Wybór płytki: `firmware/RetroDesk/src/config/board.h` – przy kompilacji na ESP32-C6 sama wybiera się płytka 2.16, na ESP32-S3 płytka 2.41 V1 (dla V2 zdefiniuj `RD_BOARD_AMOLED_241_V2`). Inną płytkę dodaje się w tym samym pliku i w `drivers/`.

### Co oznacza brak PSRAM na ESP32-C6
Obraz 480×480 zająłby 450 KB – prawie całą pamięć C6. Dlatego RetroDesk na C6 nie trzyma obrazu w pamięci: każdy zmieniony fragment rysuje od nowa paskami po 24 linie (dwa bufory po 23 KB – jeden leci do ekranu, drugi się rysuje). Okna przesuwa się jak w starych systemach: za kursorem idzie kropkowana ramka, a okno przeskakuje po puszczeniu przycisku. Cięższe aplikacje z planu (radio internetowe, MP3) będą na C6 skromniejsze niż na S3.

## Wgrywanie gotowego programu

Najprościej: otwórz https://maciej-ro.github.io/RetroDesk/#instalacja w Chrome lub Edge na komputerze i kliknij **Zainstaluj RetroDesk**. Bez przeglądarki:

1. Podłącz płytkę kablem USB-C (RetroDesk zastąpi to, co jest na płytce, np. DeskPilota).
2. Windows: uruchom `tools\flash_firmware.bat` – wgrywa wersję dla **ESP32-C6 2.16** (sam zainstaluje `esptool`). Dla płytki S3 2.41 V1: `tools\flash_firmware.bat s3`.
   Inne systemy: `esptool --chip esp32c6 write-flash 0x0 release/bootloader.bin 0x8000 release/partitions.bin 0xe000 release/boot_app0.bin 0x10000 release/RetroDesk.bin`.
3. Jeśli płytka nie odpowiada: przytrzymaj BOOT, naciśnij PWR (lub RESET), puść BOOT i spróbuj ponownie.

`release/` – ESP32-C6 2.16, `release/esp32s3_amoled241/` – ESP32-S3 2.41 V1. Dla S3 V2 zbuduj program sam (niżej).

## Pierwsze uruchomienie – mysz

1. Włącz mysz w trybie parowania (zwykle przytrzymanie przycisku Bluetooth / Easy-Switch).
2. RetroDesk szuka myszy cały czas – ikona myszy w zasobniku miga podczas szukania.
3. Po połączeniu ikona jest kolorowa, a nazwa myszy widoczna w *Settings* i *System*. Para jest zapamiętana: po wyłączeniu i włączeniu mysz połączy się sama.
4. Inną mysz podłączysz przyciskiem **Settings → Forget mouse**.

## Budowanie

### Arduino IDE
1. Zainstaluj **esp32 by Espressif Systems** w wersji **3.x** (Menedżer płytek).
2. Zainstaluj biblioteki (Menedżer bibliotek):
   - **NimBLE-Arduino** (h2zero) – 2.x (testowane 2.6.0),
   - **XPowersLib** (lewisxhe) – 0.3.x (płytka C6),
   - **GFX Library for Arduino** (moononournation) – 1.7.0 (płytka S3).
3. Otwórz `firmware/RetroDesk/RetroDesk.ino`.
4. Ustawienia płytki:
   - **ESP32-C6 2.16:** *ESP32C6 Dev Module*, Flash Size **16MB**, Partition Scheme **Huge APP (3MB No OTA/1MB SPIFFS)**, USB CDC On Boot **Enabled**.
   - **ESP32-S3 2.41:** *ESP32S3 Dev Module*, PSRAM **OPI PSRAM**, Flash Size **16MB**, Partition Scheme **16M Flash (3MB APP/9.9MB FATFS)**, USB CDC On Boot **Enabled**. Dla wersji V2 zdefiniuj w `src/config/board.h` `RD_BOARD_AMOLED_241_V2`.

### PlatformIO
```
pio run -e c6_amoled216 -t upload      # albo amoled241_v1 / amoled241_v2
```
(`platformio.ini` w katalogu głównym; konfiguracja przygotowana, ale nie była jeszcze budowana na PlatformIO).

### Symulator (Linux/macOS, g++)
```
sim/build.sh c6         # płytka C6: 480×480, rysowanie paskami
sim/build.sh            # płytka S3: 600×450, motyw Retro
sim/build.sh modern     # płytka S3, motyw Dark modern
```
Uruchamia prawdziwy kod pulpitu ze skryptem ruchów myszy i zapisuje zrzuty do `sim/shots/`.

## Wymagane biblioteki

| Biblioteka | Do czego | Licencja |
|---|---|---|
| esp32 Arduino core 3.x | FreeRTOS, Wi-Fi, SD, NVS, esp_lcd | LGPL-2.1 / Apache-2.0 |
| NimBLE-Arduino 2.x | Bluetooth LE (host HID myszy) | Apache-2.0 |
| XPowersLib 0.3.x | PMIC AXP2101 (płytka C6) | MIT |
| GFX Library for Arduino 1.7.0 | sterownik panelu RM690B0 (płytka S3) | BSD |
| JPEGDEC 1.8.5, PNGdec 1.1.7 (Larry Bank) | dekodowanie JPEG i PNG – **dołączone** w `src/third_party`, nie trzeba instalować | Apache-2.0 (+ zlib) |

## Struktura

```
RetroDesk/
├─ firmware/RetroDesk/
│  ├─ RetroDesk.ino            start (boot screen) i główna pętla
│  └─ src/
│     ├─ config/               board.h (piny, wybór płytki), version.h
│     ├─ core/
│     │  ├─ gfx/               canvas (rysowanie RGB565), fonty, screen (bufor lub paski + kursor), image (JPEG/PNG/BMP)
│     │  ├─ audio/             syntezator dźwięków (4 głosy) i efekty
│     │  ├─ window/            window manager, app.h (API aplikacji)
│     │  ├─ input/             kolejka zdarzeń, przyspieszenie kursora
│     │  ├─ ui/                motywy, przyciski, suwaki, ikony
│     │  └─ system/            boot screen, platforma (NVS, czas), pliki (fs), Wi-Fi (net)
│     ├─ drivers/
│     │  ├─ board_c6/          płytka ESP32-C6 2.16: ekran CO5300, dotyk, AXP2101, RTC, karta
│     │  ├─ display/           RM690B0 AMOLED (płytka S3)
│     │  ├─ wifi/              Wi-Fi + czas z NTP
│     │  ├─ bt/                mysz BLE + parser deskryptora HID
│     │  ├─ touch/             FT6336
│     │  ├─ sd/                karta SD (SPI)
│     │  ├─ power/             bateria, RTC PCF85063, ekspander IO
│     │  └─ audio/             kodek ES8311 + I2S (płytka C6)
│     ├─ third_party/          dekodery JPEGDEC i PNGdec
│     └─ apps/                 imageview, browser, textedit, paint, sheet, games, vscript, saver, startup,
│                              files, viewer, wifi, calculator, sysinfo, settings, about, registry.cpp
├─ sim/                        symulator na PC (te same pliki core/apps)
├─ sd_card/                   przykładowe pliki na kartę: skrypty VScript, obrazki, CSV
├─ tools/                      fontgen.py (generator fontów), flash_firmware.bat
├─ release/                    gotowe pliki do wgrania
├─ website/                    strona projektu (GitHub Pages, instalator w przeglądarce)
└─ docs/                       zrzuty, ROADMAP.md
```

## Jak to działa

- **Zadania FreeRTOS:** Bluetooth (NimBLE) i obsługa myszy mają własne zadania, pulpit działa w `loop()`: zdarzenia → window manager → rysowanie, ok. 60 klatek/s. Na S3 Bluetooth i pulpit są na osobnych rdzeniach, C6 ma jeden rdzeń.
- **Rysowanie:** cały obraz opisuje jedna funkcja „sceny” (pulpit → okna od dołu → pasek zadań → menu), która rysuje tylko to, co leży w zadanym prostokącie. Każda zmiana zaznacza „brudny” prostokąt, który jest przerysowywany i wysyłany na ekran paskami po 24 linie. Na S3 scena trafia najpierw do pełnego bufora w PSRAM, na C6 – od razu do małych pasków.
- **Kursor** i ramka przesuwanego okna nie są częścią sceny – nakłada je dopiero wysyłka na ekran.
- **Mysz:** zadanie BLE szuka urządzenia z usługą HID, paruje się („just works”, z zapamiętaniem), czyta *report map* i własnym parserem ustala, gdzie w raporcie są przyciski, X, Y i kółko (działa też z myszami 12/16-bitowymi, np. Logitech). Raporty trafiają do kolejki zdarzeń, ruchy są łączone, żeby kursor nie zostawał w tyle.
- **Fonty:** Inter (interfejs), VT323 (terminal/boot), Silkscreen (pikselowy) – wygenerowane przez `tools/fontgen.py` do 4-bitowych bitmap z wygładzaniem; obsługują polskie znaki.

### Własna aplikacja

```cpp
#include "../../core/window/app.h"

class HelloApp : public App {
  int clicks = 0;
 public:
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, theme::cur.face);
    char b[32];
    snprintf(b, sizeof(b), "Clicks: %d", clicks);
    c.textAligned(s, b, font_big, theme::cur.text);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_DOWN) { clicks++; invalidate(); }
  }
};
App *create_hello() { return new HelloApp(); }
```
Potem jedna linia w `apps/registry.cpp`: `{"hello", "Hello", GROUP_UTILITIES, &ICON_ABOUT, create_hello, 300, 200, false, false},`

## VScript w skrócie

```
# komentarz
window "Hello", 260, 160          # okno skryptu (szerokość, wysokość)
clicks = 0
func onClick(x, y)                # wywoływana po kliknięciu w okno
  clicks = clicks + 1
  disc x, y, 4, cyan
  fill 20, 46, 200, 26, black
  text 20, 50, "Clicks: " + str(clicks), white
end
func reset()
  clicks = 0
end
button "Reset", 20, 100, 90, 32, reset
timer 100, reset                  # co 100 ms (opcjonalnie)
```

Polecenia: `print`, `window`, `cls`, `rect`, `fill`, `line`, `circle`, `disc`, `text`, `button`, `timer`, `stop`, `beep hz, ms [, głośność]`, `sound "nazwa"` (click, open, close, error, notify, bounce, brick, lose, win, shoot, explode, reveal, flag, boom, hit…). Bloki: `if / elif / else / end`, `while … end`, `for i = 1 to 10 [step 2] … end`, `func … return … end`. Funkcje: `rnd(n) int abs sqrt sin cos min max len str time()`. Kolory: `black white red green blue yellow cyan magenta grey orange` lub `rgb(r, g, b)`. Zapętlony skrypt jest zatrzymywany po limicie kroków, błąd pokazuje numer linii.

## Licencje

Kod RetroDesk: MIT. Dekodery JPEGDEC i PNGdec (Larry Bank): Apache-2.0, zlib: licencja zlib. Fonty Inter, VT323 i Silkscreen: SIL Open Font License 1.1. Nazwa i pomysł inspirowane V OS z volosprojects.net – RetroDesk to osobna implementacja napisana od zera.
