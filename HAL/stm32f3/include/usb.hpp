#ifndef _HAL_USB_HPP
#define _HAL_USB_HPP

#include "stdlib.hpp"

/* USB personalities, chosen at boot:
 *
 * HID: one HID interface carrying two reports, like HayBox's TUCompositeHID on the RP2040:
 *   report 1: gamepad (same layout as TUGamepad, so dolphin/HayBox_DInput.ini applies)
 *   report 2: 6-key keyboard (for keyboard modes)
 *
 * CDC: a USB serial port for the configurator protocol.
 *
 * XINPUT: a wired Xbox 360 controller (vendor-class interface, as Adafruit_TinyUSB_XInput on the
 *   RP2040), with the RP2040 build's VID/PID (0738:4726). See usb_xinput.cpp.
 *
 * SWITCH: a HORI Pokken Controller (0F0D:0092), the HID gamepad the Nintendo Switch accepts as a
 *   wired controller, with the RP2040 NintendoSwitchBackend's report descriptor. */
enum class UsbMode {
    HID,
    CDC,
    XINPUT,
    SWITCH,
};

static constexpr uint8_t USB_REPORT_ID_GAMEPAD = 1;
static constexpr uint8_t USB_REPORT_ID_KEYBOARD = 2;

/* Switches the shared data line to the USB PHY, initialises TinyUSB and connects the D+ pull-up.
 * Returns once the host has configured the device. */
void usb_init(UsbMode mode);

UsbMode usb_mode();

/* Services the USB stack. Must be called regularly. */
void usb_task();

/* True when the HID IN endpoint can take another report. */
bool usb_hid_ready();

bool usb_send_report(uint8_t report_id, const void *report, uint16_t len);

/* XInput mode: true when the IN endpoint can take another report, and sending one (20 bytes). */
bool usb_xinput_ready();
bool usb_xinput_send(const void *report, uint16_t len);

/* Serial port (CDC mode). */
size_t usb_cdc_available();
int usb_cdc_read();
size_t usb_cdc_write(const uint8_t *data, size_t len);
void usb_cdc_flush();

#endif
