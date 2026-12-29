#include "comms/N64Console.hpp"

#include <Arduino.h>

// N64 controller identity: device 0x0005 (sent 0x05 0x00) + status 0x02 - exactly
// joybus-pio's default_n64_status, i.e. what the pico sends.
//
// Controller Pak commands (0x02 read / 0x03 write) are not handled, as on the
// pico (joybus-pio): they fall into the unknown-command path, which waits for the
// command to finish and sends no reply.
static const uint8_t N64_ID[3] = { 0x05, 0x00, 0x02 };

N64Console::N64Console(uint8_t data_pin) : _io(data_pin) {}

void N64Console::Init() { _io.Init(); }

int N64Console::DetectActive(uint8_t attempts, uint32_t attempt_timeout_ms) {
    _io.BeginListen();  // pulled-up listen: a floating pin reads HIGH

    bool saw_traffic = false;
    bool driving = false;

    // As in joybus-pio's Detect(): each attempt waits for one command, a
    // timeout or an unwanted command uses the attempt up, and an identify
    // starts the count again.
    for (uint8_t attempt = 0; attempt < attempts; attempt++) {
        uint8_t cmd = 0;
        if (!_io.WaitForCommand(&cmd, attempt_timeout_ms)) {
            continue;
        }
        // IRQs are masked from here until each case re-enables them.
        saw_traffic = true;
        if (!driving) {
            // Real low-going traffic: this is a live line. Enable the open-drain
            // driver so we can answer.
            _io.EnableDrive();
            driving = true;
        }

        switch (cmd) {
            case 0x00:  // info / probe
            case 0xFF:  // reset
                _io.SendBytes(N64_ID, sizeof(N64_ID));
                _io.SendStopBit();
                interrupts();
                attempt = 0;
                break;
            case 0x01:  // poll: host accepted us and is polling -> N64
                interrupts();
                return 1;
            default:  // unknown command (incl. pak 0x02/0x03): let it finish, no reply
                _io.WaitLineIdle();
                interrupts();
                break;
        }
    }
    return saw_traffic ? 0 : -1;
}

N64PollStatus N64Console::WaitForPoll() {
    for (;;) {
        // Listen with IRQs MASKED, so a command's first falling edge is caught with
        // no interrupt latency and every bit is sampled 2 us after its real edge -
        // the closest software equivalent of the pico's always-listening PIO.
        // After ~0.5 ms with no command (ListenChunk), open a brief IRQ window so
        // SysTick/USB keep running, then resume listening.
        noInterrupts();
        uint8_t cmd = 0;
        int r = _io.ReadBytesEx(&cmd, 1, _io.ListenChunk());
        if (r <= 0) {
            if (r < 0) _io.WaitLineIdle();  // framing error mid-command: resync
            interrupts();
            __ISB();
            continue;
        }

        switch (cmd) {
            case 0x00:  // info / probe
            case 0xFF:  // reset
                _io.SendBytes(N64_ID, sizeof(N64_ID));
                _io.SendStopBit();
                interrupts();
                break;
            case 0x01:  // poll / status
                // IRQs stay MASKED: caller must SendReport() immediately.
                return N64PollStatus::OK;
            default:  // unknown command (incl. pak 0x02/0x03): let it finish, no reply
                _io.WaitLineIdle();
                interrupts();
                break;
        }
    }
}

void N64Console::SendReport(const n64_report_t *report) {
    // The backend reads inputs and runs the game mode between WaitForPoll() and
    // here (as on the pico), so the poll's stop bit has usually already passed:
    // wait for the line to go idle instead of hunting for the stop-bit edge.
    _io.WaitLineIdle();
    _io.SendBytes(reinterpret_cast<const uint8_t *>(report), sizeof(n64_report_t), false);
    _io.SendStopBit();
    interrupts();
}
