#include "comms/NintendoSwitchBackend.hpp"

#include "core/CommunicationBackend.hpp"
#include "core/state.hpp"
#include "usb.hpp"

NintendoSwitchBackend::NintendoSwitchBackend(
    InputState &inputs,
    InputSource **input_sources,
    size_t input_source_count
)
    : CommunicationBackend(inputs, input_sources, input_source_count) {
    _report = {};
    _report.hat = SWITCH_HAT_CENTERED;
    _report.lx = 128;
    _report.ly = 128;
    _report.rx = 128;
    _report.ry = 128;
    usb_init(UsbMode::SWITCH);
}

CommunicationBackendId NintendoSwitchBackend::BackendId() {
    return COMMS_BACKEND_NINTENDO_SWITCH;
}

void NintendoSwitchBackend::SendReport() {
    usb_task();
    if (!usb_hid_ready()) {
        return;
    }

    // Like the RP2040 NintendoSwitchBackend, the report is built from the game mode's outputs (no
    // Melee limits). In Melee mode the main loop's 2 kHz scan keeps those up to date; other modes
    // are scanned here.
    if (!_gamemode->isMelee()) {
        ScanInputs(InputScanSpeed::SLOW);
        ScanInputs(InputScanSpeed::MEDIUM);
        ScanInputs(InputScanSpeed::FAST);
        UpdateOutputs();
    }

    // Digital outputs
    _report.y = _outputs.y;
    _report.b = _outputs.b;
    _report.a = _outputs.a;
    _report.x = _outputs.x;
    _report.l = _outputs.buttonL;
    _report.r = _outputs.buttonR;
    _report.zl = _outputs.triggerLDigital;
    _report.zr = _outputs.triggerRDigital;
    _report.minus = _outputs.select;
    _report.plus = _outputs.start;
    _report.l3 = _outputs.leftStickClick;
    _report.r3 = _outputs.rightStickClick;
    _report.home = _outputs.home;

    // Analog outputs
    _report.lx = (_outputs.leftStickX - 128) * 1.25 + 128;
    _report.ly = 255 - ((_outputs.leftStickY - 128) * 1.25 + 128);
    _report.rx = (_outputs.rightStickX - 128) * 1.25 + 128;
    _report.ry = 255 - ((_outputs.rightStickY - 128) * 1.25 + 128);

    // D-pad hat switch
    _report.hat =
        GetHatPosition(_outputs.dpadLeft, _outputs.dpadRight, _outputs.dpadDown, _outputs.dpadUp);

    // No report ID: the descriptor has none.
    usb_send_report(0, &_report, sizeof(_report));
}

switch_gamepad_hat_t NintendoSwitchBackend::GetHatPosition(
    bool left,
    bool right,
    bool down,
    bool up
) {
    switch_gamepad_hat_t angle = SWITCH_HAT_CENTERED;
    if (right && !left) {
        angle = SWITCH_HAT_RIGHT;
        if (down)
            angle = SWITCH_HAT_DOWN_RIGHT;
        if (up)
            angle = SWITCH_HAT_UP_RIGHT;
    } else if (left && !right) {
        angle = SWITCH_HAT_LEFT;
        if (down)
            angle = SWITCH_HAT_DOWN_LEFT;
        if (up)
            angle = SWITCH_HAT_UP_LEFT;
    } else if (down && !up) {
        angle = SWITCH_HAT_DOWN;
    } else if (up && !down) {
        angle = SWITCH_HAT_UP;
    }
    return angle;
}
