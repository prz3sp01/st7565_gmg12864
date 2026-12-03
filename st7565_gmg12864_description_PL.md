# *➝ OGÓLNY OPIS*

st7565_gmg12864.h to jednonagłówkowa (single-header) biblioteka w standardzie **C99** do obsługi graficznego wyświetlacza **GMG12864-06D** (`128×64 px`, kontroler **ST7565 / UC1701**) na mikrokontrolerach **CH32V203** w środowisku **ch32fun**.

## Architektura działania

1. **Bufor ramki w RAM (`1024 B`):** rysowanie odbywa się w lokalnej tablicy `framebuffer[8][128]` (8 stron po 128 kolumn). Każdy bajt odpowiada pionowemu pasmu 8 pikseli w danej kolumnie.
2. **Prytivitywy i widżety w RAM:** funkcje rysujące modyfikują wyłącznie `framebuffer` w RAM, co eliminuje migotanie i zbędny ruch po magistrali SPI dla pojedynczych pikseli.
3. **Wysyłka na ekran (`lcd_flush()`):** wypycha bufor po stronie (`0..7`) sprzętowym SPI w trybie **Mode 3** (`CPOL=1`, `CPHA=1`). Przy `LCD_USE_DMA == 1` blok 128 B każdej strony przesyłany jest kanałem DMA do `DATAR`, a na końcu strony dopisywane są `4` bajty zerowe (`LCD_EXTRA_COLS`) dla domknięcia wiersza 132 kolumn w RAM kontrolera `ST7565`.
4. **Polaryzacja i kontrast:** polaryzację (pozytyw / negatyw) można przełączać w locie bez przerysowywania bufora (`lcd_set_polarity()`, `lcd_toggle_polarity()`), a makro `LCD_INVERT_POLARITY` odwraca komendy `0xA6` / `0xA7` dla matryc z odwrotną folią polaryzacyjną.
5. **Konfiguracja makrami:** piny, SPI oraz kanał DMA definiuje się w programie użytkownika **przed** `#include` pliku nagłówkowego (dla niezdefiniowanych makr przyjmowane są wartości domyślne).

## Układ współrzędnych i numeracja ekranu

* **Punkt `(0, 0)`:** lewy górny róg wyświetlacza.
* **Oś `X`:** rośnie **w prawo** (`0..127`, łącznie `128 px`).
* **Oś `Y`:** rośnie **w dół** (`0..63`, łącznie `64 px`).
* **Strony (`page 0..7`):** liczone **od góry do dołu** co 8 wierszy pikseli (`page = y >> 3`). W pojedynczym bajcie bufora bit `0` (`1U << (y & 7)`) leży wyżej, a bit `7` niżej (dla konfiguracji `ADC=0xA0` i `COM=0xC8` w `lcd_init()`).

## Przykład użycia

```c
#include "ch32fun.h"

#define LCD_PIN_CS       PA4
#define LCD_PIN_RSE      PB0
#define LCD_PIN_RS       PB1
#define LCD_USE_DMA      1
#define LCD_DMA_CHANNEL  DMA1_Channel3
#define LCD_DMA_TC_FLAG  DMA1_IT_TC3
#define LCD_DMA_GL_FLAG  DMA1_IT_GL3

#include "../../LIBS/st7565_gmg12864.h"
```

# ***➝ SPIS FUNKCJI***

## 1. Konfiguracja i obsługa sprzętu (Hardware / ST7565)

### Makra konfiguracyjne (przed `#include`)

| **Makro**                                                                       | **Domyślnie**                                               | **Przeznaczenie**                                                |
| ------------------------------------------------------------------------------- | ----------------------------------------------------------- | ---------------------------------------------------------------- |
| `LCD_PIN_CS`, `LCD_PIN_RSE`, `LCD_PIN_RS`, `LCD_PIN_SCK`, `LCD_PIN_MOSI`        | `PA4`, `PB0`, `PB1`, `PA5`, `PA7`                           | Piny sterujące i linie 4-wire SPI                                |
| `LCD_SPI_PERIPH`, `LCD_SPI_CLOCK_EN`                                            | `SPI1`, `RCC_APB2Periph_SPI1`                               | Peryferium SPI i maska zegara w `RCC`                            |
| `LCD_USE_DMA`                                                                   | `1`                                                         | `1` = transfer 128 B strony przez DMA, `0` = klasyczny zapis SPI |
| `LCD_DMA_CLOCK_EN`, `LCD_DMA_CHANNEL`, `LCD_DMA_PERIPH_REG`                     | `RCC_AHBPeriph_DMA1`, `DMA1_Channel3`                       | Zegar, kanał i rejestr kanału DMA                                |
| `LCD_DMA_INTFR_REG`, `LCD_DMA_INTFCR_REG`, `LCD_DMA_TC_FLAG`, `LCD_DMA_GL_FLAG` | `DMA1->INTFR`, `DMA1->INTFCR`, `DMA1_IT_TC3`, `DMA1_IT_GL3` | Rejestry statusu/kasowania i flagi DMA                           |
| `LCD_DEFAULT_CONTRAST`                                                          | `0x24`                                                      | Domyślny kontrast elektroniczny `EV` (`0x00..0x3F`)              |
| `LCD_INVERT_POLARITY`                                                           | `0`                                                         | `1` = zamiana komend `0xA6` / `0xA7` dla odwrotnej folii         |

