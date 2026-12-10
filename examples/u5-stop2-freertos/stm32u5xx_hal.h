/* BOARD: the article's code calls a few HAL functions. This example uses no HAL, so this header
 * provides the handful of calls the article's code needs, on top of the CMSIS device header. */
#ifndef STM32U5XX_HAL_H
#define STM32U5XX_HAL_H
#include <stdint.h>
#include "stm32u5xx.h"

#define GPIO_PIN_RESET          0u
#define GPIO_PIN_SET            1u
#define PWR_STOPENTRY_WFI       1u

/* Trace output: LD2 (blue) on PB7, high while the MCU is in (or entering) Stop 2. */
#define LP_TRACE_GPIO_Port      GPIOB
#define LP_TRACE_Pin            (1u << 7)

static inline void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t pin, uint32_t state)
{
    port->BSRR = state ? pin : (pin << 16);
}
/* The HAL tick is SysTick, which here is also the FreeRTOS tick. */
static inline void HAL_SuspendTick(void) { SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk; }
static inline void HAL_ResumeTick(void)  { SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk; }

void HAL_PWREx_EnterSTOP2Mode(uint32_t entry);   /* in main.c */

/* Board hooks used by the article, in main.c */
void board_prepare_for_stop2(uint32_t expected_idle_ticks);
void board_restore_after_stop2(void);
void SystemClock_Config(void);
#endif
