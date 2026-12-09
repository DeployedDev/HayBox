#include "comms/XInputBackend.hpp"

#include "core/CommunicationBackend.hpp"
#include "core/state.hpp"
#include "usb.hpp"

XInputBackend::XInputBackend(
    InputState &inputs,
    InputSource **input_sources,
    size_t input_source_count
)
    : CommunicationBackend(inputs, input_sources, input_source_count) {
    _report = {};
    _report.report_id = 0x00;
    _report.report_size = sizeof(xinput_report_t);
    usb_init(UsbMode::XINPUT);
}

CommunicationBackendId XInputBackend::BackendId() {
    return COMMS_BACKEND_XINPUT;
}

void XInputBackend::SendReport() {
    usb_task();
    if (!usb_xinput_ready()) {
        return;
    }

    // Melee mode: the main loop's 2 kHz scan has already run the limits into _finalOutputs.
    if (!_gamemode->isMelee()) {
        ScanInputs(InputScanSpeed::SLOW);
        ScanInputs(InputScanSpeed::MEDIUM);
        ScanInputs(InputScanSpeed::FAST);
        UpdateOutputs();
    }
    const OutputState &out = _gamemode->isMelee() ? _finalOutputs : _outputs;

    // Mapping identical to the RP2040 XInputBackend.
    _report.a = out.a;
    _report.b = out.b;
    _report.x = out.x;
    _report.y = out.y;
    _report.lb = out.buttonL;
    _report.rb = out.buttonR;
    _report.lt = out.triggerLDigital ? 255 : out.triggerLAnalog;
    _report.rt = out.triggerRDigital ? 255 : out.triggerRAnalog;
    _report.start = out.start;
    _report.back = out.select;
    _report.home = out.home;
    _report.dpad_up = out.dpadUp;
    _report.dpad_down = out.dpadDown;
    _report.dpad_left = out.dpadLeft;
    _report.dpad_right = out.dpadRight;
    _report.ls = out.leftStickClick;
    _report.rs = out.rightStickClick;

    _report.lx = (out.leftStickX - 128) * 65535 / 255 + 128;
    _report.ly = (out.leftStickY - 128) * 65535 / 255 + 128;
    _report.rx = (out.rightStickX - 128) * 65535 / 255 + 128;
    _report.ry = (out.rightStickY - 128) * 65535 / 255 + 128;

    usb_xinput_send(&_report, sizeof(_report));
}
