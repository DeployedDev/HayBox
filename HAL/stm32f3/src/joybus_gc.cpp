#include "joybus_gc.hpp"

#include "joybus.hpp"

#include <stm32f3xx.h>

#define RAMFUNC JOYBUS_RAMFUNC

using joybus::bit_timeout_us;
using joybus::idle_before_receive_us;
using joybus::receive_bytes;
using joybus::reply_after_stop_bit;
using joybus::wait_idle;

enum class GamecubeCommand {
    PROBE = 0x00,
    RESET = 0xFF,
    ORIGIN = 0x41,
    RECALIBRATE = 0x42,
    POLL = 0x40,
};

typedef struct __attribute__((packed)) {
    gc_report_t initial_inputs;
    uint8_t reserved0;
    uint8_t reserved1;
} gc_origin_t;

static constexpr uint8_t gc_status[3] = { 0x09, 0x00, 0x03 };

// Shared with the interrupt.
static volatile gc_report_t s_report = default_gc_report;
static volatile bool s_rumble = false;
static volatile uint32_t s_poll_count = 0;

static RAMFUNC void send_origin() {
    gc_origin_t origin = { default_gc_report, 0, 0 };
    reply_after_stop_bit((const uint8_t *)&origin, sizeof(origin));
}

/* Handles one console command. woken is the cycle count when its first falling edge woke us, or 0
 * if the caller is polling and the command hasn't started yet. Returns the command byte, or -1 if
 * nothing valid was received. */
static RAMFUNC int handle_command(uint32_t woken, uint32_t first_timeout_us) {
    uint8_t cmd;
    if (receive_bytes(&cmd, 1, woken, first_timeout_us) != 1) {
        return -1;
    }
    switch ((GamecubeCommand)cmd) {
        case GamecubeCommand::PROBE:
        case GamecubeCommand::RESET:
            reply_after_stop_bit(gc_status, sizeof(gc_status));
            return cmd;
        case GamecubeCommand::ORIGIN:
            send_origin();
            return cmd;
        case GamecubeCommand::RECALIBRATE: {
            uint8_t rest[2];
            if (receive_bytes(rest, 2, 0, bit_timeout_us) != 2) {
                return -1;
            }
            send_origin();
            return cmd;
        }
        case GamecubeCommand::POLL: {
            uint8_t rest[2];
            // Second byte is the reading mode. Like joybus-pio, the report is always sent in mode
            // 3, the native layout Melee uses.
            if (receive_bytes(rest, 2, 0, bit_timeout_us) != 2 || rest[0] > 0x07) {
                return -1;
            }
            gc_report_t report;
            for (uint i = 0; i < sizeof(gc_report_t); i++) {
                ((uint8_t *)&report)[i] = ((volatile uint8_t *)&s_report)[i];
            }
            reply_after_stop_bit((const uint8_t *)&report, sizeof(report));
            s_rumble = rest[1] & 0x01;
            s_poll_count = s_poll_count + 1;
            return cmd;
        }
        default:
            return -1;
    }
}

GamecubeConsole::GamecubeConsole(uint pin) : _pin(pin) {
    joybus::init_line(pin);
}

bool GamecubeConsole::Detect() {
    for (uint attempts = 0; attempts < 10; attempts++) {
        if (!wait_idle(idle_before_receive_us, 10000)) {
            continue;
        }
        int cmd = handle_command(0, 10000);
        if (cmd == (int)GamecubeCommand::ORIGIN || cmd == (int)GamecubeCommand::RECALIBRATE ||
            cmd == (int)GamecubeCommand::POLL) {
            return true;
        }
    }
    return false;
}

void GamecubeConsole::Start() {
    joybus::start_irq(_pin, &handle_command);
}

void GamecubeConsole::SetReport(const gc_report_t &report) {
    __disable_irq();
    for (uint i = 0; i < sizeof(gc_report_t); i++) {
        ((volatile uint8_t *)&s_report)[i] = ((const uint8_t *)&report)[i];
    }
    __enable_irq();
}

bool GamecubeConsole::RumbleOn() {
    return s_rumble;
}

uint32_t GamecubeConsole::PollCount() {
    return s_poll_count;
}
