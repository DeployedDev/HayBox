#ifndef _COMMS_N64CONSOLE_HPP
#define _COMMS_N64CONSOLE_HPP

#include "comms/JoybusIO.hpp"
#include "comms/n64_report.hpp"

#include <stdint.h>

/*
 * STM32 (Frame1) N64 Joybus device. Validated through a Raphnet N64-to-USB
 * adapter (HID mode and raphnetraw); not yet on a real console.
 *
 * Shares the single-wire transport (JoybusIO) and data pin with GameCube; adds
 * N64 command handling (0x00/0xFF ID, 0x01 poll). The Controller Pak
 * (rumble/mempak, commands 0x02/0x03) is NOT implemented - identity reports no
 * pak, and pak reads/writes are left unanswered, as on the pico.
 *
 * Call contract: when WaitForPoll() returns OK, interrupts are left masked. The
 * caller then reads inputs, runs the game mode and builds the report (as the
 * pico does after its poll), and calls SendReport(), which waits for the poll
 * to finish, replies, and re-enables interrupts. Keep that work short.
 */

enum class N64PollStatus { OK, ERROR };

class N64Console {
  public:
    explicit N64Console(uint8_t data_pin);

    void Init();

    // Detection. Behaves as a controller on the pin: answers the identify
    // (0x00/0xFF) so a host that only polls after a valid reply (Raphnet
    // adapter, real consoles) advances to polling. Returns 1 if a real poll
    // (0x01) arrives, 0 if the pin carried Joybus traffic but no N64 poll, -1
    // if the pin was idle. Makes `attempts` attempts, each waiting up to
    // `attempt_timeout_ms` for one command; an identify starts the count again,
    // as in joybus-pio's Detect().
    int DetectActive(uint8_t attempts, uint32_t attempt_timeout_ms);

    N64PollStatus WaitForPoll();
    void SendReport(const n64_report_t *report);

  private:
    JoybusIO _io;
};

#endif
