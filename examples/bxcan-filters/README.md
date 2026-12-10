# bxCAN filter banks and register-level transmit/receive (silent loopback)

Article: [STM32 bxCAN: Filter Configuration and Message Handling](https://blog.carrese.eu/articles/2026-06-09-stm32-bxcan-filter-config-message-handling/)

The article's register-level filter set-up (bank 0: 32-bit mask), mailbox transmit and FIFO0 receive, plus two more
banks that show the other layouts: bank 1 in 32-bit list mode and bank 2 in 16-bit mask mode routed to FIFO1.
CAN1 runs in silent loopback (`BTR.SILM` + `BTR.LBKM`), so no transceiver, second node or termination is needed and
nothing is driven on the bus. Seven frames are sent; only the ones the filters accept must arrive.

| Frame ID | Bank | Mode | FIFO | Received |
|---|---|---|---|---|
| 0x200 | 0 | 32-bit mask, exact | 0 | yes |
| 0x321, 0x555 | 1 | 32-bit list | 0 | yes |
| 0x105 | 2 | 16-bit mask (0x100..0x10F, standard IDs) | 1 | yes |
| 0x400, 0x201, 0x123 | - | - | - | dropped |

| | |
|---|---|
| MCU / board | STM32F407 on STM32F4-Discovery, 168 MHz from the 8 MHz HSE (`common/f4discovery.h`), APB1 = 42 MHz |
| Bit timing | prescaler 21, 1 + 11 + 4 = 16 tq: 125 kbit/s, sample point 75 % |
| Pins | PB8 = CAN1_RX, PB9 = CAN1_TX (AF9) are configured but unused in loopback; for a real bus add a transceiver and clear `LBKM`/`SILM` |
| Check | green LED (PD12) on / `self_test_ok` = 1: exactly four frames received, in the expected FIFO with the right data. Red (PD14) = failure, see `fail_mask`; `rx_log[]` holds the received frames |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes (RM0090, bxCAN chapter; the CMSIS names are in `stm32f407xx.h`).

- The filters are configured in *filter* initialisation mode, `CAN_FMR.FINIT` (set after reset, must be cleared to make the
  filters active), not with `MCR.INRQ`/`MSR.INAK`, which is the CAN core's own initialisation mode (needed for `BTR`
  and the test modes).
- The HAL filter fields are the high and low half-words of the 32-bit filter register, not a "nibble-swapped" format: a
  standard ID goes in `FilterIdHigh` shifted left by 5.
- CMSIS names: `sTxMailBox`, `sFIFOMailBox`, `CAN_TI0R_TXRQ` (there is no `CAN_TIxR_TXRQ`), `CAN_BTR_SILM`/`CAN_BTR_LBKM`.
- 16-bit mask mode: `FR[15:0]` is the ID and `FR[31:16]` the mask, not the other way round.
- 125 kbit/s at 42 MHz APB1 needs prescaler 21 with BS1 = 11, BS2 = 4.
- bxCAN is not on the F401 or on the G4/H7 (these have FDCAN), so the dual-board example uses F4 devices with bxCAN.

Example choices, not in the article: the frames are sent with 8 data bytes (`data[i] = id + i`) so that the receive path can be checked
byte by byte; the second 16-bit pair of bank 2 is set to the unused ID 0x7FF so that it cannot match by accident; FIFO1 is
polled from `main` while FIFO0 uses its interrupt.
