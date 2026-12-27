#ifndef _COMMS_JOYBUSIO_HPP
#define _COMMS_JOYBUSIO_HPP

#include <Arduino.h>
#include <stdint.h>

/*
 * Shared single-wire Joybus transport for the STM32 (Frame1). Validated on N64
 * (Raphnet adapter) and GameCube (real GameCube and Wii, and a Wii U style
 * GameCube adapter).
 *
 * GameCube and N64 both sit on this. It is the STM32 stand-in for the bit-level
 * half of JonnyHaystack/joybus-pio (which the RP2040 does in PIO): an open-drain
 * GPIO, DWT cycle-timed 4 us bit cells (0 = ~3us low +1us high; 1 = ~1us low
 * +3us high; RX sampled ~2us after the falling edge).
 *
 * Interrupt policy: this transport never touches the interrupt mask. The caller
 * (the console classes) LISTENS with IRQs masked - so a command's first edge is
 * caught with no interrupt latency, like the pico's always-listening PIO - and
 * opens a brief IRQ window every ListenChunk() (~0.5 ms) of silence so SysTick
 * and USB keep running. IRQs stay masked through the command/response burst and
 * between a WaitForPoll()==OK and the matching SendReport().
 *
 * If timing ever needs checking, the us->cycle constants
 * and the fast-GPIO path are where to look, ideally with a logic analyser.
 */
class JoybusIO {
  public:
    explicit JoybusIO(uint8_t data_pin);

    void Init();                 // open-drain pin + DWT cycle counter
    bool ReadLine();             // true = line high (released/idle)

    // Send `len` bytes MSB-first. Caller masks IRQs. With `turnaround` (default)
    // it first waits out the command's stop bit plus a short gap - for replies
    // sent right after reading a command. Pass false when the caller has already
    // waited for the line to go idle (e.g. after processing a poll).
    void SendBytes(const uint8_t *data, uint8_t len, bool turnaround = true);
    // Read `len` bytes MSB-first; false on inter-edge timeout. Caller masks IRQs.
    bool ReadBytes(uint8_t *data, uint8_t len);
    // Like ReadBytes, but waits up to `first_edge_timeout` cycles for the FIRST
    // falling edge, so it can be called on an idle line and catch the command's
    // start itself. Returns 1 = read OK, 0 = no command arrived (line idle),
    // -1 = framing error part-way through (call WaitLineIdle() to resync).
    int ReadBytesEx(uint8_t *data, uint8_t len, uint32_t first_edge_timeout);
    // For detection: listen up to `timeout_ms` for a command's first byte,
    // opening a brief IRQ window every ListenChunk() so millis() keeps running.
    // Returns true with IRQs left MASKED and the byte in `cmd`; false, with
    // IRQs enabled, on a timeout or a framing error (after resyncing).
    bool WaitForCommand(uint8_t *cmd, uint32_t timeout_ms);
    // Wait until the line has been high longer than any high phase inside a
    // command (i.e. the current command has finished). Bounded; used to resync.
    void WaitLineIdle();
    // For a command whose first byte was read with ReadBytesEx() and whose total
    // length is known (`total_bits` data bits, then the host's stop bit): wait
    // for the command's real end, judged from when it started and the host's
    // bit rate, so it works even if the caller was busy while part of it went
    // by. Then leave a short turnaround gap, so a reply sent right away
    // (SendBytes with turnaround = false) starts ~2 us after the command, as the
    // pico's does. Returns false if the command could not be tracked or ended
    // long ago; the reply is then simply later. Some hosts (the official
    // GameCube adapter) ignore replies that start more than a few microseconds
    // after their command. Caller masks IRQs.
    bool WaitCommandEnd(uint8_t total_bits);
    // Cycles to listen with IRQs masked before opening a brief IRQ window.
    uint32_t ListenChunk() const { return _chunk; }
    // ~1 us low + release, closing a response.
    void SendStopBit();

    // Active-detection pin control. BeginListen() sets up timing and configures
    // the pin as a pulled-up input: an idle or unconnected pin reads a stable
    // HIGH (so a floating candidate pin is not mistaken for bus traffic) while
    // reads still work. EnableDrive() switches to open-drain so responses can be
    // sent; call it once real traffic is seen. Reading works in either mode.
    void BeginListen();
    void EnableDrive();

  private:
    uint8_t _pin;
    PinName _pn;
    GPIO_TypeDef *_port;     // the pin's port and bit mask, resolved in Init()
    uint32_t _mask;
    uint32_t _c1, _c2, _c3;  // 1/2/3 us in CPU cycles (set in Init)
    uint32_t _chunk;         // ~0.5 ms in CPU cycles (set in Init)
    uint32_t _cmd_t0;        // cycle count at the last command's first falling edge
    uint32_t _cmd_period;    // the host's bit period in cycles, measured over byte 1
};

#endif
