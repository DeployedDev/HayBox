#ifndef _COMMS_XINPUTBACKEND_HPP
#define _COMMS_XINPUTBACKEND_HPP

#include "core/CommunicationBackend.hpp"
#include "core/InputSource.hpp"
#include "stdlib.hpp"

/* Same report layout as Adafruit_TinyUSB_XInput's xinput_report_t (wired Xbox 360 controller). */
typedef struct __attribute__((packed)) {
    uint8_t report_id;
    uint8_t report_size;

    // Buttons, first byte
    bool dpad_up : 1;
    bool dpad_down : 1;
    bool dpad_left : 1;
    bool dpad_right : 1;
    bool start : 1;
    bool back : 1;
    bool ls : 1;
    bool rs : 1;

    // Buttons, second byte
    bool lb : 1;
    bool rb : 1;
    bool home : 1;
    bool reserved0 : 1;
    bool a : 1;
    bool b : 1;
    bool x : 1;
    bool y : 1;

    uint8_t lt;
    uint8_t rt;
    int16_t lx;
    int16_t ly;
    int16_t rx;
    int16_t ry;
    uint8_t reserved1[6];
} xinput_report_t;

static_assert(sizeof(xinput_report_t) == 20, "xinput_report_t must be 20 bytes");

/* Wired Xbox 360 controller, with the same mapping as the RP2040 XInputBackend. Like
 * DInputBackend here, SendReport() never blocks: it services USB and sends when the endpoint is
 * free, so the main loop can keep its 2 kHz scan going. */
class XInputBackend : public CommunicationBackend {
  public:
    XInputBackend(InputState &inputs, InputSource **input_sources, size_t input_source_count);
    CommunicationBackendId BackendId();
    void SendReport();

  private:
    xinput_report_t _report;
};

#endif
