#include "comms/backend_init.hpp"
#include "config_defaults.hpp"
#include "core/CommunicationBackend.hpp"
#include "core/KeyboardMode.hpp"
#include "core/Persistence.hpp"
#include "core/mode_selection.hpp"
#include "core/pinout.hpp"
#include "core/state.hpp"
#include "input/DebouncedGpioButtonInput.hpp"
#include "reboot.hpp"
#include "stdlib.hpp"

#include "pinfinder.hpp"

#include <Adafruit_TinyUSB.h>
#include <config.pb.h>

Config config = default_config;

/*
 * Frame1 button -> GPIO map (shared by the Heavy and the Light).
 *
 * Pins were captured live on-device and validated on both the Heavy and the
 * Light, and match the pin set configured by Frame1's stock firmware (v2.3.1),
 * which is a single build for both models. The Button enum assignments follow the standard
 * B0XX/HayBox semantics (verified against Melee20Button + GamecubeBackend):
 * e.g. Z == buttonR (BTN_RF3), R == triggerRDigital (BTN_RF5), L ==
 * triggerLDigital (BTN_LF4). Comments give the Frame1's own silk-screen label.
 *
 * Switch polarity differs by model - see frame1_buttons_active_high().
 */
const GpioButtonMapping button_mappings[] = {
    { BTN_LF4, PE5  }, // L
    { BTN_LF3, PE4  }, // Left
    { BTN_LF2, PE3  }, // Down
    { BTN_LF1, PE2  }, // Right

    { BTN_LT1, PC4  }, // MX (Mod X)
    { BTN_LT2, PC5  }, // MY (Mod Y)

    { BTN_MB1, PD2  }, // Start

    { BTN_RF5, PB10 }, // R
    { BTN_RF6, PE14 }, // Y
    { BTN_RF7, PE12 }, // LS (light shield)
    { BTN_RF8, PE10 }, // MS (medium shield)

    { BTN_RF1, PE15 }, // B
    { BTN_RF2, PE13 }, // X
    { BTN_RF3, PE11 }, // Z
    { BTN_RF4, PE9  }, // Up

    { BTN_RT4, PE8  }, // C-Up
    { BTN_RT2, PB0  }, // C-Down
    { BTN_RT3, PB2  }, // C-Left
    { BTN_RT5, PE7  }, // C-Right
    { BTN_RT1, PB1  }, // A
};
const size_t button_count = sizeof(button_mappings) / sizeof(GpioButtonMapping);

/*
 * Heavy vs Light. As in Frame1's stock firmware, PB12 and PB13 are pull-up
 * strap inputs read before the buttons; if either reads high, the stock
 * firmware inverts every button reading.
 *
 * Measured on a Heavy: both straps read LOW (even with pull-ups), and every
 * button pin idles LOW and reads HIGH when pressed, with pull-ups or pull-downs
 * alike (the optical switches drive the pin). So both straps low means the
 * Heavy (active-high); a strap high means the Light, whose mechanical switches
 * pull the pin LOW when pressed (active-low; confirmed on a Light). Button pins
 * use pull-ups on both models, as in stock.
 */
static bool frame1_buttons_active_high() {
    pinMode(PB12, INPUT_PULLUP);
    pinMode(PB13, INPUT_PULLUP);
    delayMicroseconds(50);
    return digitalRead(PB12) == LOW && digitalRead(PB13) == LOW;
}

/*
 * Console (wired-protocol) pins. joybus_data = PD3 is the GameCube/N64 single-
 * wire data line, found and validated on hardware with the pin brute-forcer (it
 * is carried on one of the USB-C pads via a Retro-C style cable). NES/SNES is
 * disabled (-1), as in the reference pico config: the backends are built, but
 * no NES/SNES lines are wired. mux / nunchuk unused.
 */
const Pinout pinout = {
    .joybus_data = PD3,
    .nes_data = -1,
    .nes_clock = -1,
    .nes_latch = -1,
    .mux = -1,
    .nunchuk_detect = -1,
    .nunchuk_sda = -1,
    .nunchuk_scl = -1,
};

