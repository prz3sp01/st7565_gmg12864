# st7565_gmg12864.h

<img width="4080" height="3060" alt="20261203_092253" src="https://github.com/user-attachments/assets/779b057a-2a93-4942-a4fa-0eb785c5ca2e" />

### A lightweight, zero-heap, single-header C99 library for driving the GMG12864-06D (`128×64 px`, ST7565 / UC1701) graphic LCD on CH32V microcontrollers (`ch32fun`) with 4-wire SPI, optional DMA transfers, RAM framebuffer primitives, diagnostic widgets, and custom `5×7` UI glyphs

[![ST7565 (GMG12864) GLCD Library Demo – Graphics & Features Showcase - VIDEO](https://youtube.com)](https://www.youtube.com/watch?v=49fQsk2xiWU)

Designed for embedded firmware developers and diagnostic tools on resource-constrained microcontrollers where predictable RAM usage, zero dynamic allocation (`malloc`/`free`), and flicker-free framebuffer updates matter.

## 🚀 Key Features

- **Header-Only**: Single drop-in header (`st7565_gmg12864.h`) written in C99 with zero heap allocations and no external runtime bloat beyond `ch32fun`.

- **RAM Framebuffer (`1024 B`)**: Full off-screen `framebuffer[8][128]` (`8` pages × `128` columns) updated in RAM and flushed cleanly with `lcd_flush()`.

- **4-Wire SPI + Optional DMA**: Hardware SPI Mode 3 (`CPOL=1`, `CPHA=1`) with configurable DMA transfers (`LCD_USE_DMA`) to `DATAR` plus automatic `LCD_EXTRA_COLS` (`4` zero bytes) padding for 132-column ST7565 controller RAM.

- **Runtime Polarity & Contrast**: Switch positive/negative polarity on the fly (`lcd_set_polarity()`, `lcd_toggle_polarity()`), invert command logic for reverse-polarizer panels (`LCD_INVERT_POLARITY`), and tune electronic contrast (`lcd_set_contrast()`, `0..63`).

- **Geometry, Patterns & Widgets**: Lines (Bresenham), dashed lines, rectangles, rounded rectangles, circles, triangles, fill patterns (`grid`, `stripes`, `checker`), `LED`, progress bar, `pingpong_bar4`, `quad_spinner`, bitmaps, `table2`, `bits8`, `vu_meter`, `trend`, and `analog_gauge`.

- **Custom `5×7` Font & Diagnostic Number Helpers**: Scalable `5×7` glyph table (`gmg_font5x7`) with custom UI/diagnostic symbols mapped via `gmg_char_to_glyph()`, plus `snprintf`-free `fb_draw_int()`, `fb_draw_hex8()`, `fb_draw_hex16()`, and `fb_draw_bin8()` helpers.

## 📐 Coordinate System & Architecture

- **Origin & Axes**: `(0, 0)` is top-left; `X` increases right (`0..127`, `128 px`), `Y` increases down (`0..63`, `64 px`).

- **Pages & Bit Order**: `8` horizontal pages (`page = y >> 3`), each `8` pixels tall; within a byte, `1U << (y & 7)` maps top-to-bottom under default `ADC=0xA0` and `COM=0xC8` initialization.

- **Compile-Time Overrides**: Define hardware macros (`LCD_PIN_*`, `LCD_SPI_*`, `LCD_USE_DMA`, `LCD_DMA_*`, `LCD_DEFAULT_CONTRAST`, `LCD_INVERT_POLARITY`) **before** `#include "st7565_gmg12864.h"`.

## 🧩 API Overview

| **Category**           | **Key Symbols & Functions**                                                                                                                                                                                                                      |
| ---------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| **Hardware & Display** | `lcd_gpio_init()`, `lcd_init()`, `lcd_dma_init()`, `lcd_flush()`, `lcd_set_polarity()`, `lcd_toggle_polarity()`, `lcd_set_contrast()`                                                                                                            |
| **Buffer & Fills**     | `framebuffer[8][128]`, `fb_clear()`, `fb_fill()`, `fb_fill_grid()`, `fb_fill_stripes()`, `fb_fill_checker()`, `fb_set_pixel()`, `fb_clear_pixel()`                                                                                               |
| **Shapes & Rects**     | `fb_draw_line()`, `fb_draw_hline()`, `fb_draw_vline()`, `fb_draw_dashed_*()`, `fb_draw_rect()`, `fb_fill_rect()`, `fb_invert_rect()`, `fb_draw_round_rect()`, `fb_draw_circle()`, `fb_fill_circle()`, `fb_draw_triangle()`, `fb_fill_triangle()` |
| **Widgets & Gauges**   | `fb_draw_led()`, `fb_draw_progress_bar()`, `fb_draw_pingpong_bar4()`, `fb_draw_quad_spinner()`, `fb_draw_bitmap()`, `fb_draw_table2()`, `fb_draw_bits8()`, `fb_draw_vu_meter()`, `fb_draw_trend()`, `fb_draw_analog_gauge()`                     |
| **Text & Numbers**     | `gmg_font5x7`, `gmg_char_to_glyph()`, `fb_draw_text_scaled()`, `fb_draw_text_centered()`, `fb_draw_text_right()`, `fb_draw_int()`, `fb_draw_hex8()`, `fb_draw_hex16()`, `fb_draw_bin8()`                                                         |

## ⚡ Quick Start

1. Place `st7565_gmg12864.h` in your include path (or relative path).

2. Configure pins/DMA macros before including the header and drive updates non-blockingly using `SysTick->CNT`:

```C
#include <stdint.h>
#include "ch32fun.h"

#define LCD_PIN_CS        PA4
#define LCD_PIN_RSE       PB0
#define LCD_PIN_RS        PB1
#define LCD_PIN_SCK       PA5
#define LCD_PIN_MOSI      PA7

#define LCD_USE_DMA       1
#define LCD_DMA_CHANNEL   DMA1_Channel3
#define LCD_DMA_TC_FLAG   DMA1_IT_TC3
#define LCD_DMA_GL_FLAG   DMA1_IT_GL3

#include "st7565_gmg12864.h"

#define ANIM_PERIOD_MS    100U

int main(void)
{
    SystemInit();
    funGpioInitAll();

    lcd_gpio_init();
    lcd_init();
    lcd_dma_init();

    const uint32_t period_ticks = (uint32_t)ANIM_PERIOD_MS * (uint32_t)DELAY_MS_TIME;
    uint32_t last_tick = SysTick->CNT;
    uint8_t step = 0U;

    while (1)
    {
        if ((uint32_t)(SysTick->CNT - last_tick) >= period_ticks)
        {
            last_tick = SysTick->CNT;

            fb_clear();
            fb_draw_text_scaled(2, 1, "GMG12864 READY", 1U, 1U);
            fb_draw_hline(0, 127, 10);
            fb_draw_pingpong_bar4(100, 1, 5, 9, step++);
            lcd_flush();
        }
    }
}
```

## 🛠️ Building and Flashing

Bash

```
make flash
```

## 📄 License

- **License:** [MIT License](https://www.google.com/search?q=LICENSE)

- **Copyright:** (c) 2026 Karol "prz3sp01" Przespolewski

- **Contact:** karol@przespol.eu
