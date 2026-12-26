#include "corely/port/power.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "FreeRTOS.h"
#include "boot/picoboot_constants.h"
#include "corely/crc.h"
#include "corely/pico/power.h"
#include "corely/pico/radio.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/powman.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/m33.h"
#include "hardware/regs/powman.h"
#include "hardware/structs/nvic.h"
#include "hardware/structs/scb.h"
#include "hardware/structs/systick.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/cyw43_arch.h"
#include "pico/low_power.h"
#include "restart.h"
#include "task.h"

#define WAKE_PINS 4U
#define WAKE_NONE UINT8_MAX
#define FOREVER_MS (100ULL * 365ULL * 24ULL * 60ULL * 60ULL * 1000ULL)
#define FAULT_PC 6U
#define SCAN_WORDS 512U
#define BL_FIRST_MASK 0xF800U
#define BL_FIRST 0xF000U
#define BL_SECOND_MASK 0xD000U
#define BLX_MASK 0xFF87U
#define BLX 0x4780U
#define IRQ_WORDS ((NUM_IRQS + 31U) / 32U)
#define PWRUP_FIRST_PIN 2UL

typedef enum
{
    LEFT_NOTHING,
    LEFT_TO_RESTART,
    LEFT_TO_SLEEP,
    LEFT_IN_PANIC
} left_t;

typedef struct
{
    left_t left;
    char reason[CORELY_POWER_REASON_MAX + 1U];
    uint8_t pins[WAKE_PINS];
    uint32_t already_low;
    uint32_t crc;
} note_t;

typedef struct
{
    corely_crash_t crash;
    uint32_t crc;
} dump_t;

extern char __flash_binary_start;
extern char __flash_binary_end;

static note_t CORELY_PICO_KEPT(kept_note);
static dump_t CORELY_PICO_KEPT(kept_dump);
static note_t last;
static corely_reset_t last_reset;
static uint32_t woken_by;

static uint32_t note_crc(const note_t *note)
{
    return corely_crc32((const uint8_t *)note, offsetof(note_t, crc));
}

static uint32_t dump_crc(const dump_t *dump)
{
    return corely_crc32((const uint8_t *)dump, offsetof(dump_t, crc));
}

static void leave_note(left_t left, const char *reason)
{
    size_t length = strlen(reason);

    length = (length < CORELY_POWER_REASON_MAX) ? length : CORELY_POWER_REASON_MAX;
    kept_note.left = left;
    memset(kept_note.reason, 0, sizeof(kept_note.reason));
    memcpy(kept_note.reason, reason, length);
    kept_note.crc = note_crc(&kept_note);
}

static _Noreturn void reboot(void)
{
    (void)save_and_disable_interrupts();
    watchdog_reboot(0U, 0U, 1U);
    for (;;)
    {
        __wfi();
    }
}

static corely_reset_t find_reset(uint32_t chip, uint32_t watchdog, bool watched)
{
    if (watchdog != 0U)
    {
        if (last.left == LEFT_IN_PANIC)
        {
            return CORELY_RESET_PANIC;
        }
        if (watched)
        {
            return CORELY_RESET_WATCHDOG;
        }
        if (last.left == LEFT_TO_SLEEP)
        {
            return CORELY_RESET_DEEP_SLEEP;
        }
        return (last.left == LEFT_TO_RESTART) ? CORELY_RESET_RESTART : CORELY_RESET_OTHER;
    }
    if ((chip & POWMAN_CHIP_RESET_HAD_SWCORE_PD_BITS) != 0U)
    {
        return CORELY_RESET_DEEP_SLEEP;
    }
    if ((chip & POWMAN_CHIP_RESET_HAD_BOR_BITS) != 0U)
    {
        return CORELY_RESET_BROWNOUT;
    }
    return ((chip & POWMAN_CHIP_RESET_HAD_POR_BITS) != 0U) ? CORELY_RESET_POWER_ON
                                                           : CORELY_RESET_OTHER;
}

static uint32_t pins_for(const note_t *note, uint32_t causes)
{
    uint32_t pins = 0U;

    for (size_t i = 0U; i < WAKE_PINS; i++)
    {
        if (((causes & (PWRUP_FIRST_PIN << i)) != 0U) && (note->pins[i] < NUM_BANK0_GPIOS))
        {
            pins |= 1UL << note->pins[i];
        }
    }
    return pins;
}