### Stałe, bufory w RAM i funkcje sprzętowe

- **Stałe i bufory:** `LCD_WIDTH` (`128`), `LCD_HEIGHT` (`64`), `LCD_PAGES` (`8`), `LCD_EXTRA_COLS` (`4`), `framebuffer[8][128]`, `lcd_dma_buf[128]`, `gmg_is_inverted`.

- `gmg_spi_write_byte(b)` — wysyła bajt po SPI z oczekiwaniem na `TXE` i zejście `BSY`.

- `lcd_write_byte(val, is_data)`, `LCD_CMD(x)`, `LCD_DATA(x)` — wysyła komendę (`is_data == 0`) lub dane (`is_data == 1`) z obsługą `RS` i `CS`.

- `lcd_gpio_init()` — włącza zegary GPIO/AFIO/SPI, ustawia piny oraz SPI Master Mode 3.

- `lcd_dma_init()` — konfiguruje kanał DMA (`RAM -> SPI DATAR`) i włącza `TXDMAEN`.

- `lcd_set_page_col(page, col)` — ustawia stronę (`0..7`) i kolumnę (`0..127`) w `ST7565`.

- `lcd_init()` — twardy reset `RSE`, inicjalizacja pompy/regulatora `ST7565`, kontrast, polaryzacja bazowa i włączenie ekranu (`0xAF`).

- `lcd_set_polarity(inverse)`, `lcd_toggle_polarity()`, `lcd_get_polarity()` — ustawianie, przełączanie i odczyt polaryzacji bez przerysowywania bufora.

- `lcd_set_contrast(ev)` — ustawia kontrast elektroniczny `EV` (`0..63`).

- `lcd_flush()` — wysyła wszystkie 8 stron (`128 B` + `4 B` dopełnienia) przez DMA lub SPI.

## 2. Prymitywy graficzne, wzorce, widżety i tekst (bufor RAM)

### A. Bufor, wzorce wypełnienia i pojedyncze piksele

- `fb_clear()` — zeruje cały bufor (`0x00`).

- `fb_fill(pattern)` — wypełnia cały bufor powtarzalnym bajtem.

- `fb_fill_grid(spacing)` — czyści bufor i rysuje siatkę linii co `spacing` pikseli.

- `fb_fill_stripes(stripe_w, vertical)` — czyści bufor i rysuje naprzemienne pasy poziome (`vertical == 0`) lub pionowe (`vertical != 0`).

- `fb_fill_checker(block_size)` — czyści bufor i rysuje szachownicę o boku kafelka `block_size` px.

- `fb_set_pixel(x, y)` — zapala piksel `(x, y)` z kontrolą granic `128×64`.

- `fb_clear_pixel(x, y)` — gasi piksel `(x, y)` z kontrolą granic `128×64`.

### B. Linie i figury geometryczne

- `fb_draw_hline(x0, x1, y)` — odcinek poziomy.

- `fb_draw_vline(x, y0, y1)` — odcinek pionowy.

- `fb_draw_dashed_hline(x0, x1, y, dash_len)` — pozioma linia przerywana.

- `fb_draw_dashed_vline(x, y0, y1, dash_len)` — pionowa linia przerywana.

- `fb_draw_line(x0, y0, x1, y1)` — dowolny odcinek całkowitoliczbowym algorytmem Bresenhama.

- `fb_draw_rect(x0, y0, w, h)` — obrys prostokąta.

- `fb_fill_rect(x0, y0, w, h)` — wypełniony prostokąt.

- `fb_clear_rect(x0, y0, w, h)` — wyczyszczenie prostokątnego obszaru.

- `fb_invert_rect(x0, y0, w, h)` — odwrócenie pikseli (`XOR`) w prostokącie.

- `fb_draw_round_rect(x0, y0, w, h, r)` — prostokąt z zaokrąglonymi rogami.

- `fb_draw_circle(cx, cy, r)` — okrąg (algorytm punktu środkowego).

- `fb_fill_circle(cx, cy, r)` — wypełnione koło.

- `fb_draw_triangle(x0, y0, x1, y1, x2, y2)` — obrys trójkąta.

- `fb_fill_triangle(x0, y0, x1, y1, x2, y2)` — wypełniony trójkąt.

