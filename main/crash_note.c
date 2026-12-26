// The note of the last crash (crash_note.h): a wrap of esp_panic_handler (main/CMakeLists.txt).
#include "crash_note.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_private/panic_internal.h"
#if CONFIG_IDF_TARGET_ARCH_XTENSA
#include "esp_cpu_utils.h"
#include "esp_debug_helpers.h"
#include "xtensa_context.h"
#else
#include "riscv/rvruntime-frames.h"
#endif

#define NOTE_ARMED 0x4e4f5445u  // this firmware runs (ver is right), no crash yet
#define NOTE_CRASH 0x43525348u
#define NOTE_PCS   16
#define NOTE_WHY   72
#define NOTE_STACK 256  // words of the stack that a RISC-V chip looks through

// (no initializer: the bytes stay over a restart, also into another firmware, which finds the same place only when its
// RTC data is the same; the magic number tells)
static RTC_NOINIT_ATTR struct {
    uint32_t magic;
    char ver[33];
    uint32_t kind;  // panic_exception_t
    uint32_t n;
    uint32_t pc[NOTE_PCS];
    char why[NOTE_WHY];  // the text of an abort ("A stack overflow in task sys_evt has been detected")
} s_note;

static char s_text[33 + 16 + NOTE_PCS * 9 + NOTE_WHY + 3];

void __real_esp_panic_handler(panic_info_t *info);
// (the flash cache can be off here: IRAM, and only functions of the panic code)
void IRAM_ATTR __wrap_esp_panic_handler(panic_info_t *info)
{
    if (s_note.magic == NOTE_ARMED) {
        s_note.kind = g_panic_abort ? PANIC_EXCEPTION_ABORT : info->exception;
        s_note.pc[0] = (uint32_t)info->addr;
        // (only a text in the internal RAM: the flash cache can be off)
        const char *w = g_panic_abort && esp_ptr_in_dram(g_panic_abort_details) ? g_panic_abort_details : "";
        int len = 0;
        for (; len < NOTE_WHY - 1 && w[len]; len++) {
            s_note.why[len] = w[len] >= ' ' && w[len] <= '~' && w[len] != '"' && w[len] != '\\' ? w[len] : ' ';
        }
        s_note.why[len] = 0;
        uint32_t n = 1;
#if CONFIG_IDF_TARGET_ARCH_XTENSA
        const XtExcFrame *x = info->frame;
        esp_backtrace_frame_t f = {.pc = x->pc, .sp = x->a1, .next_pc = x->a0, .exc_frame = x};
        while (n < NOTE_PCS && f.next_pc && esp_backtrace_get_next_frame(&f)) {
            s_note.pc[n++] = esp_cpu_process_stack_pc(f.pc);
        }
#else
        // A RISC-V build keeps no frame pointers, so there is no exact call chain: the return address, then each word of
        // the stack that is an address of code. Some are left over from older calls; addr2line shows which ones fit.
        // (only a stack in the internal RAM: the cache of the PSRAM can be off)
        const RvExcFrame *x = info->frame;
        s_note.pc[n++] = (uint32_t)x->ra;
        for (const uint32_t *p = (const uint32_t *)(x->sp & ~3), *end = p + NOTE_STACK;
             p < end && n < NOTE_PCS && esp_ptr_in_dram(p); p++) {
            if (*p != s_note.pc[n - 1] && esp_ptr_executable((const void *)*p)) {
                s_note.pc[n++] = *p;
            }
        }
#endif
        s_note.n = n;
        s_note.magic = NOTE_CRASH;
    }
    __real_esp_panic_handler(info);
}

void crash_note_init(void)
{
    static const char *const KIND[] = {"debug", "int-wdt", "task-wdt", "abort", "fault"};
    if (s_note.magic == NOTE_CRASH && s_note.n <= NOTE_PCS && s_note.kind < sizeof KIND / sizeof KIND[0]) {
        s_note.ver[sizeof s_note.ver - 1] = 0;
        int k = snprintf(s_text, sizeof s_text, "%s %s:", s_note.ver, KIND[s_note.kind]);
        for (uint32_t i = 0; i < s_note.n && k < (int)sizeof s_text; i++) {
            k += snprintf(s_text + k, sizeof s_text - k, " %08lx", (unsigned long)s_note.pc[i]);
        }
        s_note.why[NOTE_WHY - 1] = 0;
        if (s_note.why[0] && k < (int)sizeof s_text) {
            snprintf(s_text + k, sizeof s_text - k, " (%s)", s_note.why);
        }
        ESP_LOGW("crash", "the last start ended in a crash: %s", s_text);
    }
    s_note.n = 0;
    snprintf(s_note.ver, sizeof s_note.ver, "%s", esp_app_get_description()->version);
    s_note.magic = NOTE_ARMED;
}

const char *crash_note_text(void)
{
    return s_text;
}
