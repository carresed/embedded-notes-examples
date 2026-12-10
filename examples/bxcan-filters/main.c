/*
 * bxCAN filter banks (32-bit mask, 32-bit list, 16-bit mask), FIFO0/FIFO1 reception and
 * register-level transmit, in silent loopback mode (STM32F407).
 * Article: https://blog.carrese.eu/articles/2026-06-09-stm32-bxcan-filter-config-message-handling/
 *
 * The "Code from the article" blocks are the register-level filter set-up (bank 0 as in the
 * article, banks 1 and 2 are further modes), the register-level transmit, the register-level
 * receive loop and the FIFO0 interrupt. Changes are marked "FIX:" (the article now has them),
 * glue "BOARD:".
 *
 * Board: STM32F4-Discovery (F407, 168 MHz from the 8 MHz HSE, common/f4discovery.h). APB1 = 42 MHz.
 * No transceiver and no second node needed: CAN1 runs in silent loopback (BTR.LBKM + BTR.SILM),
 * so the frames it sends are received internally and nothing is driven on the bus.
 * (PB8 = CAN1_RX, PB9 = CAN1_TX, AF9, are configured anyway for a later move to normal mode.)
 *
 * Bit timing: 42 MHz / 21 = 2 MHz time quantum, 1 + 11 + 4 = 16 tq -> 125 kbit/s, sample point 75 %.
 *
 * Test: seven frames are sent, standard IDs 0x200 0x321 0x555 0x105 0x400 0x201 0x123.
 *   bank 0 (32-bit mask, FIFO0): ID 0x200 exact          -> 0x200
 *   bank 1 (32-bit list, FIFO0): 0x321 and 0x555         -> 0x321, 0x555
 *   bank 2 (16-bit mask, FIFO1): 0x100..0x10F            -> 0x105
 *   0x400, 0x201 and 0x123 match nothing and are dropped.
 * Result: `self_test_ok` = 1 in the debugger and the green LED (PD12) on (`rx_log[]` holds the
 * received frames); red (PD14) = failure, `fail_mask` tells which check.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "f4discovery.h"

typedef struct { uint16_t id; uint8_t dlc; uint8_t fifo; uint8_t data[8]; } rx_frame_t;
static volatile rx_frame_t rx_log[16];
static volatile uint32_t rx_count;
volatile uint32_t self_test_ok;
volatile uint32_t fail_mask;

/* ---- Code from the article ---- */
static void filters_init(void)
{
    // Enter filter initialisation mode
    // FIX: the filters are configured with FMR.FINIT (set after reset), not MCR.INRQ;
    // FINIT must be cleared again at the end, otherwise no filter is active
    CAN1->FMR |= CAN_FMR_FINIT;

    // Deactivate filter bank 0
    CAN1->FA1R &= ~(1UL << 0);

    // Filter: accept ID 0x200 only (bank 0, 32-bit, mask mode)
    CAN1->FM1R &= ~(1UL << 0);        // Mask mode
    CAN1->FS1R |= (1UL << 0);          // 32-bit
    CAN1->sFilterRegister[0].FR1 = 0x200 << 21;
    CAN1->sFilterRegister[0].FR2 = 0x7FF << 21;  // Mask: keep ID bits
    CAN1->FFA1R &= ~(1UL << 0);
    CAN1->FA1R |= (1UL << 0);

    /* Bank 1: 32-bit list mode, two exact IDs (FR1 and FR2 are both identifiers). */
    CAN1->FA1R &= ~(1UL << 1);
    CAN1->FM1R |=  (1UL << 1);         // list mode
    CAN1->FS1R |=  (1UL << 1);         // 32-bit
    CAN1->sFilterRegister[1].FR1 = 0x321UL << 21;
    CAN1->sFilterRegister[1].FR2 = 0x555UL << 21;
    CAN1->FFA1R &= ~(1UL << 1);        // FIFO0
    CAN1->FA1R |=  (1UL << 1);

    /* Bank 2: 16-bit mask mode, two ID/mask pairs, assigned to FIFO1.
     * FIX: in 16-bit mask mode FR[15:0] is the ID and FR[31:16] its mask (the article had them
     * the other way round). A 16-bit field is STID[10:0] in [15:5], RTR [4], IDE [3], EXID[17:15] [2:0].
     * Pair 0: ID 0x100, mask 0x7F0 and IDE (accepts standard IDs 0x100..0x10F).
     * Pair 1: ID 0x7FF with every bit compared: nothing is ever sent with it. */
    CAN1->FA1R &= ~(1UL << 2);
    CAN1->FM1R &= ~(1UL << 2);         // mask mode
    CAN1->FS1R &= ~(1UL << 2);         // 16-bit
    CAN1->sFilterRegister[2].FR1 = ((uint32_t)((0x7F0u << 5) | 0x08u) << 16) | (0x100u << 5);
    CAN1->sFilterRegister[2].FR2 = ((uint32_t)((0x7FFu << 5) | 0x08u) << 16) | (0x7FFu << 5);
    CAN1->FFA1R |=  (1UL << 2);        // FIFO1
    CAN1->FA1R |=  (1UL << 2);

    // Exit filter initialisation mode (the filters become active)
    CAN1->FMR &= ~CAN_FMR_FINIT;
}

