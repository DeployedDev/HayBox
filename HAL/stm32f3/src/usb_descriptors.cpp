#include "usb.hpp"

#include <tusb.h>

// Gamepad: same layout as HayBox's TUGamepad (lib/TUCompositeHID): six 16-bit axes (X, Y, Z, Rz,
// Rx, Ry), an 8-bit hat and 16 buttons.
#define GAMEPAD_REPORT_DESC(...)                                                                    \
    HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP), HID_USAGE(HID_USAGE_DESKTOP_GAMEPAD),                   \
        HID_COLLECTION(HID_COLLECTION_APPLICATION), __VA_ARGS__                                     \
        HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP), HID_USAGE(HID_USAGE_DESKTOP_X),                     \
        HID_USAGE(HID_USAGE_DESKTOP_Y), HID_USAGE(HID_USAGE_DESKTOP_Z),                             \
        HID_USAGE(HID_USAGE_DESKTOP_RZ), HID_USAGE(HID_USAGE_DESKTOP_RX),                           \
        HID_USAGE(HID_USAGE_DESKTOP_RY), HID_LOGICAL_MIN(0), HID_LOGICAL_MAX_N(0xffff, 3),          \
        HID_REPORT_COUNT(6), HID_REPORT_SIZE(16),                                                   \
        HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),                                          \
                                                                                                    \
        HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP), HID_USAGE(HID_USAGE_DESKTOP_HAT_SWITCH),            \
        HID_LOGICAL_MIN(1), HID_LOGICAL_MAX(8), HID_PHYSICAL_MIN(0), HID_PHYSICAL_MAX_N(315, 2),    \
        HID_REPORT_COUNT(1), HID_REPORT_SIZE(8),                                                    \
        HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),                                          \
                                                                                                    \
        HID_USAGE_PAGE(HID_USAGE_PAGE_BUTTON), HID_USAGE_MIN(1), HID_USAGE_MAX(16),                 \
        HID_LOGICAL_MIN(0), HID_LOGICAL_MAX(1), HID_REPORT_COUNT(16), HID_REPORT_SIZE(1),           \
        HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE), HID_COLLECTION_END

static const uint8_t hid_report_desc[] = {
    GAMEPAD_REPORT_DESC(HID_REPORT_ID(USB_REPORT_ID_GAMEPAD)),
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(USB_REPORT_ID_KEYBOARD)),
};

static const tusb_desc_device_t device_desc = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    // pid.codes test VID/PID, fine for personal use. Replace before distributing builds.
    .idVendor = 0x1209,
    .idProduct = 0x0001,
    .bcdDevice = 0x0100,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 0,
    .bNumConfigurations = 1,
};

#define HID_CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)

static const uint8_t hid_config_desc[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, HID_CONFIG_LEN, 0x00, 500),
    TUD_HID_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE, sizeof(hid_report_desc), 0x81, 32, 1),
};

/* XInput mode: a wired Xbox 360 controller, as Adafruit_TinyUSB_XInput describes it, with the
 * RP2040 build's VID/PID. bcdUSB 2.1 so the host asks for the BOS descriptor, whose Microsoft OS
 * 2.0 descriptor binds Windows' XUSB driver (see usb_xinput.cpp). */
static const tusb_desc_device_t xinput_device_desc = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0210,
    .bDeviceClass = 0xFF,
    .bDeviceSubClass = 0xFF,
    .bDeviceProtocol = 0xFF,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x0738,
    .idProduct = 0x4726,
    .bcdDevice = 0x0100,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 0,
    .bNumConfigurations = 1,
};

#define XINPUT_DESC_LEN (9 + 16 + 7 + 7)
#define XINPUT_CONFIG_LEN (TUD_CONFIG_DESC_LEN + XINPUT_DESC_LEN)

// clang-format off
static const uint8_t xinput_config_desc[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, XINPUT_CONFIG_LEN, 0x00, 500),
    // Interface: vendor class, subclass 0x5D, protocol 0x01, two endpoints
    9, TUSB_DESC_INTERFACE, 0, 0, 2, TUSB_CLASS_VENDOR_SPECIFIC, 0x5D, 0x01, 0,
    // XInput's undocumented class descriptor (type 0x21), as sent by a wired Xbox 360 pad
    16, HID_DESC_TYPE_HID, U16_TO_U8S_LE(0x0110), 0x01, 0x24, 0x81, 0x14, 0x03, 0x00, 0x03, 0x13,
    0x01, 0x00, 0x03, 0,
    // Interrupt IN 0x81 (reports, 1 ms) and OUT 0x01 (rumble / LEDs)
    7, TUSB_DESC_ENDPOINT, 0x81, TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(32), 1,
    7, TUSB_DESC_ENDPOINT, 0x01, TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(32), 8,
};
// clang-format on

/* Nintendo Switch mode: a HORI Pokken Controller, with the RP2040 NintendoSwitchBackend's report
 * descriptor (8-byte report, no report ID). */
