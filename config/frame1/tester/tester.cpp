/* Frame1 button tester: a diagnostic app at 0x08020000, installed by the web configurator
 * (Troubleshooting and recovery -> Test the buttons). It acts as a USB keyboard and types every
 * GPIO change it sees, e.g. "X pressed PE13", into whatever window has focus (Notepad). Used to
 * find buttons that don't reach the chip, or a board wired differently from the map in
 * ../config.cpp, without test equipment.
 *
 * Only reads: pins HayBox drives for USB, the line switch, the crystal and debugging are left
 * exactly as board_gpio_init() sets them; every other pin becomes an input with a pull-up. It
 * never touches flash, so saved settings stay as they were. Hold Start while plugging in to get
 * back to update mode (through the boot stub). */

#include "board.hpp"
#include "frame1_board.hpp"
#include "gpio.hpp"
#include "usb.hpp"

static bool skipped(uint pin) {
    switch (pin) {
        case PA(11): case PA(12):              // USB D- / D+
        case PA(13): case PA(14):              // SWD
        case PC(9): case PC(11):               // line switch
        case PC(14): case PC(15):              // D+ pull-up enable, LSE
        case PC(10):                           // driven low by the stock firmware; purpose unknown
        case PF(0): case PF(1):                // HSE crystal
            return true;
        // Not bonded out on the LQFP100 (STM32F303VE has PF0-2, PF4, PF6, PF9, PF10 only).
        case PF(3): case PF(5): case PF(7): case PF(8):
        case PF(11): case PF(12): case PF(13): case PF(14): case PF(15):
            return true;
        default:
            return false;
    }
}

/* The map in ../config.cpp, to name the pins we expect. */
static const char *expected_name(uint pin) {
    switch (pin) {
        case PE(2): return "Right";     case PE(3): return "Down";     case PE(4): return "Left";
        case PE(5): return "L";         case PC(4): return "ModX";     case PC(5): return "ModY";
        case PD(2): return "Start";     case PB(1): return "A";        case PB(0): return "CDown";
        case PB(2): return "CLeft";     case PE(8): return "CUp";      case PE(7): return "CRight";
        case PE(15): return "B";        case PE(13): return "X";       case PE(11): return "Z";
        case PE(9): return "Up";        case PB(10): return "R";       case PE(14): return "Y";
        case PE(12): return "LS";       case PE(10): return "MS";
        case PB(12): return "strapA";   case PB(13): return "strapB";
        case PD(3): return "joybus";
        default: return nullptr;
    }
}

static constexpr uint PIN_COUNT = 6 * 16;

/* ---- typing --------------------------------------------------------------------------------- */

static char out[4096];
static uint out_head = 0, out_tail = 0;

static void put(const char *s) {
    for (; *s; s++) {
        uint next = (out_head + 1) % sizeof(out);
        if (next == out_tail) return; // full: drop
        out[out_head] = *s;
        out_head = next;
    }
}

static void put_pin(uint pin) {
    char s[5] = { 'P', (char)('A' + pin / 16), 0, 0, 0 };
    uint n = pin % 16;
    if (n >= 10) {
        s[2] = '1';
        s[3] = (char)('0' + n - 10);
    } else {
        s[2] = (char)('0' + n);
    }
    put(s);
}

/* US layout keycodes for the characters we type: letters, digits, space, newline. */
static bool keycode_for(char c, uint8_t &key, uint8_t &mod) {
    mod = 0;
    if (c >= 'a' && c <= 'z') { key = 0x04 + (c - 'a'); return true; }
    if (c >= 'A' && c <= 'Z') { key = 0x04 + (c - 'A'); mod = 0x02; return true; }
    if (c >= '1' && c <= '9') { key = 0x1E + (c - '1'); return true; }
    if (c == '0') { key = 0x27; return true; }
    if (c == ' ') { key = 0x2C; return true; }
    if (c == '\n') { key = 0x28; return true; }
    return false;
}

/* One character per press/release pair, paced so no host drops keys. */
static void type_task() {
    static bool key_down = false;
    static uint32_t last = 0;
    if (millis() - last < 8 || !usb_hid_ready()) return;
    uint8_t report[8] = {};
    if (key_down) {
        if (usb_send_report(USB_REPORT_ID_KEYBOARD, report, sizeof(report))) {
            key_down = false;
            last = millis();
        }
        return;
    }
    while (out_tail != out_head) {
        uint8_t key, mod;
        char c = out[out_tail];
        if (!keycode_for(c, key, mod)) {
            out_tail = (out_tail + 1) % sizeof(out);
            continue;
        }
        report[0] = mod;
        report[2] = key;
        if (usb_send_report(USB_REPORT_ID_KEYBOARD, report, sizeof(report))) {
            out_tail = (out_tail + 1) % sizeof(out);
            key_down = true;
            last = millis();
        }
        return;
    }
}

/* ---- scanning ------------------------------------------------------------------------------- */

static bool stable[PIN_COUNT];    // debounced level
static bool raw_prev[PIN_COUNT];
static uint32_t changed_at[PIN_COUNT];
static uint16_t flips[PIN_COUNT]; // debounced changes in the current second
static bool noisy[PIN_COUNT];
static bool started = false;

static bool read_pin(uint pin) {
    return gpio::read_digital(pin);
}

void setup() {
    for (uint pin = 0; pin < PIN_COUNT; pin++) {
        if (!skipped(pin)) gpio::init_pin(pin, gpio::GpioMode::GPIO_INPUT_PULLUP);
    }
    usb_init(UsbMode::HID);
    delay(5);
    for (uint pin = 0; pin < PIN_COUNT; pin++) {
        stable[pin] = raw_prev[pin] = read_pin(pin);
    }
}

/* Nothing is typed until the first change, so it doesn't type into the wrong window on plug-in.
 * Then a header: what reads low with nothing pressed (straps, buttons held, shorts). */
static void header() {
    put("\nFrame1 button tester\nlow at start ");
    bool any = false;
    for (uint pin = 0; pin < PIN_COUNT; pin++) {
        if (skipped(pin)) continue;
        // stable[] still holds the start-up level for everything except the pin that just changed
        if (!stable[pin]) {
            put_pin(pin);
            const char *name = expected_name(pin);
            if (name) { put(" "); put(name); }
            put(" ");
            any = true;
        }
    }
    if (!any) put("none");
    put("\n");
}

void loop() {
    usb_task();
    type_task();

    const uint32_t now = millis();
    static uint32_t second = 0;
    if (now - second >= 1000) {
        second = now;
        for (uint pin = 0; pin < PIN_COUNT; pin++) flips[pin] = 0;
    }

    for (uint pin = 0; pin < PIN_COUNT; pin++) {
        if (skipped(pin) || noisy[pin]) continue;
        bool level = read_pin(pin);
        if (level != raw_prev[pin]) {
            raw_prev[pin] = level;
            changed_at[pin] = now;
            continue;
        }
        if (level == stable[pin] || now - changed_at[pin] < 15) continue;

        if (!started) {
            started = true;
            header();
        }
        stable[pin] = level;
        if (++flips[pin] > 20) {
            noisy[pin] = true;
            put_pin(pin);
            put(" noisy ignored\n");
            continue;
        }
        const char *name = expected_name(pin);
        put(name ? name : "unknown pin");
        put(level ? " released " : " pressed ");
        put_pin(pin);
        put("\n");
    }
}
