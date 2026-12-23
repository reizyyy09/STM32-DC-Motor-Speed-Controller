#include "init.h"

static void configure_gpio_input_pullup(GPIO_TypeDef *port, uint32_t pin)
{
    port->MODER &= ~(3UL << (pin * 2U));
    port->PUPDR = (port->PUPDR & ~(3UL << (pin * 2U))) |
                  (1UL << (pin * 2U));
}

void Hardware_Init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN |
                    RCC_AHB1ENR_GPIODEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->AHB1ENR;

    configure_gpio_input_pullup(GPIOA, BUTTON_MANUAL_PIN);
    configure_gpio_input_pullup(GPIOA, BUTTON_AUTO_PIN);
    GPIOA->MODER &= ~(3UL << (BUTTON_SETUP_PIN * 2U));
    GPIOA->PUPDR &= ~(3UL << (BUTTON_SETUP_PIN * 2U));

    GPIOA->MODER |= (3UL << (POTENTIOMETER_PIN * 2U));
    GPIOA->PUPDR &= ~(3UL << (POTENTIOMETER_PIN * 2U));


    GPIOA->MODER = (GPIOA->MODER & ~(3UL << (PWM_PIN * 2U))) |
                   (2UL << (PWM_PIN * 2U));
    GPIOA->OTYPER &= ~(1UL << PWM_PIN);
    GPIOA->OSPEEDR |= (3UL << (PWM_PIN * 2U));
    GPIOA->PUPDR &= ~(3UL << (PWM_PIN * 2U));
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(15UL << (PWM_PIN * 4U))) |
                    (2UL << (PWM_PIN * 4U));

    const uint32_t direction_pins = (1UL << L298_IN1_PIN) | (1UL << L298_IN2_PIN);
    GPIOB->MODER = (GPIOB->MODER & ~((3UL << (L298_IN1_PIN * 2U)) |
                                     (3UL << (L298_IN2_PIN * 2U)))) |
                   (1UL << (L298_IN1_PIN * 2U)) |
                   (1UL << (L298_IN2_PIN * 2U));
    GPIOB->OTYPER &= ~direction_pins;
    GPIOB->PUPDR &= ~((3UL << (L298_IN1_PIN * 2U)) |
                      (3UL << (L298_IN2_PIN * 2U)));
    GPIOB->BSRR = direction_pins << 16U;

    const uint32_t led_pins = 0xFUL << 12U;
    GPIOD->MODER = (GPIOD->MODER & ~(0xFFUL << 24U)) | (0x55UL << 24U);
    GPIOD->OTYPER &= ~led_pins;
    GPIOD->PUPDR &= ~(0xFFUL << 24U);
    GPIOD->BSRR = led_pins << 16U;

    ADC->CCR = (ADC->CCR & ~(3UL << 16U)) | (1UL << 16U);
    ADC1->CR1 = 0U;
    ADC1->CR2 = 0U;
    ADC1->SMPR2 = (ADC1->SMPR2 & ~(7UL << 12U)) | (7UL << 12U);
    ADC1->SQR1 = 0U;
    ADC1->SQR3 = POTENTIOMETER_ADC_CHANNEL;
    ADC1->CR2 |= ADC_CR2_ADON;

    TIM3->CR1 = 0U;
    TIM3->PSC = 0U;
    TIM3->ARR = (SystemCoreClock / MOTOR_PWM_FREQUENCY_HZ) - 1U;
    TIM3->CCR1 = 0U;
    TIM3->CCMR1 = (6UL << 4U) | TIM_CCMR1_OC1PE;
    TIM3->CCER = TIM_CCER_CC1E;
    TIM3->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
}

uint8_t Button_IsHigh(uint32_t pin)
{
    return (uint8_t)((GPIOA->IDR >> pin) & 1UL);
}
    
uint16_t Potentiometer_Read(void)
{
    ADC1->SR = 0U;
    ADC1->CR2 |= ADC_CR2_SWSTART;
    while ((ADC1->SR & ADC_SR_EOC) == 0U) {
        
    }
    return (uint16_t)ADC1->DR;
}

void Motor_SetPwmPermille(uint16_t duty_permille)
{
    if (duty_permille > 1000U) {
        duty_permille = 1000U;
    }
    TIM3->CCR1 = (uint32_t)duty_permille * (TIM3->ARR + 1U) / 1000U;
}

void Motor_SetDirection(uint8_t reverse)
{
    uint32_t reset_pins = (1UL << (L298_IN1_PIN + 16U)) |
                          (1UL << (L298_IN2_PIN + 16U));
    if (reverse) {
        GPIOB->BSRR = reset_pins | (1UL << L298_IN2_PIN);
    } else {
        GPIOB->BSRR = reset_pins | (1UL << L298_IN1_PIN);
    }
}

void Board_Status_Update(uint8_t heartbeat, uint8_t auto_mode,
                         uint8_t motor_enabled, uint8_t settings_mode)
{
    uint32_t set_pins = 0U;
    if (heartbeat) {
        set_pins |= 1UL << 12U; /* Green: main loop heartbeat */
    }
    if (auto_mode) {
        set_pins |= 1UL << 13U; /* Orange: automatic mode */
    }
    if (motor_enabled) {
        set_pins |= 1UL << 14U; /* Red: software run request */
    }
    if (settings_mode) {
        set_pins |= 1UL << 15U; /* Blue: settings mode */
    }

    uint32_t led_pins = 0xFUL << 12U;
    GPIOD->BSRR = set_pins | ((led_pins & ~set_pins) << 16U);
}
