#ifndef _COMMS_NINTENDOSWITCHBACKEND_HPP
#define _COMMS_NINTENDOSWITCHBACKEND_HPP

#include "core/CommunicationBackend.hpp"
#include "core/InputSource.hpp"
#include "stdlib.hpp"

typedef enum : uint8_t {
    SWITCH_HAT_UP,
    SWITCH_HAT_UP_RIGHT,
    SWITCH_HAT_RIGHT,
    SWITCH_HAT_DOWN_RIGHT,
    SWITCH_HAT_DOWN,
    SWITCH_HAT_DOWN_LEFT,
    SWITCH_HAT_LEFT,
    SWITCH_HAT_UP_LEFT,
    SWITCH_HAT_CENTERED,
} switch_gamepad_hat_t;

/* Same layout as the RP2040 NintendoSwitchBackend's report (HORI Pokken Controller). */
typedef struct __attribute__((packed)) {
    bool y : 1;
    bool b : 1;
    bool a : 1;
    bool x : 1;
    bool l : 1;
    bool r : 1;
    bool zl : 1;
    bool zr : 1;
    bool minus : 1;
    bool plus : 1;
    bool l3 : 1;
    bool r3 : 1;
    bool home : 1;
    bool capture : 1;
    uint8_t reserved0 : 2;
    switch_gamepad_hat_t hat;
    uint8_t lx;
    uint8_t ly;
    uint8_t rx;
    uint8_t ry;
    uint8_t reserved1;
} switch_gamepad_report_t;

static_assert(sizeof(switch_gamepad_report_t) == 8, "switch_gamepad_report_t must be 8 bytes");

/* Nintendo Switch wired controller, with the same mapping as the RP2040 NintendoSwitchBackend.
 * SendReport() never blocks, like DInputBackend here. */
class NintendoSwitchBackend : public CommunicationBackend {
  public:
    NintendoSwitchBackend(
        InputState &inputs,
        InputSource **input_sources,
        size_t input_source_count
    );
    CommunicationBackendId BackendId();
    void SendReport();

  private:
    switch_gamepad_report_t _report;

    static switch_gamepad_hat_t GetHatPosition(bool left, bool right, bool down, bool up);
};

#endif
