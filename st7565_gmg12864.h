/* ============================================================================
 * st7565_gmg12864.h v1.0 3/12/2026
 * 
 * Author: Karol "prz3sp01" Przespolewski (karol@przespol.eu)
 * Copyright (c) 2026 Karol Przespolewski. All Rights Reserved.
 * ============================================================================
 *
 *OPIS DZIALANIA BIBLIOTEKI:
 * ----------------------------------------------------------------------------
 * Uniwersalna biblioteka jednonaglowkowa (single-header) w standardzie C99
 * przeznaczona do obslugi graficznego wyswietlacza GMG12864-06D (128x64 px,
 * kontroler ST7565 / UC1701) na mikrokontrolerach CH32V203 w srodowisku
 * ch32fun.
 *
 * Architektura pracy:
 * 1. Rysowanie odbywa sie w lokalnym buforze ramki (framebuffer) w pamieci RAM
 *    o rozmiarze 1024 bajtow (8 stron x 128 kolumn). Kazdy bajt odpowiada
 *    pionowemu pasmu 8 pikseli w danej kolumnie (MSB/LSB zgodnie z ukladem
 *    stron ST7565).
 * 2. Funkcje prymitywne (piksel, linie, prostokaty, okrag, wskaznik LED,
 *    skalowany tekst 5x7, pasek postepu, bitmapa, blok dwukomorkowy)
 *    modyfikuja wylacznie bufor w RAM, dzieki czemu mozna zlozyc caly ekran
 *    bez migotania i bez kosztownych pojedynczych transakcji SPI dla kazdego
 *    piksela.
 * 3. Funkcja lcd_flush() wypycha zawartosc bufora do sterownika po stronie
 *    po stronie (0..7) sprzetowym interfejsem SPI w trybie Mode 3 (CPOL=1,
 *    CPHA=1). W trybie z wlaczonym DMA (LCD_USE_DMA == 1) blok 128 bajtow
 *    kazdej strony przesylany jest przez wskazany kanal DMA do rejestru DATAR
 *    wybranego SPI, a nastepnie dopisywane sa 4 bajty zerowe dla domkniecia
 *    pelnego wiersza 132 kolumn w pamieci sterownika ST7565.
 * 4. Polaryzacja wyswietlacza (pozytyw / negatyw) moze byc przelaczana w
 *    dowolnym momencie funkcjami lcd_set_polarity() oraz lcd_toggle_polarity()
 *    bez koniecznosci ponownego rysowania bufora w RAM. Makro
 *    LCD_INVERT_POLARITY pozwala odwrocic komendy 0xA6 / 0xA7 dla matryc z
 *    odwrotna folia polaryzacyjna.
 * 5. Konfiguracja pinow sterujacych, magistrali SPI oraz kanalu DMA odbywa sie
 *    przez makra definiowane w programie uzytkownika PRZED dolaczeniem tego
 *    pliku naglowkowego (jesli makro nie zostanie zdefiniowane, uzyta zostanie
 *    bezpieczna wartosc domyslna).
 *
 * Przyklad uzycia w pliku .c:
 *   #include "ch32fun.h"
 *   #define LCD_PIN_CS       PA4
 *   #define LCD_PIN_RSE      PB0
 *   #define LCD_PIN_RS       PB1
 *   #define LCD_USE_DMA      1
 *   #define LCD_DMA_CHANNEL  DMA1_Channel3
 *   #define LCD_DMA_TC_FLAG  DMA1_IT_TC3
 *   #define LCD_DMA_GL_FLAG  DMA1_IT_GL3
 *   #include "../../LIBS/st7565_gmg12864.h"
 * ============================================================================ */

/* ============================================================================
 * SPIS FUNKCJI I KONFIGURACJI: st7565_gmg12864.h
 * Kontroler: ST7565 / UC1701 (GMG12864-06D, 128x64 px, 8 stron x 128 kolumn)
 * Platforma: CH32V203 + ch32fun (C99, bufor 1024 B w RAM, opcjonalnie SPI DMA)
 *
 * UKLAD WSPOLRZEDNYCH I NUMERACJA EKRANU:
 *   - Poczatkiem (0, 0) jest LEWY GORNY ROG wyswietlacza.
 *   - Os X rosnie W PRAWO: 0 (lewa krawedz) .. 127 (prawa krawedz, 128 px).
 *   - Os Y rosnie W DOL:   0 (gorna krawedz) .. 63 (dolna krawedz, 64 px).
 *   - Strony (page 0..7) ida OD GORY DO DOLU po 8 wierszy pikseli (y >> 3);
 *     w pojedynczym bajcie bufora bit 0 (1U << (y & 7)) jest wyzej, a bit 7 nizej
 *     (dla konfiguracji ADC=0xA0 i COM=0xC8 w lcd_init()).
 * ============================================================================
 *
 * 1. KONFIGURACJA I OBSLUGA SPRZETU (HARDWARE / ST7565)
 * ----------------------------------------------------------------------------
 * Makra konfiguracyjne (nadpisywane przed #include "st7565_gmg12864.h"):
 *   LCD_PIN_CS, LCD_PIN_RSE, LCD_PIN_RS, LCD_PIN_SCK, LCD_PIN_MOSI
 *     - piny sterujace i linie magistrali 4-wire SPI.
 *   LCD_SPI_PERIPH, LCD_SPI_CLOCK_EN
 *     - peryferium SPI (domyslnie SPI1) oraz zegar w RCC.
 *   LCD_USE_DMA, LCD_DMA_CLOCK_EN, LCD_DMA_CHANNEL, LCD_DMA_PERIPH_REG,
 *   LCD_DMA_INTFR_REG, LCD_DMA_INTFCR_REG, LCD_DMA_TC_FLAG, LCD_DMA_GL_FLAG
 *     - wlaczenie DMA (1/0), kanal DMA i flagi zakonczenia transferu.
 *   LCD_DEFAULT_CONTRAST
 *     - domyslny kontrast elektroniczny EV (0x00..0x3F, domyslnie 0x24).
 *   LCD_INVERT_POLARITY
 *     - zamiana komend 0xA6 / 0xA7 dla matryc z odwrotna folia polaryzacyjna.
 *
 * Stale i bufory w RAM:
 *   LCD_WIDTH (128), LCD_HEIGHT (64), LCD_PAGES (8), LCD_EXTRA_COLS (4)
 *     - wymiary matrycy oraz dopelnienie do 132 kolumn RAM w ST7565.
 *   framebuffer[8][128]
 *     - glowny bufor ramki 1024 B w ukladzie stron (kazdy bajt = 8 px w pionie).
 *   lcd_dma_buf[128]
 *     - bufor tymczasowy 128 B dla transferu DMA biezacej strony.
 *   gmg_is_inverted
 *     - aktualny stan polaryzacji (0 = tryb bazowy, 1 = tryb odwrocony).
 *
 * Funkcje sprzetowe, inicjalizacja i wysylka bufora:
 *   gmg_spi_write_byte(b)
 *     - wysyla pojedynczy bajt po SPI i czeka na TXE oraz zejscie BSY.
 *   lcd_write_byte(val, is_data), LCD_CMD(x), LCD_DATA(x)
 *     - wysyla bajt komendy (is_data == 0) lub danych (is_data == 1) z CS/RS.
 *   lcd_gpio_init()
 *     - konfiguruje zegary GPIO/AFIO/SPI, piny oraz SPI Master Mode 3.
 *   lcd_dma_init()
 *     - konfiguruje kanal DMA (RAM -> SPI DATAR) oraz wlacza TXDMAEN.
 *   lcd_set_page_col(page, col)
 *     - ustawia adres strony (0..7) i kolumny (0..127) w ST7565.
 *   lcd_init()
 *     - reset RSE, konfiguracja pompy/regulatora ST7565, kontrast i zalaczenie.
 *   lcd_set_polarity(inverse), lcd_toggle_polarity(), lcd_get_polarity()
 *     - ustawia, przelacza lub odczytuje polaryzacje bez przerysowania RAM.
 *   lcd_set_contrast(ev)
 *     - ustawia kontrast elektroniczny EV (0..63).
 *   lcd_flush()
 *     - wypycha wszystkie 8 stron (128 B + 4 B dopelnienia) przez DMA lub SPI.
 *
 * 2. PRYMITYWY GRAFICZNE, WZORCE, WIDZETY I TEKST (BUFOR RAM)
 * ----------------------------------------------------------------------------
 * A. Bufor, wzorce wypelnienia i pojedyncze piksele:
 *   fb_clear()                     - zeruje caly bufor (0x00).
 *   fb_fill(pattern)               - wypelnia bufor powtarzalnym bajtem.
 *   fb_fill_grid(spacing)          - czysci bufor i rysuje siatke co spacing px.
 *   fb_fill_stripes(stripe_w, vert)- czysci bufor i rysuje pasy poziome/pionowe.
 *   fb_fill_checker(block_size)    - czysci bufor i rysuje szachownice NxN px.
 *   fb_set_pixel(x, y)             - zapala piksel (x, y) z kontrola granic.
 *   fb_clear_pixel(x, y)           - gasi piksel (x, y) z kontrola granic.
 *
 * B. Linie i figury geometryczne:
 *   fb_draw_hline(x0, x1, y)       - odcinek poziomy.
 *   fb_draw_vline(x, y0, y1)       - odcinek pionowy.
 *   fb_draw_dashed_hline(x0, x1, y, dash_len) - pozioma linia przerywana.
 *   fb_draw_dashed_vline(x, y0, y1, dash_len) - pionowa linia przerywana.
 *   fb_draw_line(x0, y0, x1, y1)   - dowolny odcinek (algorytm Bresenhama).
 *   fb_draw_rect(x0, y0, w, h)     - obrys prostokata.
 *   fb_fill_rect(x0, y0, w, h)     - wypelniony prostokat.
 *   fb_clear_rect(x0, y0, w, h)    - wyczyszczenie prostokatnego obszaru.
 *   fb_invert_rect(x0, y0, w, h)   - odwrocenie pikseli (XOR) w prostokacie.
 *   fb_draw_round_rect(x0, y0, w, h, r) - prostokat z zaokraglonymi rogami.
 *   fb_draw_circle(cx, cy, r)      - okrag (punkt srodkowy).
 *   fb_fill_circle(cx, cy, r)      - wypelnione kolo.
 *   fb_draw_triangle(x0, y0, x1, y1, x2, y2) - obrys trojkata.
 *   fb_fill_triangle(x0, y0, x1, y1, x2, y2) - wypelniony trojkat.
 *
 * C. Widzety, wskazniki aktywnosci i bitmapy:
 *   fb_draw_led(cx, cy, r, on)     - wskaznik kwadratowy (pusty lub pelny).
 *   fb_draw_progress_bar(x0, y0, w, h, percent) - pasek postepu 0..100%.
 *   fb_draw_pingpong_bar4(x, y, cell_w, h, step) - pasek 4-komorowy odbijany.
 *   fb_draw_quad_spinner(x, y, size, step) - kwadrat 4-cwiartkowy (1 aktywna).
 *   fb_draw_bitmap(x0, y0, w, h, bitmap) - bitmapa pozioma (MSB po lewej).
 *   fb_draw_table2(x0, y0, w, h, header_h, header, lines, line_count)
 *     - blok dwukomorkowy (naglowek + wiersze tekstu).
 *   fb_draw_bits8(x0, y0, cell_w, h, gap, bits, msb_first, show_idx)` — rząd 8 wskaźników bitowych (`0/1`) dla bajtu `bits` z wyborem kierunku (`LSB`/`MSB` po lewej) i opcjonalnymi indeksami `0..7` nad komórkami.
 *   fb_draw_vu_meter(x0, y0, w, h, val, max_val, ticks, peak_val)` — poziomy wskaźnik poziomu z ramką, podziałkami wewnątrz słupka i opcjonalnym znacznikiem wartości szczytowej (`peak_val >= 0`).
 *   fb_draw_trend(x0, y0, w, h, samples, count, max_val, style)` — mini-wykres historii z tablicy próbek (`style == 0` = linia łamana, `style != 0` = słupki pionowe).
 *   fb_draw_analog_gauge(cx, cy, r, percent, ticks, needle_w)` — półokrągły wskaźnik wskazówkowy (`0..100%`, `-90°..+90°`) z podziałką, pogrubianą wskazówką i osią obrotu.
 *
 * D. Czcionka 5x7, napisy i liczby:
 *   gmg_font5x7, gmg_char_to_glyph(c) - bitmapy glifow 5x7 i mapowanie ASCII.
 *   fb_draw_text_scaled(x0, y0, s, sx, sy) - tekst skalowany po X i Y.
 *   fb_draw_text_centered(y0, s, sx, sy)  - tekst wyscrodkowany do 128 px.
 *   fb_draw_text_right(x_right, y0, s, sx, sy) - tekst do prawej krawedzi.
 *   fb_draw_int(x0, y0, val, sx, sy) - liczba ze znakiem int32_t bez snprintf.
 *   fb_draw_hex8(x0, y0, val, prefix, sx, sy)` — wypisuje 2 cyfry HEX (opcjonalnie z `0x`) bez `snprintf()` i zwraca szerokość napisu w px.
 *   fb_draw_hex16(x0, y0, val, prefix, sx, sy)` — wypisuje 4 cyfry HEX (opcjonalnie z `0x`) bez `snprintf()` i zwraca szerokość napisu w px.
 *   fb_draw_bin8(x0, y0, val, msb_first, nibble_sep, sx, sy)` — wypisuje 8 bitów jako `'0'`/`'1'` (z wyborem `LSB`/`MSB` po lewej i separatora co 4 bity) i zwraca szerokość napisu w px.
 * ============================================================================ */

