/* BOARD: the article's option-byte function uses ST's L4 HAL, which this repository does not
 * download. This header gives the few HAL names that function needs, with the same meaning, on
 * top of the CMSIS device header (the sequence of FLASH_OB_UserConfig() in stm32l4xx_hal_flash_ex.c).
 * It is included only when I_UNDERSTAND_THIS_IS_IRREVERSIBLE is defined. */
#ifndef HAL_SHIM_H
#define HAL_SHIM_H
#include <stdint.h>
#include "stm32l4xx.h"

typedef enum { HAL_OK = 0, HAL_ERROR = 1 } HAL_StatusTypeDef;
typedef struct { uint32_t OptionType; uint32_t USERType; uint32_t USERConfig; } FLASH_OBProgramInitTypeDef;

#define OPTIONBYTE_USER        0x00000008u
#define OB_USER_IWDG_STOP      FLASH_OPTR_IWDG_STOP
#define OB_USER_IWDG_STDBY     FLASH_OPTR_IWDG_STDBY
#define OB_IWDG_STOP_FREEZE    0x00000000u
#define OB_IWDG_STDBY_FREEZE   0x00000000u

static inline void shim_wait(void) { while (FLASH->SR & FLASH_SR_BSY) { } }

static inline HAL_StatusTypeDef HAL_FLASH_Unlock(void)
{
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = 0x45670123u;
        FLASH->KEYR = 0xCDEF89ABu;
    }
    return (FLASH->CR & FLASH_CR_LOCK) ? HAL_ERROR : HAL_OK;
}
static inline HAL_StatusTypeDef HAL_FLASH_Lock(void) { FLASH->CR |= FLASH_CR_LOCK; return HAL_OK; }
static inline HAL_StatusTypeDef HAL_FLASH_OB_Unlock(void)
{
    if (FLASH->CR & FLASH_CR_OPTLOCK) {
        FLASH->OPTKEYR = 0x08192A3Bu;
        FLASH->OPTKEYR = 0x4C5D6E7Fu;
    }
    return (FLASH->CR & FLASH_CR_OPTLOCK) ? HAL_ERROR : HAL_OK;
}
static inline HAL_StatusTypeDef HAL_FLASH_OB_Lock(void) { FLASH->CR |= FLASH_CR_OPTLOCK; return HAL_OK; }

static inline HAL_StatusTypeDef HAL_FLASHEx_OBProgram(const FLASH_OBProgramInitTypeDef *ob)
{
    if (ob->OptionType != OPTIONBYTE_USER) return HAL_ERROR;
    shim_wait();
    uint32_t mask = ob->USERType & (FLASH_OPTR_IWDG_STOP | FLASH_OPTR_IWDG_STDBY);  /* only these two */
    FLASH->OPTR = (FLASH->OPTR & ~mask) | (ob->USERConfig & mask);
    FLASH->CR |= FLASH_CR_OPTSTRT;
    shim_wait();
    return (FLASH->SR & (FLASH_SR_OPTVERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR)) ? HAL_ERROR : HAL_OK;
}
static inline HAL_StatusTypeDef HAL_FLASH_OB_Launch(void)
{
    FLASH->CR |= FLASH_CR_OBL_LAUNCH;      /* system reset: does not return when it works */
    shim_wait();
    return HAL_OK;
}
#endif