### C. Widżety, wskaźniki aktywności i bitmapy

- `fb_draw_led(cx, cy, r, on)` — kwadratowy wskaźnik stanu (pusty lub wypełniony).

- `fb_draw_progress_bar(x0, y0, w, h, percent)` — pasek postępu `0..100%` z obramowaniem.

- `fb_draw_pingpong_bar4(x, y, cell_w, h, step)` — poziomy prostokąt podzielony na 4 segmenty z klockiem odbijającym się od ścianek.

- `fb_draw_quad_spinner(x, y, size, step)` — kwadrat podzielony krzyżem na 4 ćwiartki z jedną aktywną ćwiartką w danym kroku.

- `fb_draw_bitmap(x0, y0, w, h, bitmap)` — monochromatyczna bitmapa w układzie poziomym (wierszami, MSB po lewej).

- `fb_draw_table2(x0, y0, w, h, header_h, header, lines, line_count)` — blok dwukomorkowy (nagłówek + wiersze tekstu).

- `fb_draw_bits8(x0, y0, cell_w, h, gap, bits, msb_first, show_idx)` — rząd 8 wskaźników bitowych (`0/1`) dla bajtu `bits` z wyborem kierunku (`LSB`/`MSB` po lewej) i opcjonalnymi indeksami `0..7` nad komórkami.

- `fb_draw_vu_meter(x0, y0, w, h, val, max_val, ticks, peak_val)` — poziomy wskaźnik poziomu z ramką, podziałkami wewnątrz słupka i opcjonalnym znacznikiem wartości szczytowej (`peak_val >= 0`).

- `fb_draw_trend(x0, y0, w, h, samples, count, max_val, style)` — mini-wykres historii z tablicy próbek (`style == 0` = linia łamana, `style != 0` = słupki pionowe).

- `fb_draw_analog_gauge(cx, cy, r, percent, ticks, needle_w)` — półokrągły wskaźnik wskazówkowy (`0..100%`, `-90°..+90°`) z podziałką, pogrubianą wskazówką i osią obrotu.

### D. Czcionka 5×7, napisy i liczby

- `gmg_font5x7`, `gmg_char_to_glyph(c)` — bitmapy glifów `5×7` i mapowanie znaków ASCII.

- `fb_draw_text_scaled(x0, y0, s, sx, sy)` — napis skalowany w poziomie (`sx`) i pionie (`sy`).

- `fb_draw_text_centered(y0, s, sx, sy)` — napis wyśrodkowany na szerokości `128 px`.

- `fb_draw_text_right(x_right, y0, s, sx, sy)` — napis wyrównany do prawej krawędzi `x_right`.

- `fb_draw_int(x0, y0, val, sx, sy)` — liczba ze znakiem `int32_t` bez użycia `snprintf()`.

- `fb_draw_hex8(x0, y0, val, prefix, sx, sy)` — wypisuje 2 cyfry HEX (opcjonalnie z `0x`) bez `snprintf()` i zwraca szerokość napisu w px.

- `fb_draw_hex16(x0, y0, val, prefix, sx, sy)` — wypisuje 4 cyfry HEX (opcjonalnie z `0x`) bez `snprintf()` i zwraca szerokość napisu w px.

- `fb_draw_bin8(x0, y0, val, msb_first, nibble_sep, sx, sy)` — wypisuje 8 bitów jako `'0'`/`'1'` (z wyborem `LSB`/`MSB` po lewej i separatora co 4 bity) i zwraca szerokość napisu w px.

# ***➝ PRZYKŁADY***

## A. Nieblokujące odświeżanie ekranu na SysTick->CNT

Licznik SysTick->CNT jest uruchamiany w SystemInit() w środowisku ch32fun, a makro DELAY_MS_TIME określa liczbę taktów przypadających na 1 ms. Różnica (uint32_t)(SysTick->CNT - last_tick) działa bezpiecznie również przy przepełnieniu licznika 32-bitowego.

```c
#define ANIM_PERIOD_MS   100U

int main(void)
{
    SystemInit();
    funGpioInitAll();

    lcd_gpio_init();
    lcd_init();
    lcd_dma_init();

    uint32_t last_tick = SysTick->CNT;
    const uint32_t period_ticks = (uint32_t)ANIM_PERIOD_MS * (uint32_t)DELAY_MS_TIME;
    uint8_t step = 0U;

    while (1)
    {
        if ((uint32_t)(SysTick->CNT - last_tick) >= period_ticks)
        {
            last_tick = SysTick->CNT;

            fb_clear();
            fb_draw_pingpong_bar4(100, 1, 5, 9, step++);
            lcd_flush();
        }

        /* Tutaj mozna wykonywac inne zadania bez blokowania petli */
    }
}
```
