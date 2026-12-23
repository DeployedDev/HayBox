#include "reboot.hpp"

#include "stdlib.hpp"

#include <Arduino.h>

/*
 * Rebooting into the bootloader (the Configurator's CMD_REBOOT_BOOTLOADER, the
 * equivalent of the pico's reset_usb_boot()).
 *
 * The Frame1's own bootloader at 0x08000000 only enters DFU when Up is held at
 * power-on, and has no known software trigger. The STM32F303 also has ST's ROM
 * bootloader in system memory, which speaks USB DFU as well (0483:df11) and
 * takes the same dfu-util command. So: leave a request word in RAM, reset, and
 * on the way back up - before the Arduino core has set up clocks or peripherals
 * - jump into the ROM bootloader if the request is there.
 *
 * The request lives in the first word of CCM RAM (0x10000000), which the
 * linker script defines but never places anything in, and which keeps its
 * contents across a reset.
 */
namespace {
constexpr uint32_t kDfuRequestMagic = 0xDF00B007UL;
constexpr uint32_t kSystemMemoryBase = 0x1FFFD800UL;  // STM32F303xD/E (AN2606)
volatile uint32_t *const dfu_request = reinterpret_cast<volatile uint32_t *>(0x10000000UL);
}  // namespace

// Runs before the Arduino core's premain() (constructor priority 101), i.e.
// before HAL_Init() and SystemClock_Config().
extern "C" __attribute__((constructor(100))) void frame1_dfu_request_check(void) {
    if (*dfu_request != kDfuRequestMagic) {
        return;
    }
    *dfu_request = 0;

    __disable_irq();
    for (uint32_t i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFUL;
        NVIC->ICPR[i] = 0xFFFFFFFFUL;
    }
    SysTick->CTRL = 0;

    // The ROM bootloader expects reset-default clocks and peripherals; the
    // Frame1 bootloader runs before us and may have left something on.
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {
    }
    RCC->CFGR = 0;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {
    }
    RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_HSEON | RCC_CR_CSSON | RCC_CR_HSEBYP);
    RCC->CFGR2 = 0;
    RCC->CIR = 0;
    RCC->APB1RSTR = 0xFFFFFFFFUL;
    RCC->APB1RSTR = 0;
    RCC->APB2RSTR = 0xFFFFFFFFUL;
    RCC->APB2RSTR = 0;

    // Map system memory at address 0, as the BOOT0 pin would, and enter it the
    // way a reset does: its stack pointer, then its reset vector.
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    SYSCFG->CFGR1 = (SYSCFG->CFGR1 & ~SYSCFG_CFGR1_MEM_MODE) | SYSCFG_CFGR1_MEM_MODE_0;
    const uint32_t *system_memory = reinterpret_cast<const uint32_t *>(kSystemMemoryBase);
    SCB->VTOR = 0;
    __DSB();
    __ISB();
    __set_MSP(system_memory[0]);
    __enable_irq();  // the ROM bootloader's USB DFU is interrupt driven
    reinterpret_cast<void (*)(void)>(system_memory[1])();
    for (;;) {
    }
}

void reboot_firmware() {
    NVIC_SystemReset();
}

void reboot_bootloader() {
    __disable_irq();
    *dfu_request = kDfuRequestMagic;
    __DSB();
    NVIC_SystemReset();
}