static void can_send(uint32_t std_id, const uint8_t *data)
{
    uint32_t mailbox;
    // Wait for an empty mailbox
    while (!(CAN1->TSR & (CAN_TSR_TME0|CAN_TSR_TME1|CAN_TSR_TME2)));

    if (CAN1->TSR & CAN_TSR_TME0) mailbox = 0;
    else if (CAN1->TSR & CAN_TSR_TME1) mailbox = 1;
    else mailbox = 2;

    // FIX: the CMSIS member is sTxMailBox (the article's first listing wrote TxMailbox)
    CAN1->sTxMailBox[mailbox].TIR = (std_id << 21);  // Standard ID, IDE=0
    CAN1->sTxMailBox[mailbox].TDTR = 8;              // DLC
    CAN1->sTxMailBox[mailbox].TDLR = data[0] | (data[1]<<8) | (data[2]<<16) | (data[3]<<24);
    CAN1->sTxMailBox[mailbox].TDHR = data[4] | (data[5]<<8) | (data[6]<<16) | (data[7]<<24);
    // FIX: the bit is CAN_TI0R_TXRQ (same position in all three mailboxes); CAN_TIxR_TXRQ does not exist
    CAN1->sTxMailBox[mailbox].TIR |= CAN_TI0R_TXRQ;  // Request transmission

    // Poll for completion
    while (!(CAN1->TSR & (CAN_TSR_RQCP0 << (mailbox*8))));
    if (CAN1->TSR & (CAN_TSR_TXOK0 << (mailbox*8))) {
        // Transmission successful
    }
}

/* Register-level reception of one FIFO (the article's loop, written for FIFO0; the example uses it
 * from the FIFO0 interrupt and, with the FIFO1 registers, from the main loop). */
static void rx_fifo0_drain(void)
{
    // Check FIFO0 pending count
    while (CAN1->RF0R & CAN_RF0R_FMP0) {
        // FIX: the CMSIS member is sFIFOMailBox
        uint32_t rir = CAN1->sFIFOMailBox[0].RIR;
        uint32_t rdtr = CAN1->sFIFOMailBox[0].RDTR;
        uint32_t rdlr = CAN1->sFIFOMailBox[0].RDLR;
        uint32_t rdhr = CAN1->sFIFOMailBox[0].RDHR;

        uint16_t std_id = (rir >> 21) & 0x7FF;
        uint8_t dlc = rdtr & 0x0F;
        uint8_t data[8];
        data[0] = rdlr & 0xFF;       data[1] = (rdlr >> 8) & 0xFF;
        data[2] = (rdlr >> 16) & 0xFF; data[3] = (rdlr >> 24) & 0xFF;
        data[4] = rdhr & 0xFF;       data[5] = (rdhr >> 8) & 0xFF;
        data[6] = (rdhr >> 16) & 0xFF; data[7] = (rdhr >> 24) & 0xFF;

        // BOARD: log the frame
        if (rx_count < 16) {
            rx_log[rx_count].id = std_id; rx_log[rx_count].dlc = dlc; rx_log[rx_count].fifo = 0;
            for (int i = 0; i < 8; i++) rx_log[rx_count].data[i] = data[i];
            rx_count++;
        }

        // Release FIFO0 output mailbox
        CAN1->RF0R |= CAN_RF0R_RFOM0;
    }
}

void CAN1_RX0_IRQHandler(void)
{
    rx_fifo0_drain();
}
/* ---- End of the article's code ---- */

/* The same reception for FIFO1 (BOARD: polled from main). */
static void rx_fifo1_drain(void)
{
    while (CAN1->RF1R & CAN_RF1R_FMP1) {
        uint32_t rir = CAN1->sFIFOMailBox[1].RIR;
        uint32_t rdtr = CAN1->sFIFOMailBox[1].RDTR;
        uint32_t rdlr = CAN1->sFIFOMailBox[1].RDLR;
        uint32_t rdhr = CAN1->sFIFOMailBox[1].RDHR;
        __disable_irq();
        if (rx_count < 16) {
            rx_log[rx_count].id = (rir >> 21) & 0x7FF;
            rx_log[rx_count].dlc = rdtr & 0x0F;
            rx_log[rx_count].fifo = 1;
            for (int i = 0; i < 4; i++) {
                rx_log[rx_count].data[i]     = (rdlr >> (8 * i)) & 0xFF;
                rx_log[rx_count].data[4 + i] = (rdhr >> (8 * i)) & 0xFF;
            }
            rx_count++;
        }
        __enable_irq();
        CAN1->RF1R |= CAN_RF1R_RFOM1;
    }
}

