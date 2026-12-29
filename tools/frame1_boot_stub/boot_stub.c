/*
 * Frame1 replacement boot stub: a recovery tool for a board whose vendor
 * bootloader has lost its first flash page. See README.md in this folder and
 * "Bootloader, flash layout and recovery" in config/frame1/README.md.
 *
 * Occupies only the first 2 KB flash page (0x08000000-0x080007FF). Tested on
 * a Frame1 Heavy (FRAME1-HEAVY-V2) with HayBox and stock firmware 2.3.1. The
 * Heavy/Light strap rule is implemented but a Light has not been tried.
 *
 * On every reset:
 *   - Up held             -> ST ROM DFU bootloader (system memory)
 *   - no plausible app    -> ST ROM DFU bootloader
 *   - otherwise           -> the app at 0x08020000
 *
 * The Up check runs on the reset-default HSI clock so the ROM bootloader is
 * entered from a clean state. Before starting the app it puts the chip in
 * the state the vendor bootloader hands over (see vendor_handover_state).
 * Uses no static RAM.
 */
typedef unsigned int u32;
#define REG(a) (*(volatile u32 *)(a))

#define RCC_AHBENR   REG(0x40021014u)
#define RCC_APB2ENR  REG(0x40021018u)
#define GPIOB_MODER  REG(0x48000400u)
#define GPIOB_PUPDR  REG(0x4800040Cu)
#define GPIOB_IDR    REG(0x48000410u)
#define GPIOE_MODER  REG(0x48001000u)
#define GPIOE_PUPDR  REG(0x4800100Cu)
#define GPIOE_IDR    REG(0x48001010u)
#define SYSCFG_CFGR1 REG(0x40010000u)
#define SCB_VTOR     REG(0xE000ED08u)

#define APP_BASE      0x08020000u
#define FLASH_END     0x08080000u
#define SYSTEM_MEMORY 0x1FFFD800u /* STM32F303xD/E, AN2606 */

extern u32 _estack;
void Reset_Handler(void);
static void Default_Handler(void) { for (;;) { } }
static void Tick_Handler(void) { } /* 1 ms tick: nothing to do until the app takes over */

__attribute__((section(".isr_vector"), used))
static void (*const vectors[16])(void) = {
    (void (*)(void))&_estack, Reset_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    0, 0, 0, 0, Default_Handler, Default_Handler, 0, Default_Handler, Tick_Handler,
};

static void delay(volatile u32 n) { while (n--) { } }

__attribute__((noreturn)) static void jump(u32 sp, u32 pc) {
    __asm__ volatile("msr msp, %0\n bx %1\n" : : "r"(sp), "r"(pc));
    for (;;) { }
}

#define GPIOC_MODER  REG(0x48000800u)
#define GPIOC_BSRR   REG(0x48000818u)

/* Board setup, copied from what the vendor bootloader does before it reads
 * the Up button (read out of the surviving part of that bootloader):
 *   PC7, PC8 outputs HIGH   - without these the optical switches all read as
 *                             pressed (measured: Up read held with nothing
 *                             pressed until they were driven)
 *   PC14 output HIGH, PC10 output LOW
 *   PE9 (Up) and PB12/PB13 (Heavy/Light straps) inputs with pull-ups
 * The vendor bootloader leaves all of this in place when it starts the app,
 * and the app relies on it, so this stub leaves it in place too. */
static void board_setup(void) {
    RCC_AHBENR |= (1u << 18) | (1u << 19) | (1u << 21); /* GPIOB, GPIOC, GPIOE clocks */
    delay(100);
    GPIOC_BSRR = (1u << 7) | (1u << 8) | (1u << 14) | (1u << (10 + 16));
    GPIOC_MODER = (GPIOC_MODER & ~((3u << 14) | (3u << 16) | (3u << 20) | (3u << 28))) |
                  (1u << 14) | (1u << 16) | (1u << 20) | (1u << 28);
    GPIOB_MODER &= ~((3u << 24) | (3u << 26));
    GPIOB_PUPDR = (GPIOB_PUPDR & ~((3u << 24) | (3u << 26))) | (1u << 24) | (1u << 26);
    GPIOE_MODER &= ~(3u << 18);
    GPIOE_PUPDR = (GPIOE_PUPDR & ~(3u << 18)) | (1u << 18);
}

/* Same rule as the app and the vendor bootloader: PB12/PB13 both low = Heavy,
 * buttons read HIGH when pressed; otherwise buttons read LOW when pressed.
 * The vendor bootloader waits 100 ms before reading; so does this. Up counts
 * as held only if every one of 16 samples over about 16 ms agrees. */