static uint32_t find_wake(void)
{
    uint32_t causes = (watchdog_hw->reason == 0U) ? powman_hw->last_swcore_pwrup : 0U;

    return last.already_low | pins_for(&last, causes);
}

static void __attribute__((constructor)) start(void)
{
    uint32_t chip = powman_hw->chip_reset;
    uint32_t watchdog = watchdog_hw->reason;

    if (kept_note.crc == note_crc(&kept_note))
    {
        last = kept_note;
    }
    last.reason[CORELY_POWER_REASON_MAX] = '\0';
    last_reset = find_reset(chip, watchdog, watchdog_enable_caused_reboot());
    woken_by = (last_reset == CORELY_RESET_DEEP_SLEEP) ? find_wake() : 0U;
    if ((last_reset != CORELY_RESET_RESTART) && (last_reset != CORELY_RESET_PANIC))
    {
        last.reason[0] = '\0';
    }
    if (last_reset == CORELY_RESET_DEEP_SLEEP)
    {
        powman_disable_all_wakeups();
    }
    powman_hw->scratch[6] = 0U;
    powman_hw->scratch[7] = 0U;
    memset(&kept_note, 0, sizeof(kept_note));
}

corely_reset_t corely_power_reset(void)
{
    return last_reset;
}

const char *corely_power_reason(void)
{
    return last.reason;
}

uint32_t corely_power_woken_by(void)
{
    return woken_by;
}

bool corely_power_crash(corely_crash_t *crash)
{
    if (kept_dump.crc != dump_crc(&kept_dump))
    {
        return false;
    }
    *crash = kept_dump.crash;
    return true;
}

void corely_power_forget_crash(void)
{
    memset(&kept_dump, 0, sizeof(kept_dump));
    kept_dump.crc = ~dump_crc(&kept_dump);
}

corely_status_t corely_power_doze(bool allowed)
{
    return allowed ? CORELY_E_REFUSED : CORELY_OK;
}

bool corely_power_usb(void)
{
    return corely_pico_radio_ready() && cyw43_arch_gpio_get(CYW43_WL_GPIO_VBUS_PIN);
}

static void arm_pins(uint32_t pins)
{
    size_t used = 0U;

    memset(kept_note.pins, WAKE_NONE, sizeof(kept_note.pins));
    for (uint8_t pin = 0U; (pin < NUM_BANK0_GPIOS) && (used < WAKE_PINS); pin++)
    {
        if ((pins & (1UL << pin)) != 0U)
        {
            kept_note.pins[used] = pin;
            powman_enable_gpio_wakeup((uint)used, pin, false, false);
            used++;
        }
    }
}

static void stop_radio(void)
{
    if (corely_pico_radio_ready())
    {
        cyw43_arch_lwip_begin();
        gpio_put(CYW43_DEFAULT_PIN_WL_REG_ON, false);
    }
}

static void quiet_interrupts(void)
{
    (void)save_and_disable_interrupts();
    systick_hw->csr = 0U;
    scb_hw->icsr = M33_ICSR_PENDSTCLR_BITS | M33_ICSR_PENDSVCLR_BITS;
    for (size_t i = 0U; i < IRQ_WORDS; i++)
    {
        nvic_hw->icer[i] = UINT32_MAX;
        nvic_hw->icpr[i] = UINT32_MAX;
    }
    powman_hw->inte = POWMAN_PASSWORD_BITS | POWMAN_INTE_PWRUP_WHILE_WAITING_BITS;
    irq_set_enabled(POWMAN_IRQ_POW, true);
}

static uint32_t power_down(uint64_t wait_ms)
{
    pstate_bitset_t kept = pstate_bitset_none();
    (void)low_power_persistent_pstate_get(&kept);
    powman_power_state asleep = pstate_bitset_to_powman_power_state(&kept);

    (void)low_power_start_aon_timer();
    powman_set_debug_power_request_ignored(true);
    powman_timer_set_1khz_tick_source_lposc();
    hw_set_bits(&powman_hw->vreg_ctrl, POWMAN_PASSWORD_BITS | POWMAN_VREG_CTRL_UNLOCK_BITS);
    for (size_t i = 0U; i < count_of(powman_hw->boot); i++)
    {
        powman_hw->boot[i] = 0U;
    }
    powman_enable_alarm_wakeup_at_ms(powman_timer_get_ms() + wait_ms);
    quiet_interrupts();
    powman_clear_bits(&powman_hw->state, POWMAN_STATE_PWRUP_WHILE_WAITING_BITS);
    if (powman_configure_wakeup_state(asleep, powman_get_power_state()) &&
        (powman_set_power_state(asleep) == PICO_OK))
    {
        while ((powman_hw->state & POWMAN_STATE_PWRUP_WHILE_WAITING_BITS) == 0U)
        {
            __wfi();
        }
    }
    return powman_hw->current_pwrup_req;
}