/*
 * Board power-up lines. Frame1's bootloader drives PC7, PC8 and PC14 high and
 * PC10 low before it starts the app, and leaves them that way; on the Heavy,
 * every button reads as pressed without them (see "What the vendor bootloader
 * sets up" in the README). Drive them here as well, so the firmware does not
 * depend on which bootloader started it. When the bootloader has already done
 * it, as on every stock board, this changes nothing and costs no time; only
 * when the lines were not yet driven is the bootloader's 100 ms settling wait
 * needed before the buttons can be trusted.
 */
static void frame1_board_power_up() {
    const uint32_t lines = (1u << 7) | (1u << 8);
    bool already_driven = (RCC->AHBENR & RCC_AHBENR_GPIOCEN) &&
                          ((GPIOC->MODER >> 14) & 0xFu) == 0x5u && // PC7, PC8 outputs
                          (GPIOC->ODR & lines) == lines;

    pinMode(PC7, OUTPUT);
    pinMode(PC8, OUTPUT);
    pinMode(PC14, OUTPUT);
    pinMode(PC10, OUTPUT);
    digitalWrite(PC7, HIGH);
    digitalWrite(PC8, HIGH);
    digitalWrite(PC14, HIGH);
    digitalWrite(PC10, LOW);

    if (!already_driven) {
        delay(100);
    }
}

CommunicationBackend **backends = nullptr;
size_t backend_count;
KeyboardMode *current_kb_mode = nullptr;

void setup() {
    frame1_board_power_up();

    // STM32duino is a "non-built-in" TinyUSB core: unlike the RP2040 core, it does
    // not bring up the TinyUSB device stack before setup(), so we must. This runs
    // our F303 TinyUSB_Port_InitDevice() (USB clock/pins/IRQ) and tusb_init(). It
    // has to happen before the backends register their HID interface, because the
    // device begin() clears the configuration descriptor.
    TinyUSB_Device_Init(0);

#ifdef FRAME1_PINFINDER
    // Diagnostic build (`pio run -e frame1_pinfinder`): scan the free GPIOs to
    // find the GameCube Joybus data pin, stream results over USB serial, and
    // never return. Normal operation resumes once the `frame1` build is flashed.
    frame1_pinfinder();
#endif

    static InputState inputs;

    // Create GPIO input source and read it once so button-holds are available
    // for backend/mode selection in initialize_backends().
    static DebouncedGpioButtonInput<button_count> gpio_input(
        button_mappings,
        frame1_buttons_active_high()
    );
    gpio_input.UpdateInputs(inputs);

    /* DFU note: the Frame1's own bootloader enters DFU when Up is held at
     * power-on, before this firmware runs, so no bootloader button-hold is
     * handled here. The Configurator can also reboot into ST's ROM bootloader
     * (see HAL/stm32/src/reboot.cpp). */

    // Attempt to load config, or write default config to flash if failed to load config.
    if (!persistence.LoadConfig(config)) {
        persistence.SaveConfig(config);
    }

    // Single input source; the active backend scans it each SendReport().
    static InputSource *input_sources[] = {
        &gpio_input,
    };
    size_t input_source_count = sizeof(input_sources) / sizeof(InputSource *);

    backend_count =
        initialize_backends(backends, inputs, input_sources, input_source_count, config, pinout);

    setup_mode_activation_bindings(config.game_mode_configs, config.game_mode_configs_count);

    // The backends have registered their USB (HID) interface now. This asks the
    // stack to re-present to the host, but on this board it has no effect: the
    // D+ pull-up is not under firmware control (see Adafruit_TinyUSB_stm32.cpp).
    // The host still gets the full descriptor set, because none of its requests
    // are answered before the backends have registered.
    TinyUSBDevice.detach();
    delay(10);
    TinyUSBDevice.attach();
}

void loop() {
    // Non-built-in TinyUSB core: pump the device task every iteration.
    TinyUSB_Device_Task();

    select_mode(backends, backend_count, config);

    for (size_t i = 0; i < backend_count; i++) {
        backends[i]->SendReport();
    }

    if (current_kb_mode != nullptr) {
        current_kb_mode->SendReport(backends[0]->GetInputs());
    }

    // Non-built-in TinyUSB core: Adafruit's CDC write() only fills a FIFO and
    // relies on the core to flush it to the host (arduino-pico does this behind
    // the scenes). Here we must do it ourselves, or the Configurator's replies
    // and the B0XX input viewer's stream sit in the FIFO and never go out.
    TinyUSB_Device_FlushCDC();
}
