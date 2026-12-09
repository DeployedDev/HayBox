#include "joybus_n64.hpp"

#include "joybus.hpp"

#include <stm32f3xx.h>

#define RAMFUNC JOYBUS_RAMFUNC

enum class N64Command {
    PROBE = 0x00,
    RESET = 0xFF,
    POLL = 0x01,
    // 0x02 / 0x03 (controller pak read/write) are deliberately not answered: no pak is emulated,
    // and the status reply says none is inserted.
};

// Standard controller (0x0500), no pak inserted (0x02): joybus-pio's default N64 status.
static constexpr uint8_t n64_status[3] = { 0x05, 0x00, 0x02 };

// Shared with the interrupt.
static volatile n64_report_t s_report = default_n64_report;
static volatile uint32_t s_poll_count = 0;

/* Handles one console command, see joybus::command_handler_t. */
static RAMFUNC int handle_command(uint32_t woken, uint32_t first_timeout_us) {
    uint8_t cmd;
    if (joybus::receive_bytes(&cmd, 1, woken, first_timeout_us) != 1) {
        return -1;
    }
    switch ((N64Command)cmd) {
        case N64Command::PROBE:
        case N64Command::RESET:
            joybus::reply_after_stop_bit(n64_status, sizeof(n64_status));
            return cmd;
        case N64Command::POLL: {
            n64_report_t report;
            for (uint i = 0; i < sizeof(n64_report_t); i++) {
                ((uint8_t *)&report)[i] = ((volatile uint8_t *)&s_report)[i];
            }
            joybus::reply_after_stop_bit((const uint8_t *)&report, sizeof(report));
            s_poll_count = s_poll_count + 1;
            return cmd;
        }
        default:
            return -1;
    }
}

N64Console::N64Console(uint pin) : _pin(pin) {
    joybus::init_line(pin);
}

bool N64Console::Detect() {
    for (uint attempts = 0; attempts < 10; attempts++) {
        if (!joybus::wait_idle(joybus::idle_before_receive_us, 10000)) {
            continue;
        }
        if (handle_command(0, 10000) == (int)N64Command::POLL) {
            return true;
        }
    }
    return false;
}

void N64Console::Start() {
    joybus::start_irq(_pin, &handle_command);
}

void N64Console::SetReport(const n64_report_t &report) {
    __disable_irq();
    for (uint i = 0; i < sizeof(n64_report_t); i++) {
        ((volatile uint8_t *)&s_report)[i] = ((const uint8_t *)&report)[i];
    }
    __enable_irq();
}

uint32_t N64Console::PollCount() {
    return s_poll_count;
}