#ifndef ST7565_GMG12864_H
#define ST7565_GMG12864_H

#ifndef GMG_UNUSED
#define GMG_UNUSED __attribute__((unused))
#endif

#include <stdint.h>
#include "ch32fun.h"

/* --- Konfiguracja pinow i peryferiow (nadpisywalna makrami przed #include) --- */
#ifndef LCD_PIN_CS
#define LCD_PIN_CS          PA4
#endif

#ifndef LCD_PIN_RSE
#define LCD_PIN_RSE         PB0
#endif

#ifndef LCD_PIN_RS
#define LCD_PIN_RS          PB1
#endif

#ifndef LCD_PIN_SCK
#define LCD_PIN_SCK         PA5
#endif

#ifndef LCD_PIN_MOSI
#define LCD_PIN_MOSI        PA7
#endif

#ifndef LCD_SPI_PERIPH
#define LCD_SPI_PERIPH      SPI1
#endif

#ifndef LCD_SPI_CLOCK_EN
#define LCD_SPI_CLOCK_EN    RCC_APB2Periph_SPI1
#endif

/* 1 = transfer 128B kazdej strony przez DMA, 0 = klasyczny transfer po SPI */
#ifndef LCD_USE_DMA
#define LCD_USE_DMA         1
#endif

#ifndef LCD_DMA_CLOCK_EN
#define LCD_DMA_CLOCK_EN    RCC_AHBPeriph_DMA1
#endif

#ifndef LCD_DMA_CHANNEL
#define LCD_DMA_CHANNEL     DMA1_Channel3
#endif

#ifndef LCD_DMA_PERIPH_REG
#define LCD_DMA_PERIPH_REG  LCD_DMA_CHANNEL
#endif

#ifndef LCD_DMA_INTFR_REG
#define LCD_DMA_INTFR_REG   DMA1->INTFR
#endif

#ifndef LCD_DMA_INTFCR_REG
#define LCD_DMA_INTFCR_REG  DMA1->INTFCR
#endif

#ifndef LCD_DMA_TC_FLAG
#define LCD_DMA_TC_FLAG     DMA1_IT_TC3
#endif

#ifndef LCD_DMA_GL_FLAG
#define LCD_DMA_GL_FLAG     DMA1_IT_GL3
#endif

/* Domyslny kontrast EV dla GMG12864-06D */
#ifndef LCD_DEFAULT_CONTRAST
#define LCD_DEFAULT_CONTRAST 0x24
#endif

/* 1 = zamienia miejscami komendy 0xA6 i 0xA7 dla odwrotnej folii polaryzacyjnej */
#ifndef LCD_INVERT_POLARITY
#define LCD_INVERT_POLARITY 0
#endif

/* --- Parametry geometryczne matrycy --- */
#define LCD_WIDTH           128
#define LCD_HEIGHT          64
#define LCD_PAGES           8
#define LCD_EXTRA_COLS      4   /* Dopelnienie 128 -> 132 kolumny RAM ST7565 */

/* --- Makra pomocnicze komend i danych --- */
#define LCD_CMD(x)          lcd_write_byte((uint8_t)(x), 0U)
#define LCD_DATA(x)         lcd_write_byte((uint8_t)(x), 1U)

/* Glowny bufor ramki 1024 B (8 stron po 128 bajtow) */
static uint8_t framebuffer[LCD_PAGES][LCD_WIDTH];

/* Aktualny stan polaryzacji: 0 = tryb bazowy, 1 = tryb odwrocony */
static uint8_t gmg_is_inverted = 0U;

#if LCD_USE_DMA
/* Bufor tymczasowy 128 B uzywany jako zrodlo transferu DMA dla biezacej strony */
static uint8_t lcd_dma_buf[LCD_WIDTH];
#endif

/* Tablica glifow 5x7 (kazdy znak to 5 kolumn po 8 bitow, uzywane bity 0..6) */
static const uint8_t gmg_font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' (0) */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' (1) */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' (2) */
    {0x3E,0x41,0x41,0x41,0x22}, /* 'C' (3) */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' (4) */
    {0x7F,0x49,0x49,0x49,0x41}, /* 'E' (5) */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' (6) */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' (7) */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' (8) */
    {0x00,0x41,0x7F,0x41,0x00}, /* 'I' (9) */
    {0x20,0x40,0x41,0x3F,0x01}, /* 'J' (10) */
    {0x7F,0x08,0x14,0x22,0x41}, /* 'K' (11) */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' (12) */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' (13) */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' (14) */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' (15) */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' (16) */
    {0x3E,0x41,0x51,0x21,0x5E}, /* 'Q' (17) */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' (18) */
    {0x46,0x49,0x49,0x49,0x31}, /* 'S' (19) */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' (20) */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' (21) */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' (22) */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' (23) */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' (24) */
    {0x07,0x08,0x70,0x08,0x07}, /* 'Y' (25) */
    {0x61,0x51,0x49,0x45,0x43}, /* 'Z' (26) */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' (27) */
    {0x00,0x42,0x7F,0x40,0x00}, /* '1' (28) */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' (29) */
    {0x21,0x41,0x45,0x4B,0x31}, /* '3' (30) */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' (31) */
    {0x27,0x45,0x45,0x45,0x39}, /* '5' (32) */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' (33) */
    {0x01,0x71,0x09,0x05,0x03}, /* '7' (34) */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' (35) */
    {0x06,0x49,0x49,0x29,0x1E}, /* '9' (36) */
    {0x00,0x00,0x5F,0x00,0x00}, /* '!' (37) */
    {0x08,0x08,0x08,0x08,0x08}, /* '-' (38) */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' (39) */
    {0x14,0x7F,0x14,0x7F,0x14}, /* '#' (40) */
    {0x14,0x08,0x3E,0x08,0x14}, /* '*' (41) */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' (42) */
    {0x20,0x10,0x08,0x04,0x02}, /* '/' (43) */
    {0x08,0x08,0x3E,0x08,0x08}, /* '+' (44) */
    {0x00,0x00,0x22,0x14,0x08}, /* '>' (45) */
    {0x00,0x7F,0x41,0x41,0x00}, /* '[' (46) */
    {0x00,0x41,0x41,0x7F,0x00}, /* ']' (47) */
    {0x00,0x1C,0x22,0x41,0x00}, /* '(' (48) */
    {0x00,0x41,0x22,0x1C,0x00}, /* ')' (49) */
    {0x00,0x7F,0x7F,0x7F,0x00}, /* '|' (50) */
    {0x23,0x13,0x08,0x64,0x62}, /* '%' (51) */
    {0x00,0x00,0x14,0x22,0x41}, /* '<' (52) */
    {0x14,0x14,0x14,0x14,0x14}, /* '=' (53) */
    {0x2A,0x2A,0x2A,0x2A,0x2A}, /* triple bar / submenu - 1 px wyzej (54) */    
    {0x04,0x0E,0x14,0x14,0x7C}, /* return arrow / back (55) */
    {0x08,0x14,0x7F,0x14,0x08}, /* lightning bolt / power/HV (56) */
    {0x10,0x10,0x30,0x08,0x10}, /* NO contact / open contact -| |- (57) */
    {0x10,0x10,0x7F,0x10,0x10}, /* NC contact / closed contact -|/|- (58) */
    {0x7F,0x45,0x45,0x45,0x7B}, /* floppy disk / save (59) */
    {0x08,0x08,0x7F,0x2A,0x1C}, /* arrow up / increment (60) */
    {0x1C,0x2A,0x7F,0x08,0x08}, /* arrow down / decrement (61) */
    {0x3E,0x49,0x49,0x49,0x22}, /* gear / settings (62) */
    {0x0E,0x11,0x7F,0x11,0x0E}, /* pulse / signal / clock (63) */
    {0x1C,0x3E,0x7F,0x3E,0x1C}, /* play / run (64) */
    {0x7F,0x7F,0x00,0x7F,0x7F}, /* stop / pause bars (65) */
    {0x7C,0x12,0x11,0x12,0x7C}, /* warning / alert triangle (66) */
    {0x20,0x40,0x20,0x10,0x0C}  /* check / ok mark (67) */
};

