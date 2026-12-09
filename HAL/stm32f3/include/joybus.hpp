#ifndef _HAL_JOYBUS_HPP
#define _HAL_JOYBUS_HPP

#include "stdlib.hpp"

/* Shared joybus line layer for the GameCube and N64 controller devices (joybus_gc.cpp,
 * joybus_n64.cpp): one open-drain pin, bit-banged with the DWT cycle counter.
 *
 * Every console command is handled inside the pin's falling-edge interrupt (EXTI3, the Frame1's
 * PD3), by whichever protocol handler was passed to start_irq(). Only one protocol is active at a
 * time. */

#define JOYBUS_RAMFUNC __attribute__((section(".ramfunc"), noinline))

namespace joybus {

static constexpr uint32_t bit_timeout_us = 8; // longest gap allowed inside a message
static constexpr uint32_t idle_before_receive_us = 20;

/* Handles one console command. woken is the cycle count when its first falling edge woke us, or 0
 * if the caller is polling and the command hasn't started yet. Returns the command byte, or -1 if
 * nothing valid was received. Runs from RAM. */
typedef int (*command_handler_t)(uint32_t woken, uint32_t first_timeout_us);

/* Resolves the pin's registers and makes it an open-drain output with the pull-up on: writing 1
 * releases the line to the console's pull-up, and IDR still reads the true line level. */
void init_line(uint pin);

/* Waits until the line has been high for idle_us without interruption. */
bool wait_idle(uint32_t idle_us, uint32_t timeout_us);

/* Receives up to len bytes. If woken is nonzero, the first bit's falling edge already happened
 * shortly before that cycle count (we were woken by it). Otherwise the first edge may take up to
 * first_timeout_us. After that each bit must follow within bit_timeout_us. Returns bytes
 * received. */
uint receive_bytes(uint8_t *buf, uint len, uint32_t woken, uint32_t first_timeout_us);

/* Consumes the console's stop bit, waits the reply delay and sends buf followed by our stop
 * bit. */
void reply_after_stop_bit(const uint8_t *buf, uint len);

/* Hands command handling over to the pin interrupt, with handler answering each command. */
void start_irq(uint pin, command_handler_t handler);

} // namespace joybus

#endif
