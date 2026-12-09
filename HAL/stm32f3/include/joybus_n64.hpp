#ifndef _HAL_JOYBUS_N64_HPP
#define _HAL_JOYBUS_N64_HPP

#include "stdlib.hpp"

/* N64 controller side of the joybus protocol, on the shared joybus line layer (joybus.hpp). Same
 * structure as joybus_gc.hpp: once Start() is called, console commands are answered from the pin
 * interrupt, and the main loop hands over each new report with SetReport().
 *
 * Like joybus-pio's N64Console on the RP2040, it identifies as a standard controller with no pak
 * (05 00 02) and leaves controller-pak commands unanswered. */

/* The 4-byte reply to a poll (0x01). Little-endian bitfields, first member = LSB, giving the wire
 * bytes:
 *   byte 0 (bit 7..0): A B Z Start Up Down Left Right
 *   byte 1 (bit 7..0): reset 0 L R C-Up C-Down C-Left C-Right
 *   byte 2: stick X (signed), byte 3: stick Y (signed) */
typedef struct __attribute__((packed)) {
    bool dpad_right : 1;
    bool dpad_left : 1;
    bool dpad_down : 1;
    bool dpad_up : 1;
    bool start : 1;
    bool z : 1;
    bool b : 1;
    bool a : 1;

    bool c_right : 1;
    bool c_left : 1;
    bool c_down : 1;
    bool c_up : 1;
    bool r : 1;
    bool l : 1;
    uint8_t reserved : 2;

    int8_t stick_x;
    int8_t stick_y;
} n64_report_t;

static_assert(sizeof(n64_report_t) == 4, "n64_report_t must be 4 bytes");

static constexpr n64_report_t default_n64_report = {
    .dpad_right = 0,
    .dpad_left = 0,
    .dpad_down = 0,
    .dpad_up = 0,
    .start = 0,
    .z = 0,
    .b = 0,
    .a = 0,
    .c_right = 0,
    .c_left = 0,
    .c_down = 0,
    .c_up = 0,
    .r = 0,
    .l = 0,
    .reserved = 0,
    .stick_x = 0,
    .stick_y = 0,
};

class N64Console {
  public:
    explicit N64Console(uint pin);

    /* Polls the line for up to ~100 ms, answering probes as an N64 controller. Returns true once
     * the console polls (0x01). Call before Start(). */
    bool Detect();

    /* Hands command handling over to the pin interrupt. */
    void Start();

    /* Publishes the report sent in reply to the next poll. */
    void SetReport(const n64_report_t &report);

    /* Number of polls answered so far (for diagnostics). */
    uint32_t PollCount();

  private:
    uint _pin;
};

#endif
