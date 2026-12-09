#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/button.h"
#include "corely/status.h"
#include "corely/time.h"

corely_status_t corely_button_init(corely_button_t *button, const corely_button_config_t *config,
                                   uint32_t now_ms, bool pressed)
{
    if ((button == NULL) || (config == NULL) || (config->hold_count > CORELY_BUTTON_HOLDS_MAX))
    {
        return CORELY_E_INVALID;
    }
    for (uint8_t i = 0U; i < config->hold_count; i++)
    {
        uint32_t floor_ms = (i == 0U) ? config->debounce_ms : config->holds_ms[i - 1U];
        if (config->holds_ms[i] <= floor_ms)
        {
            return CORELY_E_INVALID;
        }
    }
    button->config = *config;
    button->raw_since = now_ms;
    button->pressed_at = now_ms;
    button->holds_reached = 0U;
    button->raw = pressed;
    button->stable = pressed;
    button->armed = !pressed;
    button->press_due = false;
    return CORELY_OK;
}

void corely_button_input(corely_button_t *button, uint32_t now_ms, bool pressed)
{
    if ((button == NULL) || (pressed == button->raw))
    {
        return;
    }
    button->raw = pressed;
    button->raw_since = now_ms;
}

static bool settle(corely_button_t *button, corely_button_event_t *event)
{
    button->stable = button->raw;
    if (button->stable)
    {
        button->pressed_at = button->raw_since;
        button->holds_reached = 0U;
        if (button->armed && (button->config.hold_count == 0U))
        {
            event->kind = CORELY_BUTTON_PRESS;
            return true;
        }
        return false;
    }
    if (!button->armed)
    {
        button->armed = true;
        return false;
    }
    button->press_due = (button->config.hold_count > 0U) && (button->holds_reached == 0U);
    event->kind = CORELY_BUTTON_RELEASE;
    return true;
}

bool corely_button_next(corely_button_t *button, uint32_t now_ms, corely_button_event_t *event)
{
    if ((button == NULL) || (event == NULL))
    {
        return false;
    }
    event->hold = 0U;
    if (button->press_due)
    {
        button->press_due = false;
        event->kind = CORELY_BUTTON_PRESS;
        return true;
    }
    if ((button->raw != button->stable) &&
        corely_ms_elapsed(now_ms, button->raw_since, button->config.debounce_ms) &&
        settle(button, event))
    {
        return true;
    }
    if (button->stable && button->armed && (button->holds_reached < button->config.hold_count) &&
        corely_ms_elapsed(now_ms, button->pressed_at,
                          button->config.holds_ms[button->holds_reached]))
    {
        event->kind = CORELY_BUTTON_HOLD;
        event->hold = button->holds_reached;
        button->holds_reached++;
        return true;
    }
    return false;
}

uint32_t corely_button_wait_ms(const corely_button_t *button, uint32_t now_ms)
{
    uint32_t wait = CORELY_BUTTON_IDLE;

    if (button == NULL)
    {
        return wait;
    }
    if (button->press_due)
    {
        return 0U;
    }
    if (button->raw != button->stable)
    {
        uint32_t gone = corely_ms_since(now_ms, button->raw_since);
        wait = (gone >= button->config.debounce_ms) ? 0U : (button->config.debounce_ms - gone);
    }
    if (button->stable && button->armed && (button->holds_reached < button->config.hold_count))
    {
        uint32_t gone = corely_ms_since(now_ms, button->pressed_at);
        uint32_t due = button->config.holds_ms[button->holds_reached];
        uint32_t hold = (gone >= due) ? 0U : (due - gone);
        wait = (hold < wait) ? hold : wait;
    }
    return wait;
}
