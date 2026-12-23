#ifndef INIT_H_
#define INIT_H_

#include <stdint.h>
#include "stm32f4xx.h"

/* Раскладка для STM32F4DISCOVERY / STM32F407VG.
 * USER-кнопка платы: PA0, активный высокий уровень.
 * Внешние кнопки: PA1/PA2, замыкание на GND.
 */
#define BUTTON_MANUAL_PIN          1U  /* PA1: выбор ручного режима */
#define BUTTON_AUTO_PIN            2U  /* PA2: выбор авто режима */
#define BUTTON_SETUP_PIN           0U  /* PA0: USER-кнопка, настройки */
#define POTENTIOMETER_PIN          4U  /* PA4: движок потенциометра */
#define POTENTIOMETER_ADC_CHANNEL  4U
#define PWM_PIN                    6U  /* PA6: TIM3_CH1 */
#define L298_IN1_PIN               0U  /* PB0: L298N IN1 */
#define L298_IN2_PIN               1U  /* PB1: L298N IN2 */
#define MOTOR_PWM_FREQUENCY_HZ     2000U

void Hardware_Init(void);
uint8_t Button_IsHigh(uint32_t pin);
uint16_t Potentiometer_Read(void);
void Motor_SetPwmPermille(uint16_t duty_permille);
void Motor_SetDirection(uint8_t reverse);
void Board_Status_Update(uint8_t heartbeat, uint8_t auto_mode,
                         uint8_t motor_enabled, uint8_t settings_mode);

#endif /* INIT_H_ */