static int up_held(void) {
    delay(100000); /* roughly 100 ms on HSI */
    for (int i = 0; i < 16; i++) {
        u32 b = GPIOB_IDR, e = GPIOE_IDR;
        int active_high = ((b >> 12) & 3u) == 0;
        int level = (e >> 9) & 1u;
        if (level != active_high) {
            return 0;
        }
        delay(1000);
    }
    return 1;
}

__attribute__((noreturn)) static void enter_rom_dfu(void) {
    RCC_APB2ENR |= 1u;                                   /* SYSCFG clock */
    SYSCFG_CFGR1 = (SYSCFG_CFGR1 & ~3u) | 1u;            /* map system memory at 0 */
    SCB_VTOR = 0;
    const u32 *sys = (const u32 *)SYSTEM_MEMORY;
    jump(sys[0], sys[1]);
}

#define RCC_CR       REG(0x40021000u)
#define RCC_CFGR     REG(0x40021004u)
#define RCC_APB1ENR  REG(0x4002101Cu)
#define RCC_CFGR2    REG(0x4002102Cu)
#define FLASH_ACR    REG(0x40022000u)
#define SCB_AIRCR    REG(0xE000ED0Cu)
#define SCB_SHPR3    REG(0xE000ED20u)
#define SYST_CSR     REG(0xE000E010u)
#define SYST_RVR     REG(0xE000E014u)
#define SYST_CVR     REG(0xE000E018u)

static int wait_set(volatile u32 *reg, u32 mask) {
    for (u32 n = 400000; n; n--) { /* a few hundred ms at most */
        if (*reg & mask) {
            return 1;
        }
    }
    return 0;
}

/* Leave the chip the way the vendor bootloader leaves it when it starts the
 * app (values read out of the vendor bootloader's HAL_Init / clock config):
 *   - SYSCFG and PWR clocks on, all six GPIO port clocks on
 *   - flash prefetch on, 2 wait states
 *   - 8 MHz crystal (HSE) x9 PLL = 72 MHz system clock, APB1 = /2, HSI left on,
 *     USB clock = PLL / 1.5
 *   - interrupt priority grouping 3, SysTick at 1 ms with its interrupt on
 *   - vector table left at the start of flash; the app moves it
 * If the crystal or PLL does not come up in time, give up quietly and start
 * the app on the power-on clock instead (tested: HayBox runs that way too). */
static void vendor_handover_state(void) {
    RCC_APB2ENR |= 1u;
    RCC_APB1ENR |= 1u << 28;
    RCC_AHBENR |= 0x3Fu << 17;
    FLASH_ACR |= 1u << 4;
    SCB_AIRCR = 0x05FA0300u;

    RCC_CR |= 1u << 16; /* HSE on */
    if (!wait_set(&RCC_CR, 1u << 17)) {
        RCC_CR &= ~(1u << 16);
        return;
    }
    RCC_CFGR2 &= ~0xFu;                                             /* PREDIV /1 */
    RCC_CFGR = (RCC_CFGR & ~((3u << 15) | (0xFu << 18) | (1u << 22))) |
               (1u << 16) | (7u << 18);                             /* PLL = HSE x9 */
    RCC_CR |= 1u << 24;                                             /* PLL on */
    if (!wait_set(&RCC_CR, 1u << 25)) {
        RCC_CR &= ~((1u << 24) | (1u << 16));
        return;
    }
    FLASH_ACR = (FLASH_ACR & ~7u) | 2u;                             /* 2 wait states */
    RCC_CFGR = (RCC_CFGR & ~((0xFu << 4) | (7u << 8) | (7u << 11))) | (4u << 8); /* APB1 /2 */
    RCC_CFGR = (RCC_CFGR & ~3u) | 2u;                               /* switch to PLL */
    for (u32 n = 400000; n && ((RCC_CFGR >> 2) & 3u) != 2u; n--) { }

    SCB_SHPR3 &= 0x00FFFFFFu; /* SysTick priority 0 */
    SYST_RVR = 72000u - 1u;
    SYST_CVR = 0;
    SYST_CSR = 7u;
}

void Reset_Handler(void) {
    const u32 *app = (const u32 *)APP_BASE;
    u32 sp = app[0], pc = app[1];
    int app_ok = sp > 0x20000000u && sp <= 0x20010000u && (sp & 3u) == 0 &&
                 pc >= APP_BASE && pc < FLASH_END && (pc & 1u);

    board_setup();
    if (!app_ok || up_held()) {
        enter_rom_dfu();
    }
    vendor_handover_state();
    jump(sp, pc);
}
