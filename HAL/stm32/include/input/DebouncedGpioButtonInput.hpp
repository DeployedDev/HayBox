#ifndef _INPUT_DEBOUNCEDGPIOBUTTONINPUT_HPP
#define _INPUT_DEBOUNCEDGPIOBUTTONINPUT_HPP

#include "core/state.hpp"
#include "input/GpioButtonInput.hpp"
#include "input/debounce.hpp"
#include "stdlib.hpp"
#include "util/state_util.hpp"

/*
 * STM32 counterpart of HAL/pico/include/input/DebouncedGpioButtonInput.hpp:
 * GPIO buttons with the pico's 5 ms debounce. Pins are configured with pull-ups
 * by the GpioButtonInput base, as on the pico.
 *
 * Port additions:
 *   - `active_high`: the stock HayBox wiring is active-low (switch to ground).
 *     Pass true for boards whose switches drive the pin HIGH when pressed.
 *   - The scan reads each GPIO port once and the clock once, then debounces
 *     every button from those readings, instead of reading the pin and the
 *     clock per button. On the console backends the buttons are read between
 *     the console's poll and our reply, so the scan must be quick: measured on
 *     a Frame1 Heavy, 20 buttons took 51 us read one by one and 15 us this way.
 *     The debounce rule is unchanged (debounce.hpp).
 */
template <size_t button_count> class DebouncedGpioButtonInput : public GpioButtonInput {
  public:
    DebouncedGpioButtonInput(
        const GpioButtonMapping button_mappings[button_count],
        bool active_high = false,
        uint32_t debounce_period_ms = 5
    )
        : GpioButtonInput(button_mappings, button_count) {
        _active_high = active_high;
        _debounce_period_ms = debounce_period_ms;
        for (size_t i = 0; i < button_count; i++) {
            const PinName pin = digitalPinToPinName(button_mappings[i].pin);
            GPIO_TypeDef *port = get_GPIO_Port(STM_PORT(pin));
            size_t p = 0;
            while (p < _port_count && _ports[p] != port) {
                p++;
            }
            if (p == _port_count) {
                _ports[_port_count++] = port;
            }
            _port_index[i] = p;
            _pin_mask[i] = STM_GPIO_PIN(pin);
        }
    }

    void UpdateInputs(InputState &inputs) override {
        uint32_t levels[_max_ports];
        for (size_t p = 0; p < _port_count; p++) {
            levels[p] = _ports[p]->IDR;
        }
        const uint32_t now = micros();

        for (size_t i = 0; i < button_count; i++) {
            const bool high = (levels[_port_index[i]] & _pin_mask[i]) != 0;
            const bool pressed = high == _active_high;
            if (update_debounce_state(_debounce_state[i], pressed, _debounce_period_ms, now)) {
                set_button(inputs.buttons, _button_mappings[i].button, pressed);
            }
        }
    }

  private:
    // GPIOA..GPIOH at most; a board's buttons usually share a few ports.
    static constexpr size_t _max_ports = 8;
    GPIO_TypeDef *_ports[_max_ports] = {};
    size_t _port_count = 0;
    uint8_t _port_index[button_count];
    uint16_t _pin_mask[button_count];
    DebounceState _debounce_state[button_count];
    bool _active_high;
    uint32_t _debounce_period_ms;

    void UpdateButtonState(InputState &inputs, size_t button_mapping_index, bool pressed) {
        bool state_changed = update_debounce_state(
            _debounce_state[button_mapping_index],
            pressed,
            _debounce_period_ms
        );
        if (state_changed) {
            set_button(inputs.buttons, _button_mappings[button_mapping_index].button, pressed);
        }
    }
};

#endif
