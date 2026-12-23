#include "comms/JoybusIO.hpp"

#include <Arduino.h>

/*
 * See JoybusIO.hpp. Timing lives in _c1/_c2/_c3 (bit-cell sub-timings and the
 * RX sample point), set from SystemCoreClock in Init().
 */

// The port and pin mask are resolved once in Init(), so the timing loops below
// are plain register accesses with no table lookups.
#define JB_LOW()   (_port->BRR = _mask)
#define JB_HIGH()  (_port->BSRR = _mask)
#define JB_READ()  ((_port->IDR & _mask) != 0)

// The bit-timing routines run from RAM, as the pico's do
// (__no_inline_not_in_flash_func): code running from flash can stall on flash
// wait states, which shifts edges by a fraction of a microsecond.
#define JB_RAMFUNC __attribute__((section(".RamFunc"), noinline))
#define JB_INLINE  static inline __attribute__((always_inline))

static void jb_dwt_init() {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
JB_INLINE uint32_t jb_dwt_now() { return DWT->CYCCNT; }
JB_INLINE void jb_dwt_wait(uint32_t cycles) {
    uint32_t start = DWT->CYCCNT;
    while ((DWT->CYCCNT - start) < cycles) { /* spin */ }
}

JoybusIO::JoybusIO(uint8_t data_pin)
    : _pin(data_pin), _pn(NC), _port(nullptr), _mask(0), _c1(0), _c2(0), _c3(0), _chunk(0), _cmd_t0(0), _cmd_period(0) {}

void JoybusIO::Init() {
    _pn = digitalPinToPinName(_pin);
    _port = get_GPIO_Port(STM_PORT(_pn));
    _mask = STM_LL_GPIO_PIN(_pn);
    pinMode(_pin, OUTPUT_OPEN_DRAIN);
    JB_HIGH();  // release line

    jb_dwt_init();
    uint32_t per_us = SystemCoreClock / 1000000UL;  // 72 on the Frame1
    _c1 = per_us;
    _c2 = 2UL * per_us;
    _c3 = 3UL * per_us;
    _chunk = SystemCoreClock / 2000UL;  // ~0.5 ms: < 1 SysTick period, so no lost ticks
}

bool JoybusIO::ReadLine() { return JB_READ(); }

JB_RAMFUNC void JoybusIO::SendBytes(const uint8_t *data, uint8_t len, bool turnaround) {
    if (turnaround) {
        // Turnaround: when we're called the console is still finishing its
        // command (the stop bit). Wait that out - its falling edge, then the line
        // releasing high - plus a short gap, so our reply doesn't collide with
        // it. Without this the reply starts during the stop bit and the host
        // can't decode it (the "traffic seen, handshake never completes" case).
        const uint32_t edge_timeout = _c3 * 4;  // ~12 us
        uint32_t t0 = jb_dwt_now();
        while (JB_READ()) {  // stop-bit falling edge
            if ((jb_dwt_now() - t0) > edge_timeout) break;
        }
        t0 = jb_dwt_now();
        while (!JB_READ()) {  // stop bit released (line high)
            if ((jb_dwt_now() - t0) > edge_timeout) break;
        }
        jb_dwt_wait(_c2);  // ~2 us turnaround before driving the reply
    }

    // Send bits MSB-first on ABSOLUTE per-cell deadlines, so GPIO/loop overhead
    // can't accumulate and drift the 4 us bit cells out of the host's sampling
    // tolerance over a multi-byte reply. Nothing is looked up inside the loop:
    // with a per-bit lookup between the cell deadline and the falling edge, the
    // official GameCube adapter ignores every reply.
    GPIO_TypeDef *const port = _port;
    const uint32_t mask = _mask;
    const uint32_t cell = _c1 + _c3;  // 4 us
    uint32_t next = jb_dwt_now();
    for (uint8_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        for (int bit = 7; bit >= 0; bit--) {
            uint32_t low_dur = ((b >> bit) & 1) ? _c1 : _c3;
            while ((int32_t)(jb_dwt_now() - next) < 0) { }             // cell start -> low
            port->BRR = mask;
            while ((int32_t)(jb_dwt_now() - (next + low_dur)) < 0) { } // -> release high
            port->BSRR = mask;
            next += cell;
        }
    }
    while ((int32_t)(jb_dwt_now() - next) < 0) { }  // finish the last cell's high phase
}

JB_RAMFUNC void JoybusIO::SendStopBit() {
    JB_LOW();
    jb_dwt_wait(_c1);
    JB_HIGH();
    jb_dwt_wait(_c1);
}

JB_RAMFUNC int JoybusIO::ReadBytesEx(uint8_t *data, uint8_t len, uint32_t first_edge_timeout) {
    const uint32_t edge_timeout = _c3 * 4;  // ~12 us between bits => end-of-command/error
    for (uint8_t i = 0; i < len; i++) {
        uint8_t b = 0;
        for (int bit = 0; bit < 8; bit++) {
            const bool first = (i == 0 && bit == 0);
            const uint32_t limit = first ? first_edge_timeout : edge_timeout;
            // Tight spin for the falling edge (one GPIO read + one counter read
            // per pass), so the edge is seen within a few cycles of happening.
            uint32_t t0 = jb_dwt_now();
            while (JB_READ()) {
                if ((jb_dwt_now() - t0) > limit) return first ? 0 : -1;
            }
            // Sample 2 us after the edge we just saw - the middle of the data
            // window, as the pico's PIO does.
            const uint32_t edge = jb_dwt_now();
            if (i == 0) {
                // Note where the command started and how fast the host sends
                // (consoles ~5 us per bit, some adapters 4), for WaitCommandEnd().
                if (bit == 0) {
                    _cmd_t0 = edge;
                    _cmd_period = 0;
                } else if (bit == 7) {
                    _cmd_period = (edge - _cmd_t0) / 7;
                }
            }
            while ((jb_dwt_now() - edge) < _c2) { }
            b = (b << 1) | (JB_READ() ? 1 : 0);
            t0 = jb_dwt_now();
            while (!JB_READ()) {  // wait for the line to return high
                if ((jb_dwt_now() - t0) > edge_timeout) return -1;  // stuck low
            }
        }
        data[i] = b;
    }
    return 1;
}

JB_RAMFUNC bool JoybusIO::ReadBytes(uint8_t *data, uint8_t len) {
    return ReadBytesEx(data, len, _c3 * 4) == 1;
}

JB_RAMFUNC void JoybusIO::WaitLineIdle() {
    // Longest high phase inside a command is ~3 us (a '1' bit); anything longer
    // means the command (and its stop bit) has finished. Capped so a stuck line
    // can never hang us.
    const uint32_t quiet = _c1 * 5;    // ~5 us of continuous high
    const uint32_t limit = _c3 * 100;  // ~300 us cap
    const uint32_t t0 = jb_dwt_now();
    uint32_t last_low = t0;
    while ((jb_dwt_now() - t0) < limit) {
        if (!JB_READ()) {
            last_low = jb_dwt_now();
        } else if ((jb_dwt_now() - last_low) >= quiet) {
            return;
        }
    }
}

JB_RAMFUNC bool JoybusIO::WaitCommandEnd(uint8_t total_bits) {
    const uint32_t period = _cmd_period;
    const uint32_t edge_timeout = _c3 * 4;  // ~12 us with no edge => command over
    // Without a believable bit period (3-7 us) we can't tell which bit we're on.
    if (period < _c3 || period > _c1 * 7) {
        WaitLineIdle();
        return false;
    }
    // When the stop bit's falling edge is due, in cycles after the command's
    // first edge. Everything below is judged against this, so it doesn't matter
    // how much of the command went by before we were called.
    const uint32_t stop_fall = period * total_bits;
    for (;;) {
        if (JB_READ()) {
            const uint32_t rel = jb_dwt_now() - _cmd_t0;
            if (rel > stop_fall + _c1 / 2) {
                // The stop bit was due a while ago and the line is high, so it
                // has already been and gone (it only lasts ~1 us).
                if (rel > stop_fall + period * 2) {
                    WaitLineIdle();  // long gone: our reply is just late
                    return false;
                }
                // Hold off until ~1.5 us after it was due to start, watching in
                // case it is only now arriving.
                bool fell = false;
                while ((jb_dwt_now() - _cmd_t0) < stop_fall + _c1 + _c1 / 2) {
                    if (!JB_READ()) {
                        fell = true;
                        break;
                    }
                }
                if (!fell) return true;
            } else {
                // Still inside the command: wait for the next bit to start.
                const uint32_t t0 = jb_dwt_now();
                while (JB_READ()) {
                    if ((jb_dwt_now() - t0) > edge_timeout) {
                        return false;
                    }
                }
            }
        }
        // The line is low: wait for this bit's rising edge.
        const uint32_t t0 = jb_dwt_now();
        while (!JB_READ()) {
            if ((jb_dwt_now() - t0) > edge_timeout) {
                return false;  // stuck low
            }
        }
        // A data bit is back high well before the stop bit is due; only the stop
        // bit itself rises after that point.
        if ((jb_dwt_now() - _cmd_t0) > stop_fall) {
            jb_dwt_wait(_c1 / 2);  // turnaround gap (the send adds the rest)
            return true;
        }
    }
}

bool JoybusIO::SniffFor(uint8_t wanted, uint32_t budget_ms) {
    uint32_t per_ms = SystemCoreClock / 1000UL;
    uint32_t budget = per_ms * budget_ms;
    uint32_t t0 = jb_dwt_now();
    while ((jb_dwt_now() - t0) < budget) {
        if (JB_READ()) continue;  // idle high; keep watching
        noInterrupts();
        uint8_t op = 0;
        bool ok = ReadBytes(&op, 1);
        interrupts();
        if (ok && op == wanted) return true;
        // Let the rest of this command drain so we re-sync on the next one.
        uint32_t g = jb_dwt_now();
        while (!JB_READ() && (jb_dwt_now() - g) < (_c3 * 8)) { /* drain */ }
    }
    return false;
}

void JoybusIO::BeginListen() {
    Init();                       // resolve _pn, timing constants, enable DWT
    pinMode(_pin, INPUT_PULLUP);  // listen only: idle/unconnected pins read HIGH,
                                  // a host pulls LOW. We don't drive until asked.
}

void JoybusIO::EnableDrive() {
    pinMode(_pin, OUTPUT_OPEN_DRAIN);  // now we can pull the line low to respond
    JB_HIGH();                         // released (idle high) to start
}