void corely_power_sleep(const corely_sleep_t *sleep)
{
    uint64_t wait = (sleep->duration_ms == CORELY_POWER_FOREVER) ? FOREVER_MS : sleep->duration_ms;

    vTaskPrioritySet(NULL, configMAX_PRIORITIES - 1U);
    stop_radio();
    arm_pins(sleep->wake_on_low);
    leave_note(LEFT_TO_SLEEP, "");
    uint32_t causes = power_down(wait);
    kept_note.already_low = pins_for(&kept_note, causes) | (~gpio_get_all() & sleep->wake_on_low);
    kept_note.crc = note_crc(&kept_note);
    reboot();
}

void corely_power_restart(const char *reason)
{
    leave_note(LEFT_TO_RESTART, reason);
    reboot();
}

void pico_restart_into(uint32_t address, const char *reason)
{
    leave_note(LEFT_TO_RESTART, reason);
    (void)save_and_disable_interrupts();
    (void)rom_reboot(REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE | REBOOT2_FLAG_NO_RETURN_ON_SUCCESS, 1U,
                     address, 0U);
    reboot();
}

static bool is_code(uint32_t address)
{
    return (address > (uint32_t)(uintptr_t)&__flash_binary_start) &&
           (address < (uint32_t)(uintptr_t)&__flash_binary_end);
}

static bool is_return(uint32_t word)
{
    if (((word & 1U) == 0U) || !is_code(word - 5U) || !is_code(word))
    {
        return false;
    }
    const uint16_t *after = (const uint16_t *)(uintptr_t)(word - 1U);
    bool by_label = ((after[-2] & BL_FIRST_MASK) == BL_FIRST) &&
                    ((after[-1] & BL_SECOND_MASK) == BL_SECOND_MASK);
    return by_label || ((after[-1] & BLX_MASK) == BLX);
}

static _Noreturn void crash(const char *reason, uint32_t address, const uint32_t *stack)
{
    corely_crash_t *dump = &kept_dump.crash;
    const uint32_t *end = (const uint32_t *)(uintptr_t)SRAM_END;

    (void)save_and_disable_interrupts();
    memset(&kept_dump, 0, sizeof(kept_dump));
    const char *task =
        (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED) ? "start" : pcTaskGetName(NULL);
    size_t length = strnlen(task, CORELY_CRASH_TASK_MAX);
    memcpy(dump->task, task, length);
    dump->address = address;
    for (size_t i = 0U; (i < SCAN_WORDS) && (&stack[i] < end); i++)
    {
        if ((dump->frame_count < CORELY_CRASH_FRAMES_MAX) && is_return(stack[i]))
        {
            dump->frames[dump->frame_count] = stack[i];
            dump->frame_count++;
        }
    }
    kept_dump.crc = dump_crc(&kept_dump);
    leave_note(LEFT_IN_PANIC, reason);
    reboot();
}

_Noreturn void corely_pico_fault(const uint32_t *frame);

_Noreturn void corely_pico_fault(const uint32_t *frame)
{
    uintptr_t at = (uintptr_t)frame;
    bool readable = (at >= SRAM_BASE) && (at < (SRAM_END - (8U * sizeof(uint32_t))));

    crash("fault", readable ? frame[FAULT_PC] : 0U,
          readable ? frame : (const uint32_t *)(uintptr_t)SRAM_END);
}

void isr_hardfault(void);

void __attribute__((naked)) isr_hardfault(void)
{
    __asm volatile("tst lr, #4\n"
                   "ite eq\n"
                   "mrseq r0, msp\n"
                   "mrsne r0, psp\n"
                   "b corely_pico_fault\n");
}

_Noreturn void corely_pico_panic(const char *text, ...);

_Noreturn void corely_pico_panic(const char *text, ...)
{
    uint32_t here = 0U;

    crash((text != NULL) ? text : "panic", (uint32_t)(uintptr_t)__builtin_return_address(0), &here);
}
