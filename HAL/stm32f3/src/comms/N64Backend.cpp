#include "comms/N64Backend.hpp"

#include "core/InputSource.hpp"

N64Backend::N64Backend(
    InputState &inputs,
    InputSource **input_sources,
    size_t input_source_count,
    uint data_pin
)
    : CommunicationBackend(inputs, input_sources, input_source_count),
      _n64(data_pin) {
    _report = default_n64_report;
    _n64.SetReport(_report);
    _n64.Start();
}

CommunicationBackendId N64Backend::BackendId() {
    return COMMS_BACKEND_N64;
}

void N64Backend::SendReport() {
    // Like the RP2040 N64Backend, the report is built from the game mode's outputs (the Melee
    // limits are GameCube/USB only). In Melee mode the main loop's 2 kHz scan keeps those outputs
    // up to date; other modes are scanned here.
    if (!_gamemode->isMelee()) {
        ScanInputs(InputScanSpeed::SLOW);
        ScanInputs(InputScanSpeed::MEDIUM);
        ScanInputs(InputScanSpeed::FAST);
        UpdateOutputs();
    }

    // Digital outputs
    _report.a = _outputs.a;
    _report.b = _outputs.b;
    _report.z = _outputs.buttonR;
    _report.l = _outputs.triggerLDigital;
    _report.r = _outputs.triggerRDigital;
    _report.start = _outputs.start;
    _report.dpad_left = _outputs.dpadLeft;
    _report.dpad_right = _outputs.dpadRight;
    _report.dpad_down = _outputs.dpadDown;
    _report.dpad_up = _outputs.dpadUp;
    // Right stick to C-buttons, as on the RP2040.
    _report.c_left = _outputs.rightStickX < 128;
    _report.c_right = _outputs.rightStickX > 128;
    _report.c_down = _outputs.rightStickY < 128;
    _report.c_up = _outputs.rightStickY > 128;

    // Analog outputs
    _report.stick_x = _outputs.leftStickX - 128;
    _report.stick_y = _outputs.leftStickY - 128;

    _n64.SetReport(_report);
}