/* ----------------------------------------------------------------------------
- Funkcja: gmg_char_to_glyph
- Opis: Mapuje pojedynczy znak / kod symbolu (w tym male litery zamieniane
-       na wielkie) na indeks w tablicy gmg_font5x7. Znaki nieobslugiwane
-       zwracaja 0 (spacja).
- ---------------------------------------------------------------------------- */
static uint8_t gmg_char_to_glyph(uint8_t c)
{
    if (c >= (uint8_t)'a' && c <= (uint8_t)'z')
    {
        c = (uint8_t)(c - (uint8_t)'a' + (uint8_t)'A');
    }
    if (c >= (uint8_t)'A' && c <= (uint8_t)'Z')
    {
        return (uint8_t)(1U + (uint8_t)(c - (uint8_t)'A'));
    }
    if (c >= (uint8_t)'0' && c <= (uint8_t)'9')
    {
        return (uint8_t)(27U + (uint8_t)(c - (uint8_t)'0'));
    }

    switch (c)
    {
        case (uint8_t)'!': return 37U;
        case (uint8_t)'-': return 38U;
        case (uint8_t)'.': return 39U;
        case (uint8_t)'#': return 40U;
        case (uint8_t)'*': return 41U;
        case (uint8_t)':': return 42U;
        case (uint8_t)'/': return 43U;
        case (uint8_t)'+': return 44U;
        case (uint8_t)'>': return 45U;
        case (uint8_t)'[': return 46U;
        case (uint8_t)']': return 47U;
        case (uint8_t)'(': return 48U;
        case (uint8_t)')': return 49U;
        case (uint8_t)'|': return 50U;
        case (uint8_t)'%': return 51U;
        case (uint8_t)'<': return 52U;
        case (uint8_t)'=': return 53U;

        /* Nowe symbole z konca gmg_font5x7 (54..67) */
        case 0x01U: return 54U; /* 3 kreski / podmenu */
        case 0x02U: return 55U; /* podwinieta strzalka / powrot */
        case 0x03U: return 56U; /* piorun */
        case 0x04U: return 57U; /* styk otwarty (NO) */
        case 0x05U: return 58U; /* styk zamkniety (NC) */
        case 0x06U: return 59U; /* dyskietka / zapis */
        case 0x07U: return 60U; /* strzalka w gore */
        case 0x08U: return 61U; /* strzalka w dol */
        case 0x09U: return 62U; /* zebatka / ustawienia */
        case 0x0AU: return 63U; /* impuls / przebieg */
        case 0x0BU: return 64U; /* play / start */
        case 0x0CU: return 65U; /* stop / pauza */
        case 0x0DU: return 66U; /* ostrzezenie */
        case 0x0EU: return 67U; /* ptaszek / OK */

        default:    return 0U;
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: gmg_spi_write_byte
 * Opis: Wysyla pojedynczy bajt przez skonfigurowany peryferium SPI
 *       (LCD_SPI_PERIPH), czekajac na gotowosc bufora nadawczego (TXE) oraz
 *       zakonczenie transmisji na linii (BSY).
 * ---------------------------------------------------------------------------- */
static void gmg_spi_write_byte(uint8_t b)
{
    while (!(LCD_SPI_PERIPH->STATR & SPI_STATR_TXE)) {}
    LCD_SPI_PERIPH->DATAR = b;
    while (LCD_SPI_PERIPH->STATR & SPI_STATR_BSY) {}
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_write_byte
 * Opis: Przesyla pojedyncza komende (is_data == 0) lub bajt danych
 *       (is_data == 1) do sterownika ST7565, sterujac linia RS oraz aktywnym
 *       stanem niskim linii CS.
 * ---------------------------------------------------------------------------- */
static void lcd_write_byte(uint8_t val, uint8_t is_data)
{
    funDigitalWrite(LCD_PIN_RS, is_data ? FUN_HIGH : FUN_LOW);
    funDigitalWrite(LCD_PIN_CS, FUN_LOW);
    gmg_spi_write_byte(val);
    funDigitalWrite(LCD_PIN_CS, FUN_HIGH);
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_gpio_init
 * Opis: Inicjalizuje zegary portow GPIO, AFIO oraz wybranego SPI, ustawia
 *       piny CS, RSE i RS jako wyjscia push-pull 50 MHz, a piny SCK i MOSI
 *       w trybie alternatywnym push-pull (0x0B). Konfiguruje SPI w trybie
 *       Master, Mode 3 (CPOL=1, CPHA=1) z programowym sterowaniem CS.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void lcd_gpio_init(void)
{
    RCC->APB2PCENR |= RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                      RCC_APB2Periph_AFIO  | LCD_SPI_CLOCK_EN;

    funPinMode(LCD_PIN_CS,  GPIO_Speed_50MHz | GPIO_CNF_OUT_PP);
    funPinMode(LCD_PIN_RSE, GPIO_Speed_50MHz | GPIO_CNF_OUT_PP);
    funPinMode(LCD_PIN_RS,  GPIO_Speed_50MHz | GPIO_CNF_OUT_PP);

    funPinMode(LCD_PIN_SCK,  0x0B);
    funPinMode(LCD_PIN_MOSI, 0x0B);

    funDigitalWrite(LCD_PIN_CS,  FUN_HIGH);
    funDigitalWrite(LCD_PIN_RSE, FUN_HIGH);
    funDigitalWrite(LCD_PIN_RS,  FUN_LOW);

    LCD_SPI_PERIPH->CTLR1 = SPI_CTLR1_MSTR |
                            SPI_CTLR1_BR_1 | SPI_CTLR1_BR_0 |
                            SPI_CTLR1_CPOL | SPI_CTLR1_CPHA |
                            SPI_CTLR1_SSM  | SPI_CTLR1_SSI;
    LCD_SPI_PERIPH->CTLR1 |= SPI_CTLR1_SPE;
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_dma_init
 * Opis: Gdy aktywne jest makro LCD_USE_DMA, wlacza taktowanie kontrolera
 *       DMA, konfiguruje wybrany kanal (adres docelowy DATAR wybranego SPI,
 *       inkrementacja pamieci MINC, kierunek z pamieci do peryferium DIR)
 *       oraz aktywuje zadania DMA po stronie nadajnika SPI (TXDMAEN).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void lcd_dma_init(void)
{
#if LCD_USE_DMA
    RCC->AHBPCENR |= LCD_DMA_CLOCK_EN;

    LCD_DMA_PERIPH_REG->CFGR  = 0;
    LCD_DMA_PERIPH_REG->CNTR  = 0;
    LCD_DMA_PERIPH_REG->PADDR = (uint32_t)&LCD_SPI_PERIPH->DATAR;
    LCD_DMA_PERIPH_REG->CFGR  = DMA_CFGR1_MINC | DMA_CFGR1_DIR;

    LCD_SPI_PERIPH->CTLR2 |= SPI_CTLR2_TXDMAEN;
#endif
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_set_page_col
 * Opis: Ustawia w sterowniku ST7565 adres strony (0..7) oraz kolumny
 *       (0..127) za pomoca trzech komend: Page Address (0xB0), wyzszej
 *       polowy kolumny (0x10) i nizszej polowy kolumny (0x00).
 * ---------------------------------------------------------------------------- */
static void lcd_set_page_col(uint8_t page, uint8_t col)
{
    col &= 0x7FU;
    LCD_CMD(0xB0U | (page & 0x07U));
    LCD_CMD(0x10U | ((col >> 4) & 0x0FU));
    LCD_CMD(0x00U | (col & 0x0FU));
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_set_polarity
 * Opis: Ustawia bezposrednio tryb polaryzacji wyswietlacza (0 = tryb bazowy,
 *       1 = tryb odwrocony), zapisuje stan w gmg_is_inverted i wysyla
 *       odpowiednia komende (0xA6 / 0xA7, z uwzglednieniem LCD_INVERT_POLARITY)
 *       do kontrolera ST7565 bez ponownego rysowania bufora w RAM.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void lcd_set_polarity(uint8_t inverse)
{
    gmg_is_inverted = inverse ? 1U : 0U;
#if LCD_INVERT_POLARITY
    LCD_CMD(gmg_is_inverted ? 0xA6U : 0xA7U);
#else
    LCD_CMD(gmg_is_inverted ? 0xA7U : 0xA6U);
#endif
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_toggle_polarity
 * Opis: Przelacza polaryzacje wyswietlacza na przeciwna do aktualnej
 *       (0 <-> 1) jednym wywolaniem i zwraca nowy stan (0 lub 1).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static inline uint8_t lcd_toggle_polarity(void)
{
    lcd_set_polarity(gmg_is_inverted ? 0U : 1U);
    return gmg_is_inverted;
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_get_polarity
 * Opis: Zwraca aktualnie ustawiony stan polaryzacji wyswietlacza
 *       (0 = tryb bazowy, 1 = tryb odwrocony).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static inline uint8_t lcd_get_polarity(void)
{
    return gmg_is_inverted;
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_set_contrast
 * Opis: Ustawia wartosc kontrastu elektronicznego EV (zakres 0..63) za
 *       pomoca komendy 0x81 oraz pojedynczego bajtu parametru.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static inline void lcd_set_contrast(uint8_t ev)
{
    LCD_CMD(0x81U);
    LCD_CMD((uint8_t)(ev & 0x3FU));
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_init
 * Opis: Wykonuje twardy reset linii RSE, sekwencje inicjalizacyjna wewnetrznej
 *       pompy napieciowej i regulatora ST7565 (bias 1/9, kierunek skanowania,
 *       booster/regulator/follower ON, kontrast), ustawia polaryzacje bazowa,
 *       linie startowa 0 i wlacza wyswietlacz (0xAF).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void lcd_init(void)
{
    funDigitalWrite(LCD_PIN_RSE, FUN_LOW);
    Delay_Ms(20);
    funDigitalWrite(LCD_PIN_RSE, FUN_HIGH);
    Delay_Ms(50);

    LCD_CMD(0xE2U); /* Soft reset */
    Delay_Ms(10);
    LCD_CMD(0xA2U); /* Bias 1/9 */
    LCD_CMD(0xA0U); /* ADC normal */
    LCD_CMD(0xC8U); /* COM scan reverse */
    LCD_CMD(0x2CU); Delay_Ms(20); /* Booster ON */
    LCD_CMD(0x2EU); Delay_Ms(20); /* Regulator ON */
    LCD_CMD(0x2FU); Delay_Ms(20); /* Follower ON */
    LCD_CMD(0x25U); /* Resistor ratio */
    lcd_set_contrast(LCD_DEFAULT_CONTRAST);
    LCD_CMD(0xA4U); /* Normal RAM display */
    lcd_set_polarity(1U); /* Domyslna polaryzacja bazowa */
    LCD_CMD(0x40U); /* Start line = 0 */
    LCD_CMD(0xAFU); /* Display ON */
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_clear
 * Opis: Czysci caly bufor ekranowy 1024 B w RAM, zerujac wszystkie strony
 *       i kolumny (wartosc 0x00).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_clear(void)
{
    for (uint8_t p = 0; p < LCD_PAGES; p++)
    {
        for (uint8_t x = 0; x < LCD_WIDTH; x++)
        {
            framebuffer[p][x] = 0x00U;
        }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_fill
 * Opis: Wypelnia caly bufor ekranowy 1024 B w RAM zadanym bajtem wzorca
 *       (np. 0xFF = wszystkie piksele zapalone, 0xAA / 0x55 = pasy/test).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_fill(uint8_t pattern)
{
    for (uint8_t p = 0; p < LCD_PAGES; p++)
    {
        for (uint8_t x = 0; x < LCD_WIDTH; x++)
        {
            framebuffer[p][x] = pattern;
        }
    }
}



/* ----------------------------------------------------------------------------
 * Funkcja: fb_set_pixel
 * Opis: Zapala pojedynczy piksel o wspolrzednych (x, y) w buforze RAM,
 *       ignorujac bezpiecznie punkty spoza obszaru 128x64.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static inline void fb_set_pixel(int16_t x, int16_t y)
{
    if ((uint16_t)x >= LCD_WIDTH || (uint16_t)y >= LCD_HEIGHT) return;
    framebuffer[(uint8_t)(y >> 3)][(uint8_t)x] |= (uint8_t)(1U << (y & 7));
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_clear_pixel
 * Opis: Gasi pojedynczy piksel o wspolrzednych (x, y) w buforze RAM,
 *       ignorujac bezpiecznie punkty spoza obszaru 128x64.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static inline void fb_clear_pixel(int16_t x, int16_t y)
{
    if ((uint16_t)x >= LCD_WIDTH || (uint16_t)y >= LCD_HEIGHT) return;
    framebuffer[(uint8_t)(y >> 3)][(uint8_t)x] &= (uint8_t)~(1U << (y & 7));
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_hline
 * Opis: Rysuje poziomy odcinek pomiedzy x0 a x1 na wysokosci y, automatycznie
 *       porzadkujac kolejnosc wspolrzednych x0 i x1.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_hline(int16_t x0, int16_t x1, int16_t y)
{
    if (x0 > x1)
    {
        int16_t tmp = x0;
        x0 = x1;
        x1 = tmp;
    }
    for (int16_t x = x0; x <= x1; x++)
    {
        fb_set_pixel(x, y);
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_vline
 * Opis: Szybko rysuje pionowy odcinek w kolumnie x miedzy y0 a y1,
 *       automatycznie porzadkujac kolejnosc wspolrzednych y0 i y1.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_vline(int16_t x, int16_t y0, int16_t y1)
{
    if (y0 > y1)
    {
        int16_t tmp = y0;
        y0 = y1;
        y1 = tmp;
    }
    for (int16_t y = y0; y <= y1; y++)
    {
        fb_set_pixel(x, y);
    }
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_fill_grid
- Opis: Rysuje po calym ekranie 128x64 siatke linii poziomych i pionowych
-       co zadany krok spacing (np. 8 lub 16 px). Czysci bufor przed rysowaniem.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_fill_grid(uint8_t spacing)
{
    if (spacing < 2U) spacing = 8U;
    fb_clear();

    for (uint16_t y = 0U; y < (uint16_t)LCD_HEIGHT; y += (uint16_t)spacing)
    {
        fb_draw_hline(0, (int16_t)(LCD_WIDTH - 1), (int16_t)y);
    }
    for (uint16_t x = 0U; x < (uint16_t)LCD_WIDTH; x += (uint16_t)spacing)
    {
        fb_draw_vline((int16_t)x, 0, (int16_t)(LCD_HEIGHT - 1));
    }
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_fill_stripes
- Opis: Wypelnia caly ekran 128x64 naprzemiennymi pasami o szerokosci stripe_w
-       pikseli. vertical == 0 -> pasy poziome, vertical != 0 -> pasy pionowe.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_fill_stripes(uint8_t stripe_w, uint8_t vertical)
{
    if (stripe_w == 0U) stripe_w = 1U;
    fb_clear();

    if (vertical == 0U)
    {
        for (uint16_t y = 0U; y < (uint16_t)LCD_HEIGHT; y++)
        {
            if (((y / (uint16_t)stripe_w) & 1U) == 0U)
            {
                fb_draw_hline(0, (int16_t)(LCD_WIDTH - 1), (int16_t)y);
            }
        }
    }
    else
    {
        for (uint16_t x = 0U; x < (uint16_t)LCD_WIDTH; x++)
        {
            if (((x / (uint16_t)stripe_w) & 1U) == 0U)
            {
                fb_draw_vline((int16_t)x, 0, (int16_t)(LCD_HEIGHT - 1));
            }
        }
    }
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_fill_checker
- Opis: Wypelnia caly bufor 128x64 szachownica o boku kafelka block_size
-       (np. block_size == 3 daje szachownice 3x3 px).
- ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_fill_checker(uint8_t block_size)
{
    if (block_size == 0U) block_size = 3U;
    fb_clear();

    for (uint16_t y = 0U; y < (uint16_t)LCD_HEIGHT; y++)
    {
        uint8_t by = (uint8_t)((y / (uint16_t)block_size) & 1U);
        for (uint16_t x = 0U; x < (uint16_t)LCD_WIDTH; x++)
        {
            uint8_t bx = (uint8_t)((x / (uint16_t)block_size) & 1U);
            if ((bx ^ by) == 0U)
            {
                fb_set_pixel((int16_t)x, (int16_t)y);
            }
        }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_dashed_hline
 * Opis: Rysuje pozioma linie przerywana na wysokosci y pomiedzy x0 a x1
 *       o dlugosci odcinka dash_len (w pikselach, odstep rowny dash_len).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_dashed_hline(int16_t x0, int16_t x1, int16_t y,
                                            int16_t dash_len)
{
    if (dash_len <= 0) dash_len = 2;
    if (x0 > x1)
    {
        int16_t tmp = x0;
        x0 = x1;
        x1 = tmp;
    }
    int16_t step = dash_len * 2;
    for (int16_t x = x0; x <= x1; x += step)
    {
        int16_t end_x = x + dash_len - 1;
        if (end_x > x1) end_x = x1;
        fb_draw_hline(x, end_x, y);
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_dashed_vline
 * Opis: Rysuje pionowa linie przerywana w kolumnie x miedzy y0 a y1
 *       o dlugosci odcinka dash_len (w pikselach, odstep rowny dash_len).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_dashed_vline(int16_t x, int16_t y0, int16_t y1,
                                            int16_t dash_len)
{
    if (dash_len <= 0) dash_len = 2;
    if (y0 > y1)
    {
        int16_t tmp = y0;
        y0 = y1;
        y1 = tmp;
    }
    int16_t step = dash_len * 2;
    for (int16_t y = y0; y <= y1; y += step)
    {
        int16_t end_y = y + dash_len - 1;
        if (end_y > y1) end_y = y1;
        fb_draw_vline(x, y, end_y);
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_line
 * Opis: Rysuje dowolny odcinek miedzy (x0, y0) a (x1, y1) z uzyciem
 *       calkowitoliczbowego algorytmu Bresenhama (bez obliczen zmiennoprzecinkowych).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    int16_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = dx + dy;

    while (1)
    {
        fb_set_pixel(x0, y0);
        if (x0 == x1 && y0 == y1) break;
        int16_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_rect
 * Opis: Rysuje pusty prostokat (ramke) o lewym gornym rogu (x0, y0),
 *       szerokosci w oraz wysokosci h.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_rect(int16_t x0, int16_t y0, int16_t w, int16_t h)
{
    if (w <= 0 || h <= 0) return;
    fb_draw_hline(x0, x0 + w - 1, y0);
    fb_draw_hline(x0, x0 + w - 1, y0 + h - 1);
    for (int16_t y = y0; y < y0 + h; y++)
    {
        fb_set_pixel(x0, y);
        fb_set_pixel(x0 + w - 1, y);
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_fill_rect
 * Opis: Rysuje pelny (wypelniony) prostokat o lewym gornym rogu (x0, y0),
 *       szerokosci w oraz wysokosci h.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_fill_rect(int16_t x0, int16_t y0, int16_t w, int16_t h)
{
    if (w <= 0 || h <= 0) return;
    for (int16_t y = y0; y < y0 + h; y++)
    {
        fb_draw_hline(x0, x0 + w - 1, y);
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_clear_rect
 * Opis: Czysci (gasi piksele) prostokatny obszar o lewym gornym rogu (x0, y0),
 *       szerokosci w oraz wysokosci h bez zerowania reszty bufora.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_clear_rect(int16_t x0, int16_t y0, int16_t w, int16_t h)
{
    if (w <= 0 || h <= 0) return;
    for (int16_t y = y0; y < y0 + h; y++)
    {
        for (int16_t x = x0; x < x0 + w; x++)
        {
            fb_clear_pixel(x, y);
        }
    }
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_invert_rect
- Opis: Odwraca stan pikseli (XOR) w prostokatnym obszarze o lewym gornym
-       rogu (x0, y0), szerokosci w i wysokosci h, bezpiecznie przycinajac
-       wspolrzedne do granic matrycy 128x64.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_invert_rect(int16_t x0, int16_t y0, int16_t w, int16_t h)
{
    if (w <= 0 || h <= 0) return;

    int16_t x1 = (int16_t)(x0 + w - 1);
    int16_t y1 = (int16_t)(y0 + h - 1);

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= (int16_t)LCD_WIDTH)  x1 = (int16_t)(LCD_WIDTH - 1);
    if (y1 >= (int16_t)LCD_HEIGHT) y1 = (int16_t)(LCD_HEIGHT - 1);

    if (x0 > x1 || y0 > y1) return;

    for (int16_t y = y0; y <= y1; y++)
    {
        uint8_t page = (uint8_t)(y >> 3);
        uint8_t mask = (uint8_t)(1U << (y & 7));
        for (int16_t x = x0; x <= x1; x++)
        {
            framebuffer[page][(uint8_t)x] ^= mask;
        }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_round_rect
 * Opis: Rysuje prostokat o lewym gornym rogu (x0, y0), szerokosci w i
 *       wysokosci h ze scietymi/zaokraglonymi rogami o promieniu r.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_round_rect(int16_t x0, int16_t y0, int16_t w,
                                          int16_t h, int16_t r)
{
    if (w <= 0 || h <= 0) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    fb_draw_hline(x0 + r, x0 + w - 1 - r, y0);
    fb_draw_hline(x0 + r, x0 + w - 1 - r, y0 + h - 1);
    fb_draw_vline(x0, y0 + r, y0 + h - 1 - r);
    fb_draw_vline(x0 + w - 1, y0 + r, y0 + h - 1 - r);

    if (r > 0)
    {
        int16_t x = 0;
        int16_t y = r;
        int16_t d = 3 - 2 * r;
        while (x <= y)
        {
            fb_set_pixel(x0 + r - x, y0 + r - y);
            fb_set_pixel(x0 + r - y, y0 + r - x);

            fb_set_pixel(x0 + w - 1 - r + x, y0 + r - y);
            fb_set_pixel(x0 + w - 1 - r + y, y0 + r - x);

            fb_set_pixel(x0 + r - x, y0 + h - 1 - r + y);
            fb_set_pixel(x0 + r - y, y0 + h - 1 - r + x);

            fb_set_pixel(x0 + w - 1 - r + x, y0 + h - 1 - r + y);
            fb_set_pixel(x0 + w - 1 - r + y, y0 + h - 1 - r + x);

            if (d < 0)
            {
                d = d + 4 * x + 6;
            }
            else
            {
                d = d + 4 * (x - y) + 10;
                y--;
            }
            x++;
        }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_circle
 * Opis: Rysuje okrag o srodku (cx, cy) i promieniu r calkowitoliczbowym
 *       algorytmem punktu srodkowego z wykorzystaniem symetrii 8 oktantow.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_circle(int16_t cx, int16_t cy, int16_t r)
{
    if (r <= 0) return;
    int16_t x = 0;
    int16_t y = r;
    int16_t d = 3 - 2 * r;

    while (x <= y)
    {
        fb_set_pixel(cx + x, cy + y);
        fb_set_pixel(cx - x, cy + y);
        fb_set_pixel(cx + x, cy - y);
        fb_set_pixel(cx - x, cy - y);
        fb_set_pixel(cx + y, cy + x);
        fb_set_pixel(cx - y, cy + x);
        fb_set_pixel(cx + y, cy - x);
        fb_set_pixel(cx - y, cy - x);

        if (d < 0)
        {
            d = d + 4 * x + 6;
        }
        else
        {
            d = d + 4 * (x - y) + 10;
            y--;
        }
        x++;
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_fill_circle
 * Opis: Rysuje pelne (wypelnione) kolo o srodku (cx, cy) i promieniu r
 *       calkowitoliczbowym algorytmem punktu srodkowego.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_fill_circle(int16_t cx, int16_t cy, int16_t r)
{
    if (r <= 0) return;
    int16_t x = 0;
    int16_t y = r;
    int16_t d = 3 - 2 * r;

    while (x <= y)
    {
        fb_draw_hline(cx - x, cx + x, cy + y);
        fb_draw_hline(cx - x, cx + x, cy - y);
        fb_draw_hline(cx - y, cx + y, cy + x);
        fb_draw_hline(cx - y, cx + y, cy - x);

        if (d < 0)
        {
            d = d + 4 * x + 6;
        }
        else
        {
            d = d + 4 * (x - y) + 10;
            y--;
        }
        x++;
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_triangle
 * Opis: Rysuje obrys trojkata o wierzcholkach (x0, y0), (x1, y1) i (x2, y2).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_triangle(int16_t x0, int16_t y0,
                                        int16_t x1, int16_t y1,
                                        int16_t x2, int16_t y2)
{
    fb_draw_line(x0, y0, x1, y1);
    fb_draw_line(x1, y1, x2, y2);
    fb_draw_line(x2, y2, x0, y0);
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_fill_triangle
 * Opis: Rysuje pelny (wypelniony) trojkat o wierzcholkach (x0, y0),
 *       (x1, y1) i (x2, y2) z uzyciem calkowitoliczbowej interpolacji
 *       krawedzi wzdluz osi Y.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_fill_triangle(int16_t x0, int16_t y0,
                                        int16_t x1, int16_t y1,
                                        int16_t x2, int16_t y2)
{
    int16_t t;
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }

    if (y0 == y2)
    {
        int16_t min_x = x0;
        int16_t max_x = x0;
        if (x1 < min_x) min_x = x1;
        if (x2 < min_x) min_x = x2;
        if (x1 > max_x) max_x = x1;
        if (x2 > max_x) max_x = x2;
        fb_draw_hline(min_x, max_x, y0);
        return;
    }

    int16_t dy02 = y2 - y0;
    for (int16_t y = y0; y <= y2; y++)
    {
        int32_t ax = (int32_t)x0 + ((int32_t)(x2 - x0) * (int32_t)(y - y0)) / dy02;
        int32_t bx;
        if (y <= y1 && y1 != y0)
        {
            bx = (int32_t)x0 + ((int32_t)(x1 - x0) * (int32_t)(y - y0)) / (y1 - y0);
        }
        else if (y2 != y1)
        {
            bx = (int32_t)x1 + ((int32_t)(x2 - x1) * (int32_t)(y - y1)) / (y2 - y1);
        }
        else
        {
            bx = x1;
        }
        fb_draw_hline((int16_t)ax, (int16_t)bx, y);
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_led
 * Opis: Rysuje symbol wskaznika/diody o srodku (cx, cy) i promieniu r.
 *       Gdy parametr on != 0, wypelnia wnetrze wskaznika, co ulatwia czytelny
 *       odczyt stanow logicznych i kanalow na matrycy 128x64.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_led(int16_t cx, int16_t cy, int16_t r, uint8_t on)
{
    if (r < 2) return;
    fb_draw_hline(cx - r + 1, cx + r - 1, cy - r);
    fb_draw_hline(cx - r + 1, cx + r - 1, cy + r);
    for (int16_t y = cy - r + 1; y <= cy + r - 1; y++)
    {
        fb_set_pixel(cx - r, y);
        fb_set_pixel(cx + r, y);
    }

    if (on)
    {
        fb_fill_rect(cx - r + 2, cy - r + 2, (r * 2) - 3, (r * 2) - 3);
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_progress_bar
 * Opis: Rysuje pasek postepu z obramowaniem o lewym gornym rogu (x0, y0),
 *       szerokosci w oraz wysokosci h, wypelniony proporcjonalnie dla
 *       wartosci percent z zakresu 0..100 (wartosci spoza zakresu sa przycinane).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_progress_bar(int16_t x0, int16_t y0,
                                              int16_t w, int16_t h,
                                              uint8_t percent)
{
    if (w < 4 || h < 4) return;
    if (percent > 100U) percent = 100U;

    fb_draw_rect(x0, y0, w, h);

    int16_t inner_w = w - 4;
    int16_t inner_h = h - 4;
    int32_t fill_w = ((int32_t)inner_w * (int32_t)percent) / 100L;

    if (fill_w > 0)
    {
        fb_fill_rect(x0 + 2, y0 + 2, (int16_t)fill_w, inner_h);
    }
}



/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_bitmap
 * Opis: Rysuje monochromatyczna bitmape z tablicy bitmap (format poziomy,
 *       wiersz po wierszu, MSB po lewej stronie w kazdym bajcie) o wymiarach
 *       w x h rozpoczynajac od (x0, y0).
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_bitmap(int16_t x0, int16_t y0,
                                      int16_t w, int16_t h,
                                      const uint8_t *bitmap)
{
    if (w <= 0 || h <= 0 || bitmap == 0) return;

    int16_t row_bytes = (w + 7) / 8;
    for (int16_t row = 0; row < h; row++)
    {
        for (int16_t col = 0; col < w; col++)
        {
            uint8_t byte_val = bitmap[(row * row_bytes) + (col >> 3)];
            if (byte_val & (uint8_t)(0x80U >> (col & 7)))
            {
                fb_set_pixel(x0 + col, y0 + row);
            }
        }
    }
}

/* Poziomy prostokat podzielony na 4 segmenty z wypelnionym klockiem odbijajacym sie
 * od bocznych scianek (sekwencja: 0 -> 1 -> 2 -> 3 -> 2 -> 1 -> 0).
 * cell_w: szerokosc pojedynczego segmentu w pikselach (np. 4 lub 5 -> calosc 21 lub 25 px).
 * h: wysokosc calkowita prostokata (min. 5 px, np. 7 lub 9 px).
 * step: rosnacy licznik klatek.
 */
GMG_UNUSED static inline void fb_draw_pingpong_bar4(int16_t x, int16_t y, uint8_t cell_w, uint8_t h, uint8_t step)
{
    if (cell_w < 2U) cell_w = 2U;
    if (h < 5U) h = 5U;

    uint8_t total_w = (uint8_t)(4U * cell_w + 5U);

    /* 1. Poziome krawedzie (gora i dol) */
    for (uint8_t i = 0; i < total_w; i++) {
        int16_t xi = (int16_t)(x + (int16_t)i);
        fb_set_pixel(xi, y);
        fb_set_pixel(xi, (int16_t)(y + (int16_t)h - 1));
    }

    /* 2. Pionowe scianki (zewnetrzne + 3 przegrody wewnetrzne) */
    for (uint8_t k = 0; k <= 4U; k++) {
        int16_t vx = (int16_t)(x + (int16_t)(k * (cell_w + 1U)));
        for (uint8_t dy = 1U; dy < (uint8_t)(h - 1U); dy++) {
            fb_set_pixel(vx, (int16_t)(y + (int16_t)dy));
        }
    }

    /* 3. Indeks aktywnej komory w cyklu ping-pong (0..5 -> 0,1,2,3,2,1) */
    uint8_t phase = (uint8_t)(step % 6U);
    uint8_t active_cell = (phase <= 3U) ? phase : (uint8_t)(6U - phase);

    /* 4. Wypelnienie aktywnej komory */
    int16_t cx = (int16_t)(x + 1 + (int16_t)(active_cell * (cell_w + 1U)));
    for (uint8_t dy = 1U; dy < (uint8_t)(h - 1U); dy++) {
        for (uint8_t dx = 0; dx < cell_w; dx++) {
            fb_set_pixel((int16_t)(cx + (int16_t)dx), (int16_t)(y + (int16_t)dy));
        }
    }
}

/* Kwadrat podzielony krzyzem na 4 cwiartki - zawsze jedna cwiartka wypelniona.
 * size: najlepiej nieparzysty (np. 9, 11, 13) dla symetrycznego krzyza 1 px.
 * step: licznik klatek (0..3, wewnetrznie maskowany & 3U).
 */
GMG_UNUSED static inline void fb_draw_quad_spinner(int16_t x, int16_t y, uint8_t size, uint8_t step)
{
    if (size < 5U) size = 5U;
    if ((size & 1U) == 0U) size--; /* wymus nieparzysty rozmiar dla rownego srodka */

    uint8_t half = size >> 1;
    uint8_t q = step & 3U;

    /* 1. Zewnetrzna ramka oraz srodkowy krzyz dzielacy na 4 cwiartki */
    for (uint8_t i = 0; i < size; i++) {
        int16_t xi = (int16_t)(x + (int16_t)i);
        int16_t yi = (int16_t)(y + (int16_t)i);

        fb_set_pixel(xi, y);                                      /* gora */
        fb_set_pixel(xi, (int16_t)(y + (int16_t)size - 1));      /* dol */
        fb_set_pixel(x, yi);                                      /* lewa */
        fb_set_pixel((int16_t)(x + (int16_t)size - 1), yi);      /* prawa */

        fb_set_pixel(xi, (int16_t)(y + (int16_t)half));          /* poziom krzyza */
        fb_set_pixel((int16_t)(x + (int16_t)half), yi);          /* pion krzyza */
    }

    /* 2. Poczatek aktywnej cwiartki (zgodnie z ruchem wskazowek zegara) */
    int16_t qx = (int16_t)(x + ((q == 1U || q == 2U) ? (int16_t)(half + 1U) : 1));
    int16_t qy = (int16_t)(y + ((q == 2U || q == 3U) ? (int16_t)(half + 1U) : 1));
    uint8_t q_span = (uint8_t)(half - 1U);

    /* 3. Wypelnienie aktywnej cwiartki */
    for (uint8_t dy = 0; dy < q_span; dy++) {
        for (uint8_t dx = 0; dx < q_span; dx++) {
            fb_set_pixel((int16_t)(qx + (int16_t)dx), (int16_t)(qy + (int16_t)dy));
        }
    }
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_draw_analog_gauge
- Opis: Rysuje polokragly wskaznik wskazowkowy na ekranie 128x64 ze srodkiem
-       w (cx, cy) i promieniem `r` dla wartosci `percent` (0..100%).
-         ticks    : liczba kresek podzialki na luku (np. 4..10).
-         needle_w : grubosc wskazowki (1 = pojedyncza linia, >= 2 = pogrubiona).
- ---------------------------------------------------------------------------- */
static int16_t gmg_sin_deg_m90_p90(int16_t deg)
{
    /* Tablica sin(deg) * 127 dla deg = -90, -80, ..., 0, ..., +80, +90 (krok 10 deg) */
    static const int8_t sin_lut[19] = {
        -127, -125, -119, -110,  -97,  -82,  -64,  -43,  -22,
           0,
          22,   43,   64,   82,   97,  110,  119,  125,  127
    };

    if (deg <= -90) return -127;
    if (deg >=  90) return  127;

    int16_t shifted = (int16_t)(deg + 90); /* 0..180 */
    uint8_t idx = (uint8_t)(shifted / 10);
    int16_t rem = (int16_t)(shifted % 10);

    if (idx >= 18U) return sin_lut[18];

    int16_t a = (int16_t)sin_lut[idx];
    int16_t b = (int16_t)sin_lut[idx + 1U];
    return (int16_t)(a + (((b - a) * rem) / 10));
}

GMG_UNUSED static void fb_draw_analog_gauge(int16_t cx, int16_t cy, int16_t r,
                                          uint8_t percent, uint8_t ticks,
                                          uint8_t needle_w)
{
    if (r < 8) return;
    if (percent > 100U) percent = 100U;

    /* Luk zewnetrzny tarczy (-90..+90 deg) */
    int16_t prev_x = 0;
    int16_t prev_y = 0;
    for (int16_t deg = -90; deg <= 90; deg += 5)
    {
        int16_t sx = gmg_sin_deg_m90_p90(deg);
        int16_t cy_cos = gmg_sin_deg_m90_p90((int16_t)(90 - (deg < 0 ? -deg : deg)));

        int16_t px = (int16_t)(cx + ((sx * r) / 127));
        int16_t py = (int16_t)(cy - ((cy_cos * r) / 127));

        if (deg == -90)
        {
            fb_set_pixel(px, py);
        }
        else
        {
            fb_draw_line(prev_x, prev_y, px, py);
        }
        prev_x = px;
        prev_y = py;
    }

    /* Kreski podzialki wzdloz luku */
    if (ticks > 0U)
    {
        int16_t r_in = (int16_t)(r - 5);
        if (r_in < 2) r_in = 2;

        for (uint8_t i = 0U; i <= ticks; i++)
        {
            int16_t deg = (int16_t)(-90 + (((int32_t)i * 180) / (int32_t)ticks));
            int16_t sx = gmg_sin_deg_m90_p90(deg);
            int16_t cy_cos = gmg_sin_deg_m90_p90((int16_t)(90 - (deg < 0 ? -deg : deg)));

            int16_t x_out = (int16_t)(cx + ((sx * r) / 127));
            int16_t y_out = (int16_t)(cy - ((cy_cos * r) / 127));
            int16_t x_in  = (int16_t)(cx + ((sx * r_in) / 127));
            int16_t y_in  = (int16_t)(cy - ((cy_cos * r_in) / 127));

            fb_draw_line(x_in, y_in, x_out, y_out);
        }
    }

    /* Wskazowka dla percent (0..100%) */
    int16_t deg_val = (int16_t)(-90 + (((int16_t)percent * 9) / 5));
    int16_t sx_n = gmg_sin_deg_m90_p90(deg_val);
    int16_t cy_n = gmg_sin_deg_m90_p90((int16_t)(90 - (deg_val < 0 ? -deg_val : deg_val)));

    int16_t r_tip = (int16_t)(r - 2);
    if (r_tip < 3) r_tip = 3;

    int16_t tip_x = (int16_t)(cx + ((sx_n * r_tip) / 127));
    int16_t tip_y = (int16_t)(cy - ((cy_n * r_tip) / 127));

    fb_draw_line(cx, cy, tip_x, tip_y);
    if (needle_w >= 2U)
    {
        fb_draw_line((int16_t)(cx + 1), cy, (int16_t)(tip_x + 1), tip_y);
        fb_draw_line(cx, (int16_t)(cy + 1), tip_x, (int16_t)(tip_y + 1));
    }

    /* Os obrotu wskazowki */
    fb_fill_circle(cx, cy, 2);
}


/* ----------------------------------------------------------------------------
- Funkcja: fb_draw_vu_meter
- Opis: Rysuje poziomy wskaznik poziomu (VU-meter) od (x0, y0) o rozmiarze
-       (w, h) dla wartosci `val` w zakresie 0..max_val.
-         ticks    : liczba pionowych kresek podzialki wewnatrz slupka (0=brak).
-         peak_val : wartosc szczytowa (0..max_val) rysowana jako pionowa
-                    kreska; wartosc < 0 wylacza znacznik szczytu.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_vu_meter(int16_t x0, int16_t y0, int16_t w, int16_t h,
                                        int32_t val, int32_t max_val,
                                        uint8_t ticks, int32_t peak_val)
{
    if (w < 4 || h < 4) return;
    if (max_val <= 0) max_val = 1;

    if (val < 0) val = 0;
    if (val > max_val) val = max_val;

    fb_draw_rect(x0, y0, w, h);

    int16_t inner_w = (int16_t)(w - 2);
    int16_t inner_h = (int16_t)(h - 2);
    if (inner_w <= 0 || inner_h <= 0) return;

    int32_t fill_w = (val * (int32_t)inner_w) / max_val;
    if (fill_w > 0)
    {
        fb_fill_rect((int16_t)(x0 + 1), (int16_t)(y0 + 1), (int16_t)fill_w, inner_h);
    }

    /* Podzialki wewnatrz pola: gasimy piksele w slupku, zeby bylo widac kreski */
    if (ticks > 0U && inner_w > 2)
    {
        for (uint8_t t = 1U; t <= ticks; t++)
        {
            int16_t tx = (int16_t)(x0 + 1 + (((int32_t)t * (int32_t)inner_w) / (int32_t)(ticks + 1U)));
            int16_t ty0 = (int16_t)(y0 + 1);
            int16_t ty1 = (int16_t)(y0 + h - 2);
            for (int16_t py = ty0; py <= ty1; py++)
            {
                if (((int32_t)(tx - (x0 + 1))) < fill_w)
                {
                    fb_clear_pixel(tx, py);
                }
                else
                {
                    fb_set_pixel(tx, py);
                }
            }
        }
    }

    /* Znacznik wartosci szczytowej (peak hold) */
    if (peak_val >= 0)
    {
        if (peak_val > max_val) peak_val = max_val;
        int16_t px = (int16_t)(x0 + 1 + ((peak_val * (int32_t)(inner_w - 1)) / max_val));
        fb_draw_vline(px, (int16_t)(y0 + 1), (int16_t)(y0 + h - 2));
    }
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_draw_trend
- Opis: Rysuje mini-wykres historii (trend) od (x0, y0) o rozmiarze (w, h)
-       z tablicy `samples` o dlugosci `count` (wartosci 0..max_val).
-         style == 0 : linia lamana laczaca kolejne probki.
-         style != 0 : slupki pionowe od dolu wykresu.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_trend(int16_t x0, int16_t y0, int16_t w, int16_t h,
                                     const uint8_t *samples, uint16_t count,
                                     uint8_t max_val, uint8_t style)
{
    if (w < 3 || h < 3 || samples == 0 || count == 0U) return;
    if (max_val == 0U) max_val = 1U;

    int16_t bottom_y = (int16_t)(y0 + h - 1);
    int16_t span_h   = (int16_t)(h - 1);
    uint16_t n_pts   = (count > (uint16_t)w) ? (uint16_t)w : count;

    int16_t prev_x = x0;
    int16_t prev_y = bottom_y;

    for (uint16_t i = 0U; i < n_pts; i++)
    {
        uint8_t s = samples[i];
        if (s > max_val) s = max_val;

        int16_t px = (n_pts > 1U)
                     ? (int16_t)(x0 + (((int32_t)i * (int32_t)(w - 1)) / (int32_t)(n_pts - 1U)))
                     : x0;
        int16_t py = (int16_t)(bottom_y - (((int32_t)s * (int32_t)span_h) / (int32_t)max_val));

        if (style != 0U)
        {
            if (py <= bottom_y)
            {
                fb_draw_vline(px, py, bottom_y);
            }
        }
        else
        {
            if (i == 0U)
            {
                fb_set_pixel(px, py);
            }
            else
            {
                fb_draw_line(prev_x, prev_y, px, py);
            }
            prev_x = px;
            prev_y = py;
        }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_text_scaled
 * Opis: Wypisuje lancuch znakow s rozpoczynajac od (x0, y0) z wykorzystaniem
 *       czcionki 5x7 oraz niezaleznym skalowaniem szerokosci (sx) i wysokosci
 *       (sy). Kazdy znak zajmuje (5 * sx) px szerokosci i (7 * sy) px wysokosci,
 *       a kursor przesuwa sie co (6 * sx) px.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_text_scaled(int16_t x0, int16_t y0, const char *s,
                                           uint8_t sx, uint8_t sy)
{
    if (s == 0) return;
    if (sx == 0U) sx = 1U;
    if (sy == 0U) sy = 1U;

    int16_t cx = x0;
    const int16_t advance = (int16_t)(6U * sx);

    for (uint16_t i = 0; s[i] != '\0'; i++)
    {
        if (cx + (int16_t)(5U * sx) >= 0 && cx < LCD_WIDTH)
        {
            uint8_t glyph = gmg_char_to_glyph(s[i]);
            for (uint8_t col = 0; col < 5U; col++)
            {
                uint8_t bits = gmg_font5x7[glyph][col];
                for (uint8_t row = 0; row < 7U; row++)
                {
                    if (bits & (1U << row))
                    {
                        for (uint8_t dx = 0; dx < sx; dx++)
                        {
                            for (uint8_t dy = 0; dy < sy; dy++)
                            {
                                fb_set_pixel(cx + (int16_t)(col * sx + dx),
                                             y0 + (int16_t)(row * sy + dy));
                            }
                        }
                    }
                }
            }
        }
        cx += advance;
    }
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_draw_bits8
- Opis: Rysuje rzad 8 wskaznikow bitowych (0/1) dla bajtu `bits` od pozycji
-       (x0, y0).
-   cell_w    : szerokosc pojedynczego pola bitu w pikselach (zalecane 9..14).
-   h         : wysokosc pojedynczego pola bitu w pikselach (zalecane 7..13).
-   gap       : odstep w pikselach miedzy polami bitow (np. 1..3).
-   bits      : wartosc 8-bitowa (bit 0 = 0x01 .. bit 7 = 0x80).
-   msb_first : 0 = od lewej bit 0..7 (LSB first), != 0 = od lewej bit 7..0.
-   show_idx  : != 0 rysuje numer bitu (0..7 lub 7..0) nad kazdym polem.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_bits8(int16_t x0, int16_t y0,
                                     uint8_t cell_w, uint8_t h, uint8_t gap,
                                     uint8_t bits, uint8_t msb_first,
                                     uint8_t show_idx)
{
    if (cell_w < 4U) cell_w = 4U;
    if (h < 4U)      h = 4U;

    int16_t box_y = y0;

    if (show_idx != 0U)
    {
        box_y = (int16_t)(y0 + 9);
        for (uint8_t i = 0U; i < 8U; i++)
        {
            uint8_t bit_num = (msb_first != 0U) ? (uint8_t)(7U - i) : i;
            char ch[2];
            ch[0] = (char)('0' + bit_num);
            ch[1] = '\0';

            int16_t cell_x = (int16_t)(x0 + (int16_t)(i * (uint8_t)(cell_w + gap)));
            int16_t lbl_x  = (int16_t)(cell_x + (((int16_t)cell_w - 5) / 2));
            fb_draw_text_scaled(lbl_x, y0, ch, 1U, 1U);
        }
    }

    for (uint8_t i = 0U; i < 8U; i++)
    {
        uint8_t bit_num = (msb_first != 0U) ? (uint8_t)(7U - i) : i;
        uint8_t is_on   = (uint8_t)((bits >> bit_num) & 1U);
        int16_t cell_x  = (int16_t)(x0 + (int16_t)(i * (uint8_t)(cell_w + gap)));

        fb_draw_rect(cell_x, box_y, (int16_t)cell_w, (int16_t)h);

        if (is_on != 0U && cell_w >= 4U && h >= 4U)
        {
            fb_fill_rect((int16_t)(cell_x + 2),
                         (int16_t)(box_y + 2),
                         (int16_t)(cell_w - 4),
                         (int16_t)(h - 4));
        }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_text_centered
 * Opis: Wypisuje lancuch znakow s wyscrodkowany w poziomie wzgledem calego
 *       ekranu (128 px) na wysokosci y0 ze skalowaniem sx i sy.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_text_centered(int16_t y0, const char *s,
                                             uint8_t sx, uint8_t sy)
{
    if (s == 0) return;
    if (sx == 0U) sx = 1U;

    uint16_t len = 0U;
    while (s[len] != '\0') len++;
    if (len == 0U) return;

    int16_t text_w = (int16_t)(len * 6U * sx) - (int16_t)sx;
    int16_t x0 = (LCD_WIDTH - text_w) / 2;
    fb_draw_text_scaled(x0, y0, s, sx, sy);
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_text_right
 * Opis: Wypisuje lancuch znakow s wyrownany do prawej krawedzi x_right
 *       na wysokosci y0 ze skalowaniem sx i sy.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_text_right(int16_t x_right, int16_t y0,
                                          const char *s, uint8_t sx, uint8_t sy)
{
    if (s == 0) return;
    if (sx == 0U) sx = 1U;

    uint16_t len = 0U;
    while (s[len] != '\0') len++;
    if (len == 0U) return;

    int16_t text_w = (int16_t)(len * 6U * sx) - (int16_t)sx;
    int16_t x0 = x_right - text_w;
    fb_draw_text_scaled(x0, y0, s, sx, sy);
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_int
 * Opis: Wypisuje liczbe calkowita ze znakiem (int32_t) od pozycji (x0, y0)
 *       ze skalowaniem sx i sy bez koniecznosci uzywania snprintf().
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_int(int16_t x0, int16_t y0, int32_t val,
                                   uint8_t sx, uint8_t sy)
{
    char buf[16];
    uint8_t idx = 0U;
    uint8_t neg = 0U;
    uint32_t uval;

    if (val < 0)
    {
        neg = 1U;
        uval = (uint32_t)(-(val + 1)) + 1U;
    }
    else
    {
        uval = (uint32_t)val;
    }

    if (uval == 0U)
    {
        buf[idx++] = '0';
    }
    else
    {
        while (uval > 0U && idx < (uint8_t)(sizeof(buf) - 1U))
        {
            buf[idx++] = (char)('0' + (uval % 10U));
            uval /= 10U;
        }
    }

    if (neg && idx < (uint8_t)(sizeof(buf) - 1U))
    {
        buf[idx++] = '-';
    }

    char out[16];
    uint8_t o = 0U;
    while (idx > 0U)
    {
        out[o++] = buf[--idx];
    }
    out[o] = '\0';

    fb_draw_text_scaled(x0, y0, out, sx, sy);
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_draw_hex8
- Opis: Rysuje wartosc 8-bitowa w systemie szesnastkowym (2 cyfry 0..9, A..F)
-       od pozycji (x0, y0) ze skalowaniem (sx, sy). Gdy prefix != 0, dodaje
-       przedrostek "0x". Zwraca szerokosc narysowanego tekstu w pikselach.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static int16_t fb_draw_hex8(int16_t x0, int16_t y0, uint8_t val,
                                       uint8_t prefix, uint8_t sx, uint8_t sy)
{
    static const char hex_lut[16] = "0123456789ABCDEF";
    char buf[5];
    uint8_t idx = 0U;

    if (prefix != 0U)
    {
        buf[idx++] = '0';
        buf[idx++] = 'x';
    }
    buf[idx++] = hex_lut[(val >> 4) & 0x0FU];
    buf[idx++] = hex_lut[val & 0x0FU];
    buf[idx]   = '\0';

    fb_draw_text_scaled(x0, y0, buf, sx, sy);

    if (sx == 0U) sx = 1U;
    return (int16_t)((int16_t)idx * (int16_t)(6U * sx));
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_draw_hex16
- Opis: Rysuje wartosc 16-bitowa w systemie szesnastkowym (4 cyfry 0..9, A..F)
-       od pozycji (x0, y0) ze skalowaniem (sx, sy). Gdy prefix != 0, dodaje
-       przedrostek "0x". Zwraca szerokosc narysowanego tekstu w pikselach.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static int16_t fb_draw_hex16(int16_t x0, int16_t y0, uint16_t val,
                                        uint8_t prefix, uint8_t sx, uint8_t sy)
{
    static const char hex_lut[16] = "0123456789ABCDEF";
    char buf[7];
    uint8_t idx = 0U;

    if (prefix != 0U)
    {
        buf[idx++] = '0';
        buf[idx++] = 'x';
    }
    buf[idx++] = hex_lut[(val >> 12) & 0x0FU];
    buf[idx++] = hex_lut[(val >> 8)  & 0x0FU];
    buf[idx++] = hex_lut[(val >> 4)  & 0x0FU];
    buf[idx++] = hex_lut[val & 0x0FU];
    buf[idx]   = '\0';

    fb_draw_text_scaled(x0, y0, buf, sx, sy);

    if (sx == 0U) sx = 1U;
    return (int16_t)((int16_t)idx * (int16_t)(6U * sx));
}

/* ----------------------------------------------------------------------------
- Funkcja: fb_draw_bin8
- Opis: Rysuje 8 bitow wartosci `val` jako '0'/'1' od pozycji (x0, y0) ze
-       skalowaniem (sx, sy).
-         msb_first == 0 : od lewej bit 0..7 (LSB first).
-         msb_first != 0 : od lewej bit 7..0 (MSB first).
-         nibble_sep != 0: wstawia spacje miedzy polbajtami (4+1+4 znakow).
-       Zwraca szerokosc narysowanego tekstu w pikselach.
- ---------------------------------------------------------------------------- */
GMG_UNUSED static int16_t fb_draw_bin8(int16_t x0, int16_t y0, uint8_t val,
                                       uint8_t msb_first, uint8_t nibble_sep,
                                       uint8_t sx, uint8_t sy)
{
    char buf[10];
    uint8_t idx = 0U;

    for (uint8_t i = 0U; i < 8U; i++)
    {
        if (nibble_sep != 0U && i == 4U)
        {
            buf[idx++] = ' ';
        }
        uint8_t bit_num = (msb_first != 0U) ? (uint8_t)(7U - i) : i;
        buf[idx++] = ((val >> bit_num) & 1U) ? '1' : '0';
    }
    buf[idx] = '\0';

    fb_draw_text_scaled(x0, y0, buf, sx, sy);

    if (sx == 0U) sx = 1U;
    return (int16_t)((int16_t)idx * (int16_t)(6U * sx));
}

/* ----------------------------------------------------------------------------
 * Funkcja: fb_draw_table2
 * Opis: Rysuje prosty blok dwukomorkowy (naglowek + czesc wielolinijkowa)
 *       o lewym gornym rogu (x0, y0), szerokosci w i wysokosci h, z linia
 *       podzialu na wysokosci header_h. Gorna komorka przyjmuje pojedynczy
 *       napis header, a dolna komorka wypisuje tablice wierszy lines
 *       (liczba wierszy line_count) w standardowym trybie rysowania.
 * ---------------------------------------------------------------------------- */
GMG_UNUSED static void fb_draw_table2(int16_t x0, int16_t y0,
                                      int16_t w, int16_t h,
                                      int16_t header_h,
                                      const char *header,
                                      const char * const *lines,
                                      uint8_t line_count)
{
    if (w < 8 || h < 8) return;
    if (header_h < 9) header_h = 9;
    if (header_h > h - 4) header_h = h - 4;

    /* Zewnetrzna ramka oraz linia oddzielajaca naglowek od czesci dolnej */
    fb_draw_rect(x0, y0, w, h);
    fb_draw_hline(x0, x0 + w - 1, y0 + header_h);

    /* Gorna komorka: pojedynczy napis naglowka */
    if (header != 0)
    {
        int16_t hy = y0 + ((header_h - 7) / 2);
        fb_draw_text_scaled(x0 + 3, hy, header, 1U, 1U);
    }

    /* Dolna komorka: kolejne wiersze tekstu */
    if (lines != 0 && line_count > 0U)
    {
        int16_t ly = y0 + header_h + 2;
        int16_t max_y = y0 + h - 8;
        for (uint8_t i = 0U; i < line_count; i++)
        {
            if (ly > max_y) break;
            if (lines[i] != 0)
            {
                fb_draw_text_scaled(x0 + 3, ly, lines[i], 1U, 1U);
            }
            ly += 9;
        }
    }
}

/* ----------------------------------------------------------------------------
 * Funkcja: lcd_flush
 * Opis: Wysyla zawartosc wszystkich 8 stron bufora (128 bajtow na strone) do
 *       sterownika ST7565. Przy LCD_USE_DMA == 1 przesyla 128 bajtow przez
 *       wybrany kanal DMA, czeka na zakonczenie transmisji (TC) i oproznienie
 *       SPI (BSY), a przy LCD_USE_DMA == 0 wysyla bajty bezposrednio po SPI.
 *       Na koncu kazdej strony dopisuje LCD_EXTRA_COLS zerowych bajtow.
 * ---------------------------------------------------------------------------- */
static void lcd_flush(void)
{
    for (uint8_t p = 0; p < LCD_PAGES; p++)
    {
        lcd_set_page_col(p, 0U);
        funDigitalWrite(LCD_PIN_RS, FUN_HIGH);
        funDigitalWrite(LCD_PIN_CS, FUN_LOW);

#if LCD_USE_DMA
        for (uint8_t x = 0; x < LCD_WIDTH; x++)
        {
            lcd_dma_buf[x] = framebuffer[p][x];
        }

        LCD_DMA_PERIPH_REG->CFGR &= (uint16_t)~DMA_CFGR1_EN;
        LCD_DMA_PERIPH_REG->MADDR = (uint32_t)lcd_dma_buf;
        LCD_DMA_PERIPH_REG->CNTR  = LCD_WIDTH;
        LCD_DMA_PERIPH_REG->CFGR |= DMA_CFGR1_EN;

        while (!(LCD_DMA_INTFR_REG & LCD_DMA_TC_FLAG)) {}
        LCD_DMA_INTFCR_REG = LCD_DMA_GL_FLAG;
        while (LCD_SPI_PERIPH->STATR & SPI_STATR_BSY) {}
#else
        for (uint8_t x = 0; x < LCD_WIDTH; x++)
        {
            gmg_spi_write_byte(framebuffer[p][x]);
        }
#endif

        for (uint8_t pad = 0; pad < LCD_EXTRA_COLS; pad++)
        {
            gmg_spi_write_byte(0x00U);
        }

        funDigitalWrite(LCD_PIN_CS, FUN_HIGH);
    }
}

#endif /* ST7565_GMG12864_H */