#include "init.h"

#define CONTROL_PERIOD_MS       10U
#define BUTTON_DEBOUNCE_MS      30U
#define BUTTON_LONG_PRESS_MS    800U

#define DUTY_MAX_PERMILLE       1000U
#define MOTOR_MIN_PWM_PERMILLE  600U
#define STARTUP_KICK_PERMILLE   850U
#define STARTUP_KICK_MS         80U
#define POT_DEADZONE_ADC        120U
#define MAX_SPEED_MIN_PERCENT   10U
#define MAX_SPEED_MAX_PERCENT   100U
#define RAMP_MIN_MS             500U
#define RAMP_MAX_MS             10000U
#define REVERSE_DEADTIME_MS     100U

typedef enum {
    MODE_MANUAL = 0,
    MODE_AUTO
} ControlMode;

typedef struct {
    uint16_t speed_percent;
    uint32_t hold_ms;
} ProfileStep;

typedef struct {
    uint8_t pin;
    uint8_t active_low;
    uint8_t stable_pressed;
    uint8_t raw_pressed;
    uint8_t long_press_handled;
    uint8_t pressed_in_settings;
    uint32_t raw_changed_at;
    uint32_t pressed_at;
} Button;

static volatile uint32_t g_milliseconds;

/* MCUViewer: signed commands show direction, PWM is always nonnegative. */
volatile int32_t plot_target_pct;
volatile int32_t plot_ramp_pct;
volatile uint32_t plot_pwm_pct;
volatile uint32_t plot_pot_pct;
volatile uint32_t plot_limit_pct;
volatile uint32_t plot_reverse;
volatile uint32_t plot_mode; /* 0 manual, 1 auto, 2 settings */

static ControlMode g_mode = MODE_MANUAL;
static uint8_t g_settings_mode;
static uint8_t g_motor_enabled;
static uint8_t g_reverse;
static uint8_t g_reverse_pending;
static uint8_t g_reverse_waiting;
static uint32_t g_reverse_deadline;

static uint16_t g_max_speed_permille = DUTY_MAX_PERMILLE;
static uint32_t g_acceleration_ms = 3000U;
static uint32_t g_deceleration_ms = 2000U;
static uint16_t g_current_duty;
static uint8_t g_kick_active;
static uint32_t g_kick_until;
static uint8_t g_auto_step;
static uint8_t g_auto_target_reached;
static uint16_t g_auto_wait_target;
static uint32_t g_auto_reached_at;

static Button g_buttons[3] = {
    {BUTTON_MANUAL_PIN, 1U, 0U, 0U, 0U, 0U, 0U, 0U},
    {BUTTON_AUTO_PIN,   1U, 0U, 0U, 0U, 0U, 0U, 0U},
    {BUTTON_SETUP_PIN,  0U, 0U, 0U, 0U, 0U, 0U, 0U}
};

/* Циклический профиль: заданная скорость и время выдержки на ней. */
static const ProfileStep g_profile[] = {
    {25U, 3000U},
    {50U, 3000U},
    {75U, 3000U},
    {100U, 3000U},
    {50U, 2000U},
    {0U, 2000U}
};
#define PROFILE_LENGTH (sizeof(g_profile) / sizeof(g_profile[0]))

void SysTick_Handler(void)
{
    ++g_milliseconds;
}

static uint32_t millis(void)
{
    return g_milliseconds;
}

static uint16_t scale_adc_to_range(uint16_t adc, uint16_t minimum, uint16_t maximum)
{
    return (uint16_t)(minimum +
        (((uint32_t)adc * (uint32_t)(maximum - minimum) + 2047U) / 4095U));
}

static void select_mode(ControlMode mode)
{
    g_mode = mode;
    if (mode == MODE_AUTO) {
        g_auto_step = 0U;
        g_auto_target_reached = 0U;
    }
}

