// THE LED RING (led_ring.h): the state, the settings and the task. The task draws frames only while something moves
// (led_ring_core.h); else it sleeps until an event gives its semaphore, and the LEDs keep their colours without it.
#include "led_ring.h"

#if BOARD_LED_RING

#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "led_ring_core.h"
#include "settings.h"
#include "tfn/theme.h"

static const char *TAG = "ring";

_Static_assert(BOARD_LED_RING <= LR_MAX, "more LEDs than led_ring_core.h can draw");

static struct {
    portMUX_TYPE mux;  // for the state: the interrupt of the knob writes it too
    led_ring_t r;
    SemaphoreHandle_t wake;
    int level;
} s = {.mux = portMUX_INITIALIZER_UNLOCKED, .r = {.n = BOARD_LED_RING, .dir = 1, .screen = true}};

static int64_t ms_now(void)
{
    return esp_timer_get_time() / 1000;
}

// a change of the state under the lock, then a new frame
#define CHANGE(...)                                                                                                    \
    do {                                                                                                               \
        portENTER_CRITICAL(&s.mux);                                                                                    \
        __VA_ARGS__;                                                                                                   \
        portEXIT_CRITICAL(&s.mux);                                                                                     \
        if (s.wake) {                                                                                                  \
            xSemaphoreGive(s.wake);                                                                                    \
        }                                                                                                              \
    } while (0)

static void task(void *arg)
{
    (void)arg;
    TickType_t wait = 0;
    for (;;) {
        xSemaphoreTake(s.wake, wait);
        portENTER_CRITICAL(&s.mux);
        const led_ring_t r = s.r;
        portEXIT_CRITICAL(&s.mux);
        uint8_t up[BOARD_LED_RING][3];
        const bool moves = led_ring_draw(&r, ms_now(), up);
        board_led_ring(up);
        wait = moves ? pdMS_TO_TICKS(LR_FRAME_MS) : portMAX_DELAY;
    }
}

static void level_apply(int level)
{
    static const float LIGHT[4] = {0, 0.12f, 0.35f, 0.8f};
    s.level = level < 0 ? 0 : level > 3 ? 3 : level;
    CHANGE(s.r.light = LIGHT[s.level]);
}

void led_ring_refresh(void)
{
    const uint32_t c = __builtin_bswap16(THEME_SETUP_ACCENT);  // RGB565
    CHANGE(s.r.accent = (c >> 11) << 19 | (c >> 5 & 63) << 10 | (c & 31) << 3);
}

void led_ring_init(void)
{
    s.r.glow = store_get("ring_glow", 1) != 0;
    level_apply((int)store_get("ring", 2));
    led_ring_refresh();
    s.wake = xSemaphoreCreateBinary();
    if (!s.wake || xTaskCreatePinnedToCore(task, "ring", 3072, NULL, 3, NULL, 0) != pdPASS) {
        ESP_LOGE(TAG, "no task");
    }
}

int led_ring_level(void)
{
    return s.level;
}
void led_ring_set_level(int level)
{
    level_apply(level);
    store_set("ring", (uint32_t)s.level);
}
bool led_ring_glow(void)
{
    return s.r.glow;
}
void led_ring_set_glow(bool on)
{
    CHANGE(s.r.glow = on);
    store_set("ring_glow", on);
}

void led_ring_screen(bool on)
{
    CHANGE(s.r.screen = on);
}

void led_ring_step_isr(int way)
{
    portENTER_CRITICAL_ISR(&s.mux);
    s.r.pos = (s.r.pos + way + BOARD_LED_RING) % BOARD_LED_RING;
    s.r.dir = way;
    s.r.spark_at = ms_now();
    portEXIT_CRITICAL_ISR(&s.mux);
    BaseType_t sw = pdFALSE;
    if (s.wake) {
        xSemaphoreGiveFromISR(s.wake, &sw);
    }
    portYIELD_FROM_ISR(sw);
}

void led_ring_arc(int value, int max)
{
    CHANGE(s.r.arc = (float)value / (float)max; s.r.arc_at = ms_now());
}

void led_ring_notice(void)
{
    CHANGE(s.r.notice_at = ms_now());
}

#if CONFIG_TFN_STARTUP_ANIM
void led_ring_startup(led_start_t part)
{
    const int64_t t = ms_now();
    CHANGE(s.r.start_at = part == LED_START_OFF    ? 0
                          : part == LED_START_WORD ? t
                                                   : s.r.start_at;
           s.r.start_go = part == LED_START_BANG ? t : 0);
}
#endif

void led_ring_alarm(int ms)
{
    const int64_t t = ms_now();
    CHANGE(s.r.alarm_at = t; s.r.alarm_end = t + ms);
}

// "ring" = the state and the colours now; "ring lvl <0..3>", "ring glow <0|1>", "ring step <n>", "ring arc <0..125>",
// "ring notice", "ring alarm <ms>" = as the event
void led_ring_console(char *args)
{
    char *a = args ? strtok(args, " \t\r\n") : NULL, *b = a ? strtok(NULL, " \t\r\n") : NULL;
    const int v = b ? atoi(b) : 0;
    if (a && !strcmp(a, "lvl")) {
        led_ring_set_level(v);
    } else if (a && !strcmp(a, "glow")) {
        led_ring_set_glow(v != 0);
    } else if (a && !strcmp(a, "step")) {
        const int way = v < 0 ? -1 : 1;
        CHANGE(s.r.pos = ((s.r.pos + v) % BOARD_LED_RING + BOARD_LED_RING) % BOARD_LED_RING; s.r.dir = way;
               s.r.spark_at = ms_now());
    } else if (a && !strcmp(a, "arc")) {
        led_ring_arc(v, 100);
    } else if (a && !strcmp(a, "notice")) {
        led_ring_notice();
    } else if (a && !strcmp(a, "alarm")) {
        led_ring_alarm(v ? v : 3000);
    }
    portENTER_CRITICAL(&s.mux);
    const led_ring_t r = s.r;
    portEXIT_CRITICAL(&s.mux);
    uint8_t up[BOARD_LED_RING][3];
    const bool moves = led_ring_draw(&r, ms_now(), up);
    char t[BOARD_LED_RING * 7 + 1];
    for (int i = 0; i < BOARD_LED_RING; i++) {
        snprintf(t + 7 * i, 8, " %02x%02x%02x", up[i][0], up[i][1], up[i][2]);
    }
    ESP_LOGI(TAG, "level %d, glow %d, screen %d, %s, from the top:%s", s.level, r.glow, r.screen,
             moves ? "moves" : "still", t);
}

#endif  // BOARD_LED_RING
