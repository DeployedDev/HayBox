#include "joybus.hpp"

#include "gpio.hpp"

#include <stm32f3xx.h>

/* Line timing. The console sends at ~200 kbit/s (5 us bits); controllers reply at 250 kbit/s
 * (4 us bits). Each bit starts with a falling edge and is read 2 us later:
 * 0 = 3 us low / 1 us high, 1 = 1 us low / 3 us high. Every message ends with a stop bit
 * that is a single short low pulse. */
static constexpr uint32_t sample_delay_us = 2;
static constexpr uint32_t reply_delay_us = 2;      // after the console's stop bit ends
static constexpr uint32_t resync_timeout_us = 400; // a full poll + reply is ~400 us
// When woken by the first falling edge we don't know exactly when it happened (interrupt latency,
// or a short interrupts-off window in the main loop). The first bit is therefore decoded from how
// long the line stays low after we wake: a 1 is low for ~1 us in total, a 0 for ~3 us, so anything
// still low for more than this after wake-up is a 0. Tolerates up to ~1.75 us of wake-up delay.
static constexpr uint32_t first_bit_zero_threshold_ns = 1250;

// Resolved once in init_line() so the timing loops are just register accesses.
static volatile uint32_t *s_idr;
static volatile uint32_t *s_bsrr;
static uint32_t s_mask;
static uint32_t s_line;
static uint32_t s_cyc_per_us;

// The active protocol's command handler, called from the pin interrupt.
static joybus::command_handler_t s_handler = nullptr;

static inline bool line_high() {
    return *s_idr & s_mask;
}
static inline void line_low() {
    *s_bsrr = s_mask << 16;
}
static inline void line_release() {
    *s_bsrr = s_mask;
}
static inline uint32_t us_to_cycles(uint32_t us) {
    return us * s_cyc_per_us;
}

namespace joybus {

void init_line(uint pin) {
    GPIO_TypeDef *port = gpio::port_of(pin);
    s_idr = &port->IDR;
    s_bsrr = &port->BSRR;
    s_line = pin & 0xF;
    s_mask = 1u << s_line;
    s_cyc_per_us = g_cpu_hz / 1000000;

    gpio::init_open_drain(pin, true);
    port->PUPDR = (port->PUPDR & ~(3u << (s_line * 2))) | (1u << (s_line * 2));
}

JOYBUS_RAMFUNC bool wait_idle(uint32_t idle_us, uint32_t timeout_us) {
    uint32_t idle = us_to_cycles(idle_us);
    uint32_t start = cycles();
    uint32_t high_since = start;
    while (true) {
        uint32_t now = cycles();
        if (!line_high()) {
            high_since = now;
        } else if (now - high_since >= idle) {
            return true;
        }
        if (timeout_us && now - start > us_to_cycles(timeout_us)) {
            return false;
        }
    }
}

JOYBUS_RAMFUNC uint receive_bytes(uint8_t *buf, uint len, uint32_t woken, uint32_t first_timeout_us) {
    const uint32_t sample = us_to_cycles(sample_delay_us);
    const uint32_t bit_timeout = us_to_cycles(bit_timeout_us);
    const uint32_t first_timeout = us_to_cycles(first_timeout_us);
    const uint32_t zero_threshold = first_bit_zero_threshold_ns * s_cyc_per_us / 1000;

    for (uint i = 0; i < len; i++) {
        uint8_t byte = 0;
        for (uint b = 0; b < 8; b++) {
            uint32_t fall;
            if (i == 0 && b == 0 && woken != 0) {
                // Pulse-width decode, see first_bit_zero_threshold_ns.
                while (!line_high()) {
                    if (cycles() - woken > bit_timeout) {
                        return 0;
                    }
                }
                byte = (cycles() - woken > zero_threshold) ? 0 : 1;
                continue;
            } else {
                uint32_t wait_start = cycles();
                bool first = (i == 0 && b == 0);
                while (line_high()) {
                    uint32_t waited = cycles() - wait_start;
                    if (first ? waited > first_timeout : waited > bit_timeout) {
                        return i;
                    }
                }
                fall = cycles();
            }
            while (cycles() - fall < sample) {
            }
            byte = (byte << 1) | (line_high() ? 1 : 0);
            while (!line_high()) {
                if (cycles() - fall > bit_timeout) {
                    return i;
                }
            }
        }
        buf[i] = byte;
    }
    return len;
}

/* Consumes the console's stop bit. Returns the cycle count at its rising edge. */
static JOYBUS_RAMFUNC uint32_t receive_stop_bit() {
    const uint32_t timeout = us_to_cycles(bit_timeout_us);
    uint32_t start = cycles();
    while (line_high()) {
        if (cycles() - start > timeout) {
            return cycles();
        }
    }
    start = cycles();
    while (!line_high()) {
        if (cycles() - start > timeout) {
            break;
        }
    }
    return cycles();
}

static JOYBUS_RAMFUNC void send_bytes(const uint8_t *buf, uint len) {
    const uint32_t t1 = us_to_cycles(1);
    const uint32_t t3 = us_to_cycles(3);
    const uint32_t t4 = us_to_cycles(4);

    uint32_t t = cycles();
    for (uint i = 0; i < len; i++) {
        uint8_t byte = buf[i];
        for (uint b = 0; b < 8; b++) {
            bool one = byte & 0x80;
            byte <<= 1;
            line_low();
            while (cycles() - t < t1) {
            }
            if (one) {
                line_release();
            }
            while (cycles() - t < t3) {
            }
            line_release();
            while (cycles() - t < t4) {
            }
            t += t4;
        }
    }
    // Stop bit: 1 us low, then release.
    line_low();
    while (cycles() - t < t1) {
    }
    line_release();
}

JOYBUS_RAMFUNC void reply_after_stop_bit(const uint8_t *buf, uint len) {
    uint32_t target = receive_stop_bit() + us_to_cycles(reply_delay_us);
    while ((int32_t)(cycles() - target) < 0) {
    }
    send_bytes(buf, len);
}

void start_irq(uint pin, command_handler_t handler) {
    // The interrupt handler below is hard-wired to EXTI3, which is the Frame1's joybus pin (PD3).
    if ((pin & 0xF) != 3 || handler == nullptr) {
        return;
    }
    s_handler = handler;

    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    uint32_t port_index = pin >> 4;
    SYSCFG->EXTICR[0] = (SYSCFG->EXTICR[0] & ~SYSCFG_EXTICR1_EXTI3) | (port_index << 12);
    EXTI->FTSR |= s_mask;
    EXTI->RTSR &= ~s_mask;
    EXTI->PR = s_mask;
    EXTI->IMR |= s_mask;

    // Highest priority: nothing may delay the reply.
    NVIC_SetPriority(EXTI3_IRQn, 0);
    NVIC_ClearPendingIRQ(EXTI3_IRQn);
    NVIC_EnableIRQ(EXTI3_IRQn);
    __enable_irq();
}

} // namespace joybus

/* Falling edge on the joybus line: a console command has started. Runs to completion with the
 * highest priority; a whole poll and reply takes ~400 us. */
extern "C" JOYBUS_RAMFUNC void EXTI3_IRQHandler(void) {
    uint32_t woken = cycles();
    if (s_handler == nullptr || s_handler(woken ? woken : 1, 0) < 0) {
        // Woken mid-message or by noise: skip the rest of whatever is on the line.
        joybus::wait_idle(joybus::idle_before_receive_us, resync_timeout_us);
    }
    // Our own reply generated falling edges too; drop them.
    EXTI->PR = 1u << s_line;
    NVIC_ClearPendingIRQ(EXTI3_IRQn);
}