// clang-format off
static const uint8_t switch_report_desc[] = {
    HID_USAGE_PAGE ( HID_USAGE_PAGE_DESKTOP     ),
    HID_USAGE      ( HID_USAGE_DESKTOP_GAMEPAD  ),
    HID_COLLECTION ( HID_COLLECTION_APPLICATION ),
        // 16 buttons
        HID_LOGICAL_MIN    ( 0                                      ),
        HID_LOGICAL_MAX    ( 1                                      ),
        HID_PHYSICAL_MIN   ( 0                                      ),
        HID_PHYSICAL_MAX   ( 1                                      ),
        HID_REPORT_SIZE    ( 1                                      ),
        HID_REPORT_COUNT   ( 16                                     ),
        HID_USAGE_PAGE     ( HID_USAGE_PAGE_BUTTON                  ),
        HID_USAGE_MIN      ( 1                                      ),
        HID_USAGE_MAX      ( 16                                     ),
        HID_INPUT          ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
        // 4-bit hat
        HID_USAGE_PAGE     ( HID_USAGE_PAGE_DESKTOP                 ),
        HID_LOGICAL_MAX    ( 7                                      ),
        HID_PHYSICAL_MAX_N ( 315, 2                                 ),
        HID_REPORT_SIZE    ( 4                                      ),
        HID_REPORT_COUNT   ( 1                                      ),
        HID_UNIT           ( 0x14                                   ),
        HID_USAGE          ( HID_USAGE_DESKTOP_HAT_SWITCH           ),
        HID_INPUT          ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE | HID_NULL_STATE ),
        // 4 bits of padding
        HID_UNIT           ( 0x00                                   ),
        HID_REPORT_COUNT   ( 1                                      ),
        HID_INPUT          ( HID_CONSTANT | HID_ARRAY | HID_ABSOLUTE ),
        // Four 8-bit stick axes
        HID_LOGICAL_MAX_N  ( 255, 2                                 ),
        HID_PHYSICAL_MAX_N ( 255, 2                                 ),
        HID_USAGE          ( HID_USAGE_DESKTOP_X                    ),
        HID_USAGE          ( HID_USAGE_DESKTOP_Y                    ),
        HID_USAGE          ( HID_USAGE_DESKTOP_Z                    ),
        HID_USAGE          ( HID_USAGE_DESKTOP_RZ                   ),
        HID_REPORT_SIZE    ( 8                                      ),
        HID_REPORT_COUNT   ( 4                                      ),
        HID_INPUT          ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
        // One vendor byte
        HID_USAGE_PAGE_N   ( HID_USAGE_PAGE_VENDOR, 2               ),
        HID_USAGE          ( 0x20                                   ),
        HID_REPORT_COUNT   ( 1                                      ),
        HID_INPUT          ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
        // 8-byte output report from the host
        0x0A, 0x21, 0x26,
        HID_REPORT_COUNT   ( 8                                      ),
        HID_OUTPUT         ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END
};
// clang-format on

static const tusb_desc_device_t switch_device_desc = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x0F0D,
    .idProduct = 0x0092,
    .bcdDevice = 0x0100,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

#define SWITCH_CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)

static const uint8_t switch_config_desc[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, SWITCH_CONFIG_LEN, 0x00, 500),
    TUD_HID_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE, sizeof(switch_report_desc), 0x81, 64, 1),
};

/* Configurator mode: a single CDC ACM serial port (two interfaces tied together with an IAD). */
static const tusb_desc_device_t cdc_device_desc = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x1209,
    .idProduct = 0x0001,
    .bcdDevice = 0x0100,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 0,
    .bNumConfigurations = 1,
};

#define CDC_CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

static const uint8_t cdc_config_desc[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CDC_CONFIG_LEN, 0x00, 500),
    TUD_CDC_DESCRIPTOR(0, 0, 0x81, 8, 0x02, 0x82, 64),
};

extern "C" uint8_t const *tud_descriptor_device_cb(void) {
    switch (usb_mode()) {
        case UsbMode::CDC:
            return (uint8_t const *)&cdc_device_desc;
        case UsbMode::XINPUT:
            return (uint8_t const *)&xinput_device_desc;
        case UsbMode::SWITCH:
            return (uint8_t const *)&switch_device_desc;
        case UsbMode::HID:
        default:
            return (uint8_t const *)&device_desc;
    }
}

extern "C" uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    switch (usb_mode()) {
        case UsbMode::CDC:
            return cdc_config_desc;
        case UsbMode::XINPUT:
            return xinput_config_desc;
        case UsbMode::SWITCH:
            return switch_config_desc;
        case UsbMode::HID:
        default:
            return hid_config_desc;
    }
}

extern "C" uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    (void)instance;
    return usb_mode() == UsbMode::SWITCH ? switch_report_desc : hid_report_desc;
}

extern "C" uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    static uint16_t desc[32];

    const char *str;
    if (index == 0) {
        desc[1] = 0x0409;
        desc[0] = (TUSB_DESC_STRING << 8) | 4;
        return desc;
    } else if (usb_mode() == UsbMode::SWITCH) {
        // As the RP2040 NintendoSwitchBackend presents itself.
        if (index == 1) {
            str = "HORI CO.,LTD.";
        } else if (index == 2) {
            str = "POKKEN CONTROLLER";
        } else if (index == 3) {
            str = "1.0";
        } else {
            return nullptr;
        }
    } else if (index == 1) {
        str = "HayBox";
    } else if (index == 2) {
        str = usb_mode() == UsbMode::CDC ? "Frame1 HayBox Configurator" : "Frame1 HayBox";
    } else {
        return nullptr;
    }

    uint8_t len = 0;
    while (str[len] && len < 31) {
        desc[1 + len] = str[len];
        len++;
    }
    desc[0] = (TUSB_DESC_STRING << 8) | (2 * len + 2);
    return desc;
}

extern "C" uint16_t tud_hid_get_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t *buffer,
    uint16_t reqlen
) {
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)reqlen;
    return 0;
}

extern "C" void tud_hid_set_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t const *buffer,
    uint16_t bufsize
) {
    // Keyboard LED reports land here; nothing to do.
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)bufsize;
}