static void request_reverse(uint32_t now)
{
    if (g_reverse_pending) {
        return;
    }

    if (!g_motor_enabled && g_current_duty == 0U) {
        g_reverse ^= 1U;
        Motor_SetDirection(g_reverse);
        return;
    }

    g_reverse_pending = 1U;
    g_reverse_waiting = 0U;
    (void)now;
}

#define ECO_DELAY_MS 5000U
#define ECO_LIMIT_PERMILLE 250U
static uint8_t eco_enabled;
static uint8_t eco_limited;
static uint32_t eco_start;

static uint16_t eco_limit(uint16_t target)
{
    return eco_limited && target > ECO_LIMIT_PERMILLE ? ECO_LIMIT_PERMILLE : target;
}

static void process_button_events(uint32_t now)
{
    for (uint32_t i = 0U; i < 3U; ++i) {
        Button *button = &g_buttons[i];
        uint8_t level_high = Button_IsHigh(button->pin);
        uint8_t raw_pressed = button->active_low
                            ? (uint8_t)!level_high
                            : level_high;

        if (raw_pressed != button->raw_pressed) {
            button->raw_pressed = raw_pressed;
            button->raw_changed_at = now;
        }

        if (raw_pressed != button->stable_pressed &&
            (uint32_t)(now - button->raw_changed_at) >= BUTTON_DEBOUNCE_MS) {
            button->stable_pressed = raw_pressed;

            if (raw_pressed) {
                button->pressed_at = now;
                button->long_press_handled = 0U;
                button->pressed_in_settings = g_settings_mode;
            } else {
                uint32_t duration = now - button->pressed_at;
                if (i == 2U && !button->long_press_handled &&
                    duration < BUTTON_LONG_PRESS_MS) {
                    g_settings_mode ^= 1U;
                    if (g_settings_mode) {
                        g_motor_enabled = 0U;
                        g_reverse_pending = 0U;
                        g_reverse_waiting = 0U;
                        g_kick_active = 0U;
                        /* Удержание через границу режима не должно запускать привод. */
                        for (uint32_t j = 0U; j < 2U; ++j) {
                            if (g_buttons[j].stable_pressed) {
                                g_buttons[j].pressed_in_settings = 1U;
                            }
                        }
                    }
                }
                if (i != 2U &&
                           !button->pressed_in_settings &&
                           !button->long_press_handled &&
                           duration < BUTTON_LONG_PRESS_MS) {
                    if (i == 0U) {
                        select_mode(MODE_MANUAL);
                    } else if (i == 1U) {
                        select_mode(MODE_AUTO);
                    }
                }
            }
        }

        if (button->stable_pressed &&
            (uint32_t)(now - button->pressed_at) >= BUTTON_LONG_PRESS_MS &&
            !button->long_press_handled) {
            button->long_press_handled = 1U;
            if (!button->pressed_in_settings && i == 0U) {
                g_motor_enabled ^= 1U;
                if (g_motor_enabled) {
                    eco_start = now;
                    eco_limited = 0U;
                    g_auto_target_reached = 0U;
                }
            } else if (!button->pressed_in_settings && i == 1U) {
                request_reverse(now);
            } else if (i == 2U && !g_settings_mode) {
                eco_enabled ^= 1U;
                eco_start = now;
                eco_limited = 0U;
            }
        }

    }
}

