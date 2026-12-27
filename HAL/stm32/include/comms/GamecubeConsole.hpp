#ifndef _COMMS_GAMECUBECONSOLE_HPP
#define _COMMS_GAMECUBECONSOLE_HPP

#include "comms/JoybusIO.hpp"
#include "comms/gc_report.hpp"

#include <stdint.h>

/*
 * STM32 (Frame1) GameCube / Wii Joybus device. Validated on a real GameCube
 * and Wii and through a Wii U style GameCube adapter.
 *
 * Replaces the pico HAL's GamecubeConsole (joybus-pio / RP2040 PIO). The
 * single-wire bit transport lives in JoybusIO; this class adds the GameCube
 * command handling (0x00/0xFF ID, 0x41/0x42 origin, 0x40 poll).
 *
 * CALL CONTRACT (same shape as joybus-pio): WaitForPollStart() returns OK as
 * soon as a poll's first byte (0x40) arrives, with interrupts left MASKED. The
 * caller reads inputs and builds the report while the rest of the poll is
 * still being sent, then calls WaitForPollEnd() (waits for the poll to finish)
 * and SendReport(), which replies and re-enables interrupts.
 *
 * HARDWARE: on the Frame1 the data line is PD3, carried on the USB-C port, so
 * a USB-C to GameCube cable connects it with no wiring (see config.cpp).
 */

enum class GcPollStatus { OK, ERROR };

class GamecubeConsole {
  public:
    explicit GamecubeConsole(uint8_t data_pin);

    void Init();

    // Detection; mirror of N64Console::DetectActive. Answers identify
    // (0x00/0xFF) and origin (0x41/0x42); returns 1 when a real poll (0x40)
    // arrives, 0 on Joybus traffic without a GameCube poll, -1 if the pin was
    // idle. Makes `attempts` attempts, each waiting up to `attempt_timeout_ms`
    // for one command, as joybus-pio's Detect() does.
    int DetectActive(uint8_t attempts, uint32_t attempt_timeout_ms);

    // With service_melee_ticks, also runs the Melee limiter's 2 kHz ticks (see
    // MeleeTicker.hpp) while waiting, keeping them clear of the expected poll.
    GcPollStatus WaitForPollStart(bool service_melee_ticks = false);
    GcPollStatus WaitForPollEnd();
    void SendReport(const gc_report_t *report);

  private:
    JoybusIO _io;

    // Poll timing, learned from the console's own polls, so Melee ticks can be
    // scheduled where no poll is expected.
    bool TickIsSafe(uint32_t now_us) const;
    void NotePoll(uint32_t now_us);
    uint32_t _last_poll_us = 0;
    uint32_t _poll_intervals_us[4] = { 0, 0, 0, 0 };
    uint8_t _poll_count = 0;  // polls seen (saturates)
};

#endif
