# RetroDesk – plan kolejnych kroków

Każdy krok kończy się działającą wersją (kompilacja dla ESP32-S3 + zrzuty z symulatora).

| Krok | Zakres | Stan |
|---|---|---|
| 1 | Struktura projektu, płytki ESP32-C6 2.16 (rysowanie paskami) i ESP32-S3 2.41, canvas i fonty, window manager (okna, przesuwanie, minimalizacja, zamykanie), pulpit z ikonami, pasek zadań, menu Start z grupami, menu kontekstowe, motywy Retro/Modern/Custom, mysz BLE (parser HID), dotyk, boot screen, Calculator, System, Settings, About | ✅ 0.1.0 |
| 2 | **Files** – menedżer karty SD (lista, ikony typów, kopiuj/wytnij/wklej, zmień nazwę, usuń, otwieranie plików), okna dialogowe, **klawiatura ekranowa**, przeglądarka tekstu, **Wi-Fi** (wybór sieci, hasło, zapamiętanie, czas z NTP), nowe logo | ✅ 0.2.0 |
| 3 | **Web** (lekka przeglądarka tekstowa), **Text Edit**, **Startup**, **Screen Saver** (Starfield, Matrix, logo), **Paint**, **Sheet**, gry **Minesweeper / Breakout / Star Shooter**, **VScript** | ✅ 0.3.0 |
| 4 | **Pictures** (JPEG/PNG/BMP, pełny ekran, pokaz slajdów), **dźwięki** systemowe i w grach (ES8311), poprawka resetu w Web | ✅ 0.4.0 |
| 5 | **Music** (MP3 z karty, playlista, spectrum) i **Internet Radio** – na C6 kodek ES8311 z płytki, na S3 MAX98357A | |
| 6 | Poprawki po testach na sprzęcie, tło pulpitu z karty SD (obrazek) w motywie Custom, formularze w przeglądarce (wyszukiwarki) | |

Pomysły na później: zmiana rozmiaru okien, obsługa klawiatury BLE, zrzut ekranu na kartę SD, aktualizacja przez Wi-Fi.