static void update_settings(uint16_t raw)
{
    enum { LIMIT, ACCEL, DECEL, NONE, MOVE_THRESHOLD = 48 };
    static uint8_t selected = NONE;
    static uint16_t anchor, filtered;
    static uint8_t editing;

    if (!g_settings_mode || g_current_duty != 0U ||
        g_buttons[0].raw_pressed != g_buttons[0].stable_pressed ||
        g_buttons[1].raw_pressed != g_buttons[1].stable_pressed ||
        (g_buttons[0].stable_pressed && g_buttons[1].stable_pressed)) {
        selected = NONE;
        return;
    }

    uint8_t parameter = g_buttons[0].stable_pressed ? ACCEL :
                        g_buttons[1].stable_pressed ? DECEL : LIMIT;
    if (selected != parameter) {
        /* Не переносим остаток фильтра от предыдущего параметра. */
        selected = parameter;
        anchor = filtered = raw;
        editing = 0U;
        return;
    }
    filtered = (uint16_t)((3U * filtered + raw + 2U) / 4U);
    if (!editing) {
        int delta = (int)filtered - (int)anchor;
        if (delta > -MOVE_THRESHOLD && delta < MOVE_THRESHOLD) {
            return;
        }
        editing = 1U;
    }
    if (selected == ACCEL) {
        g_acceleration_ms = scale_adc_to_range(filtered, RAMP_MIN_MS, RAMP_MAX_MS);
    } else if (selected == DECEL) {
        g_deceleration_ms = scale_adc_to_range(filtered, RAMP_MIN_MS, RAMP_MAX_MS);
    } else {
        g_max_speed_permille = (uint16_t)(10U * scale_adc_to_range(
            filtered, MAX_SPEED_MIN_PERCENT, MAX_SPEED_MAX_PERCENT));
    }
}

static uint16_t automatic_target(void)
{
    uint32_t target = (uint32_t)g_max_speed_permille *
                      g_profile[g_auto_step].speed_percent;
    return eco_limit((uint16_t)(target / 100U));
}

static void update_automatic_profile(uint32_t now)
{
    if (g_mode != MODE_AUTO || !g_motor_enabled || g_reverse_pending) {
        return;
    }

    uint16_t target = automatic_target();
    if (target != g_auto_wait_target) {
        g_auto_wait_target = target;
        g_auto_target_reached = 0U;
    }

    if (g_current_duty != target) {
        g_auto_target_reached = 0U;
        return;
    }

    if (!g_auto_target_reached) {
        g_auto_target_reached = 1U;
        g_auto_reached_at = now;
        return;
    }

    if ((uint32_t)(now - g_auto_reached_at) >= g_profile[g_auto_step].hold_ms) {
        g_auto_step = (uint8_t)((g_auto_step + 1U) % PROFILE_LENGTH);
        g_auto_wait_target = automatic_target();
        g_auto_target_reached = 0U;
    }
}

static uint16_t desired_duty(uint16_t adc)
{
    if (!g_motor_enabled || g_reverse_pending) {
        return 0U;
    }

    if (g_mode == MODE_AUTO) {
        return automatic_target();
    }

    if (adc <= POT_DEADZONE_ADC) {
        return 0U;
    }

    uint32_t span = 4095U - POT_DEADZONE_ADC;
    uint32_t pos = (uint32_t)adc - POT_DEADZONE_ADC;
    return eco_limit((uint16_t)(1U + ((pos * (uint32_t)(g_max_speed_permille - 1U) + (span / 2U)) / span)));
}

static void ramp_toward(uint16_t target)
{
    static uint32_t remainder;
    static uint8_t was_accelerating;
    if (target == g_current_duty) {
        remainder = 0U;
        return;
    }

    uint8_t accelerating = target > g_current_duty;
    if (accelerating != was_accelerating) {
        remainder = 0U;
        was_accelerating = accelerating;
    }
    uint32_t ramp_time = accelerating ? g_acceleration_ms : g_deceleration_ms;
    uint32_t total = remainder + (uint32_t)g_max_speed_permille * CONTROL_PERIOD_MS;
    uint32_t step = total / ramp_time;
    remainder = total % ramp_time;

    if (target > g_current_duty) {
        uint32_t next = (uint32_t)g_current_duty + step;
        g_current_duty = (uint16_t)(next > target ? target : next);
    } else {
        g_current_duty = (uint16_t)(g_current_duty > step &&
                                    (uint32_t)g_current_duty - step > target
                                    ? g_current_duty - step
                                    : target);
    }
    if (g_current_duty == target) {
        remainder = 0U;
    }
}

