/*
 * NVIC priority grouping: PRIGROUP, preempt priority vs subpriority (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-05-30-stm32-nvic-priority-grouping/
 *
 * The article's HAL calls (priority groups, InterruptPriorities_Init(), the runtime read-back)
 * are used as they are. The test needs no peripheral: TIM2 and USART1 are only used as two
 * interrupt lines that are pended by software. TIM2's handler pends USART1 and checks whether
 * USART1's handler ran *inside* it (preemption) or only after it returned (tail-chain).
 *
 * Board: WeAct Black Pill STM32F401, 16 MHz HSI. LED PC13 (active low): after the test it is
 * on if every case behaved as expected, and blinks fast otherwise. Results are also in the
 * variables `cases[]`, `prigroup`, `ip_*` (read them with the debugger).
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "stm32f4xx_hal.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
void InterruptPriorities_Init(void)
{
    /* 4 preempt bits, 0 subpriority -- clean FreeRTOS port */
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);

    /* SPI1: gyroscope DMA -- highest urgency */
    HAL_NVIC_SetPriority(SPI1_IRQn, 0, 0);
    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 0, 0);

    /* EXTI0: safety button */
    HAL_NVIC_SetPriority(EXTI0_IRQn, 1, 0);

    /* USB CDC */
    HAL_NVIC_SetPriority(OTG_FS_IRQn, 2, 0);

    /* I2C1: sensor polling */
    HAL_NVIC_SetPriority(I2C1_EV_IRQn, 3, 0);
    HAL_NVIC_SetPriority(I2C1_ER_IRQn, 3, 0);
}
/* ---- End of the article's code ---- */

/* The article's "Verifying PRIGROUP at runtime" snippet, with the printf() calls replaced by
 * variables to look at in the debugger. FIX: the article read NVIC_GetPriority(), which returns
 * the priority already shifted down to the implemented bits (0x2, not 0x20); the register
 * itself is NVIC->IP[]. */
volatile uint32_t aircr, prigroup, ip_spi1, ip_usart1;

static void read_back(void)
{
    aircr = SCB->AIRCR;
    prigroup = (aircr >> 8) & 0x07;
    ip_spi1 = NVIC->IP[SPI1_IRQn];
    ip_usart1 = NVIC->IP[USART1_IRQn];
}

/* ---- Preemption test ---- */
static volatile uint32_t b_done, inside;

void TIM2_IRQHandler(void)            /* "A": the running interrupt */
{
    b_done = 0;
    NVIC_SetPendingIRQ(USART1_IRQn);  /* pend "B" while A is running */
    __DSB();
    __ISB();                          /* if B may preempt A, it has run by now */
    inside = b_done;
}

void USART1_IRQHandler(void)          /* "B": the interrupt that tries to preempt */
{
    b_done = 1;
}

struct test_case {
    uint32_t group;                   /* HAL NVIC_PRIORITYGROUP_x value (= PRIGROUP) */
    uint8_t  a_pre, a_sub, b_pre, b_sub;
    uint8_t  expect_preempt;
    uint8_t  expect_ip_a, expect_ip_b;/* expected NVIC->IP values */
    uint8_t  preempted, ip_a, ip_b;   /* results */
};

static struct test_case cases[] = {
    /* the article's "wrong" example: same preempt level, B has the higher subpriority number */
    { NVIC_PRIORITYGROUP_3, 2, 0, 2, 1, 0, 0x40, 0x50, 0, 0, 0 },
    /* the article's "correct" example: 4 preempt bits, B at preempt 1 */
    { NVIC_PRIORITYGROUP_4, 2, 0, 1, 0, 1, 0x20, 0x10, 0, 0, 0 },
    /* same preempt level, B has the lower subpriority number: still no preemption */
    { NVIC_PRIORITYGROUP_3, 2, 1, 2, 0, 0, 0x50, 0x40, 0, 0, 0 },
    /* 3 preempt bits: preempt 1 < 2 does preempt */
    { NVIC_PRIORITYGROUP_3, 2, 1, 1, 0, 1, 0x50, 0x20, 0, 0, 0 },
    /* NVIC_PRIORITYGROUP_0: no preempt bits at all, so nothing preempts anything */
    { NVIC_PRIORITYGROUP_0, 0, 5, 0, 1, 0, 0x50, 0x10, 0, 0, 0 },
    /* NVIC_PRIORITYGROUP_1: 1 preempt bit */
    { NVIC_PRIORITYGROUP_1, 1, 3, 0, 7, 1, 0xB0, 0x70, 0, 0, 0 },
};
#define NCASES (sizeof cases / sizeof cases[0])

static int run_case(struct test_case *c)
{
    HAL_NVIC_SetPriorityGrouping(c->group);
    HAL_NVIC_SetPriority(TIM2_IRQn, c->a_pre, c->a_sub);
    HAL_NVIC_SetPriority(USART1_IRQn, c->b_pre, c->b_sub);
    c->ip_a = NVIC->IP[TIM2_IRQn];
    c->ip_b = NVIC->IP[USART1_IRQn];

    b_done = 0;
    inside = 0;
    NVIC_SetPendingIRQ(TIM2_IRQn);
    __DSB();
    __ISB();
    while (!b_done) { }               /* B always runs, at the latest after A returns */
    c->preempted = (uint8_t)inside;

    return c->preempted == c->expect_preempt && c->ip_a == c->expect_ip_a
        && c->ip_b == c->expect_ip_b;
}

int main(void)
{
    led_init();

    InterruptPriorities_Init();
    read_back();                      /* PRIGROUP = 3 for NVIC_PRIORITYGROUP_4 */
    int ok = (prigroup == 3) && ip_spi1 == 0x00;

    NVIC_EnableIRQ(TIM2_IRQn);
    NVIC_EnableIRQ(USART1_IRQn);
    for (unsigned i = 0; i < NCASES; i++) {
        if (!run_case(&cases[i])) { ok = 0; }
    }

    if (ok) {
        led_on();
        for (;;) { }
    }
    for (;;) { led_blink(1, 100); }
}