static void can_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_CAN1EN | RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;

    /* PB8 = CAN1_RX, PB9 = CAN1_TX, AF9 */
    GPIOB->MODER = (GPIOB->MODER & ~(GPIO_MODER_MODER8 | GPIO_MODER_MODER9)) | GPIO_MODER_MODER8_1 | GPIO_MODER_MODER9_1;
    GPIOB->AFR[1] = (GPIOB->AFR[1] & ~(0xFFu << 0)) | (9u << 0) | (9u << 4);
    GPIOB->OSPEEDR |= GPIO_OSPEEDER_OSPEEDR8 | GPIO_OSPEEDER_OSPEEDR9;

    /* free-running 1 MHz timer for timeouts */
    TIM2->PSC = 42 * 2 - 1;
    TIM2->ARR = 0xFFFFFFFFu;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;

    CAN1->MCR &= ~CAN_MCR_SLEEP;                         /* leave sleep (reset state) */
    CAN1->MCR |= CAN_MCR_INRQ;
    uint32_t t0 = TIM2->CNT;
    while (!(CAN1->MSR & CAN_MSR_INAK)) { if (TIM2->CNT - t0 > 10000) { fail_mask |= 1u << 0; break; } }

    /* 125 kbit/s at 42 MHz: BRP = 21 - 1, TS1 = 11 - 1, TS2 = 4 - 1, SJW = 1 tq; silent loopback. */
    CAN1->BTR = CAN_BTR_SILM | CAN_BTR_LBKM
              | (0u << CAN_BTR_SJW_Pos) | (3u << CAN_BTR_TS2_Pos) | (10u << CAN_BTR_TS1_Pos) | 20u;
    CAN1->MCR |= CAN_MCR_ABOM;

    filters_init();

    CAN1->IER |= CAN_IER_FMPIE0;                         /* FIFO0 interrupt; FIFO1 is polled */
    NVIC_SetPriority(CAN1_RX0_IRQn, 5);
    NVIC_EnableIRQ(CAN1_RX0_IRQn);

    CAN1->MCR &= ~CAN_MCR_INRQ;
    t0 = TIM2->CNT;
    while (CAN1->MSR & CAN_MSR_INAK) { if (TIM2->CNT - t0 > 10000) { fail_mask |= 1u << 1; break; } }
}

int main(void)
{
    f4disco_clock_168mhz();
    f4disco_leds_init();
    can_init();

    static const uint16_t ids[] = { 0x200, 0x321, 0x555, 0x105, 0x400, 0x201, 0x123 };
    for (unsigned n = 0; n < sizeof ids / sizeof ids[0]; n++) {
        uint8_t d[8];
        for (int i = 0; i < 8; i++) d[i] = (uint8_t)(ids[n] + i);
        can_send(ids[n], d);
        rx_fifo1_drain();
    }
    uint32_t t0 = TIM2->CNT;
    while (TIM2->CNT - t0 < 3000) rx_fifo1_drain();      /* let the last frame settle */

    /* Expect: 0x200, 0x321, 0x555 from FIFO0 (in this order), 0x105 from FIFO1, nothing else. */
    static const uint16_t exp_id[]   = { 0x200, 0x321, 0x555, 0x105 };
    static const uint8_t  exp_fifo[] = { 0, 0, 0, 1 };
    if (rx_count != 4) fail_mask |= 1u << 2;
    for (unsigned i = 0; i < 4 && i < rx_count; i++) {
        if (rx_log[i].id != exp_id[i] || rx_log[i].fifo != exp_fifo[i] || rx_log[i].dlc != 8) fail_mask |= 1u << 3;
        for (int k = 0; k < 8; k++)
            if (rx_log[i].data[k] != (uint8_t)(exp_id[i] + k)) fail_mask |= 1u << 4;
    }
    if (CAN1->RF0R & (CAN_RF0R_FOVR0 | CAN_RF0R_FMP0)) fail_mask |= 1u << 5;

    self_test_ok = (fail_mask == 0);
    f4disco_led_on(self_test_ok ? F4DISCO_LED_GREEN : F4DISCO_LED_RED);
    for (;;) { }
}