static void apply_motor_pwm(uint16_t previous_duty, uint32_t now)
{
    if (g_current_duty == 0U) {
        g_kick_active = 0U;
        Motor_SetPwmPermille(0U);
        return;
    }

    if (previous_duty == 0U) {
        g_kick_active = 1U;
        g_kick_until = now + STARTUP_KICK_MS;
    } else if (g_kick_active && (int32_t)(now - g_kick_until) >= 0) {
        g_kick_active = 0U;
    }

    uint16_t pwm = (uint16_t)(MOTOR_MIN_PWM_PERMILLE +
        (((uint32_t)g_current_duty * (DUTY_MAX_PERMILLE - MOTOR_MIN_PWM_PERMILLE) + 500U) /
         DUTY_MAX_PERMILLE));
    if (g_kick_active && pwm < STARTUP_KICK_PERMILLE) {
        pwm = STARTUP_KICK_PERMILLE;
    }

    Motor_SetPwmPermille(pwm);
}

static void service_reverse(uint32_t now)
{
    if (!g_reverse_pending || g_current_duty != 0U) {
        return;
    }

    if (!g_reverse_waiting) {
        g_reverse_waiting = 1U;
        g_reverse_deadline = now + REVERSE_DEADTIME_MS;
        return;
    }

    if ((int32_t)(now - g_reverse_deadline) >= 0) {
        g_reverse ^= 1U;
        Motor_SetDirection(g_reverse);
        g_reverse_pending = 0U;
        g_reverse_waiting = 0U;
        g_auto_target_reached = 0U;
    }
}

int main(void)
{
    Hardware_Init();
    (void)SysTick_Config(SystemCoreClock / 1000U);
    Motor_SetPwmPermille(0U);
    Motor_SetDirection(g_reverse);

    uint32_t last_control = millis();
    uint32_t last_heartbeat = millis();
    uint8_t heartbeat = 0U;
    uint16_t adc_filtered = Potentiometer_Read();

    while (1) {
        uint32_t now = millis();
        if ((uint32_t)(now - last_control) < CONTROL_PERIOD_MS) {
            continue;
        }
        last_control += CONTROL_PERIOD_MS;

        uint16_t adc_raw = Potentiometer_Read();
        adc_filtered = (uint16_t)(((uint32_t)adc_filtered * 3U + adc_raw + 2U) / 4U);
        process_button_events(now);
        if (!g_motor_enabled) {
            eco_limited = 0U;
        } else if (eco_enabled && (uint32_t)(now - eco_start) >= ECO_DELAY_MS) {
            eco_limited = 1U;
        }
        update_settings(adc_raw);

        update_automatic_profile(now);
        uint16_t previous_duty = g_current_duty;
        uint16_t target = desired_duty(adc_filtered);
        ramp_toward(target);
        apply_motor_pwm(previous_duty, now);
        service_reverse(now);

        int32_t sign = g_reverse ? -1 : 1;
        plot_target_pct = sign * ((target + 5) / 10);
        plot_ramp_pct = sign * ((g_current_duty + 5) / 10);
        uint32_t period = TIM3->ARR + 1U;
        plot_pwm_pct = (TIM3->CCR1 * 100U + period / 2U) / period;
        plot_pot_pct = scale_adc_to_range(adc_filtered, 0U, 100U);
        plot_limit_pct = eco_limit(g_max_speed_permille) / 10U;
        plot_reverse = g_reverse;
        plot_mode = g_settings_mode ? 2U : (uint32_t)g_mode;

        if ((uint32_t)(now - last_heartbeat) >= 500U) {
            last_heartbeat = now;
            heartbeat ^= 1U;
        }
        Board_Status_Update(heartbeat, (uint8_t)(g_mode == MODE_AUTO),
                            g_motor_enabled, g_settings_mode || (eco_enabled && heartbeat));
    }
}
