/* XInput (wired Xbox 360 controller) for the raw TinyUSB stack.
 *
 * A port of the class driver in Adafruit_TinyUSB_XInput, the library the RP2040 build uses: a
 * vendor-specific interface (class 0xFF, subclass 0x5D, protocol 0x01) with one interrupt IN and
 * one interrupt OUT endpoint, plus a Microsoft OS 2.0 descriptor (via the BOS descriptor) that
 * binds Windows' XUSB driver automatically. Linux (xpad) and macOS drivers match the VID/PID.
 * The interface and endpoint descriptors themselves are in usb_descriptors.cpp. */

#include "usb.hpp"

#include <string.h>
#include <tusb.h>
#include <device/usbd_pvt.h>

#define XINPUT_SUBCLASS_DEFAULT 0x5D
#define XINPUT_PROTOCOL_DEFAULT 0x01
#define XINPUT_EP_SIZE 32

enum {
    VENDOR_REQUEST_MICROSOFT = 1, // bRequest used for the MS OS 2.0 descriptor request
};

#define BOS_TOTAL_LEN (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)
#define MS_OS_20_DESC_LEN 0xB2

static const uint8_t desc_bos[] = {
    TUD_BOS_DESCRIPTOR(BOS_TOTAL_LEN, 1),
    TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_DESC_LEN, VENDOR_REQUEST_MICROSOFT),
};

// clang-format off
static const uint8_t desc_ms_os_20[MS_OS_20_DESC_LEN] = {
    // Set header: length, type, windows version, total length
    U16_TO_U8S_LE(0x000A), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR),
    U32_TO_U8S_LE(0x06030000), U16_TO_U8S_LE(MS_OS_20_DESC_LEN),

    // Configuration subset header: length, type, configuration index, reserved, total length
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_CONFIGURATION),
    0, 0, U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x0A),

    // Function subset header: length, type, first interface (the XInput interface is 0),
    // reserved, subset length
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION),
    0, 0, U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x0A - 0x08),

    // Compatible ID descriptor: length, type, compatible ID "XUSB20", sub-compatible ID
    U16_TO_U8S_LE(0x0014), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID),
    'X', 'U', 'S', 'B', '2', '0', 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    // Registry property descriptor: length, type, REG_MULTI_SZ, name length,
    // "DeviceInterfaceGUIDs\0" in UTF-16
    U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x0A - 0x08 - 0x08 - 0x14),
    U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY), U16_TO_U8S_LE(0x0007),
    U16_TO_U8S_LE(0x002A),
    'D', 0x00, 'e', 0x00, 'v', 0x00, 'i', 0x00, 'c', 0x00, 'e', 0x00, 'I', 0x00,
    'n', 0x00, 't', 0x00, 'e', 0x00, 'r', 0x00, 'f', 0x00, 'a', 0x00, 'c', 0x00,
    'e', 0x00, 'G', 0x00, 'U', 0x00, 'I', 0x00, 'D', 0x00, 's', 0x00, 0x00, 0x00,
    U16_TO_U8S_LE(0x0050), // property data length
    // "{8D90842C-1594-41CE-AA3F-62D464E1BE79}\0\0" in UTF-16
    '{', 0x00, '8', 0x00, 'D', 0x00, '9', 0x00, '0', 0x00, '8', 0x00, '4', 0x00,
    '2', 0x00, 'C', 0x00, '-', 0x00, '1', 0x00, '5', 0x00, '9', 0x00, '4', 0x00,
    '-', 0x00, '4', 0x00, '1', 0x00, 'C', 0x00, 'E', 0x00, '-', 0x00, 'A', 0x00,
    'A', 0x00, '3', 0x00, 'F', 0x00, '-', 0x00, '6', 0x00, '2', 0x00, 'D', 0x00,
    '4', 0x00, '6', 0x00, '4', 0x00, 'E', 0x00, '1', 0x00, 'B', 0x00, 'E', 0x00,
    '7', 0x00, '9', 0x00, '}', 0x00, 0x00, 0x00, 0x00, 0x00,
};
// clang-format on

static uint8_t s_ep_in = 0;
static uint8_t s_ep_out = 0;
CFG_TUSB_MEM_ALIGN static uint8_t s_in_buf[XINPUT_EP_SIZE];
CFG_TUSB_MEM_ALIGN static uint8_t s_out_buf[XINPUT_EP_SIZE];

static void arm_out(uint8_t rhport) {
    // Rumble / LED commands from the host land here; they're read and dropped.
    if (s_ep_out != 0 && !usbd_edpt_busy(rhport, s_ep_out)) {
        usbd_edpt_xfer(rhport, s_ep_out, s_out_buf, XINPUT_EP_SIZE);
    }
}

static void xinput_init(void) {}

static bool xinput_deinit(void) {
    return true;
}

static void xinput_reset(uint8_t rhport) {
    (void)rhport;
    s_ep_in = 0;
    s_ep_out = 0;
}

static uint16_t xinput_open(uint8_t rhport, tusb_desc_interface_t const *itf, uint16_t max_len) {
    if (itf->bInterfaceClass != TUSB_CLASS_VENDOR_SPECIFIC ||
        itf->bInterfaceSubClass != XINPUT_SUBCLASS_DEFAULT ||
        itf->bInterfaceProtocol != XINPUT_PROTOCOL_DEFAULT) {
        return 0;
    }

    // Interface + the 16-byte XInput "HID-like" descriptor + endpoints.
    const uint16_t drv_len =
        sizeof(tusb_desc_interface_t) + 16 + itf->bNumEndpoints * sizeof(tusb_desc_endpoint_t);
    TU_VERIFY(max_len >= drv_len, 0);

    const uint8_t *p = tu_desc_next(itf);
    const uint8_t *end = (const uint8_t *)itf + drv_len;
    uint8_t found = 0;
    while (found < itf->bNumEndpoints && p < end) {
        if (tu_desc_type(p) == TUSB_DESC_ENDPOINT) {
            const tusb_desc_endpoint_t *ep = (const tusb_desc_endpoint_t *)p;
            TU_ASSERT(usbd_edpt_open(rhport, ep), 0);
            if (tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN) {
                s_ep_in = ep->bEndpointAddress;
            } else {
                s_ep_out = ep->bEndpointAddress;
            }
            found++;
        }
        p = tu_desc_next(p);
    }

    arm_out(rhport);
    return drv_len;
}

static bool xinput_control_xfer_cb(
    uint8_t rhport,
    uint8_t stage,
    tusb_control_request_t const *request
) {
    (void)rhport;
    (void)stage;
    (void)request;
    return true;
}

static bool xinput_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t result, uint32_t len) {
    (void)result;
    (void)len;
    if (ep_addr == s_ep_out) {
        arm_out(rhport);
    }
    return true;
}

static const usbd_class_driver_t xinput_driver = {
    .name = "XINPUT",
    .init = xinput_init,
    .deinit = xinput_deinit,
    .reset = xinput_reset,
    .open = xinput_open,
    .control_xfer_cb = xinput_control_xfer_cb,
    .xfer_cb = xinput_xfer_cb,
    .sof = NULL,
};

extern "C" usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count) {
    // Only claims the XInput interface (see xinput_open), so it's harmless in the other modes.
    *driver_count = 1;
    return &xinput_driver;
}

extern "C" uint8_t const *tud_descriptor_bos_cb(void) {
    return usb_mode() == UsbMode::XINPUT ? desc_bos : NULL;
}

extern "C" bool tud_vendor_control_xfer_cb(
    uint8_t rhport,
    uint8_t stage,
    tusb_control_request_t const *request
) {
    if (usb_mode() != UsbMode::XINPUT) {
        return false;
    }
    // Nothing to do in the DATA and ACK stages.
    if (stage != CONTROL_STAGE_SETUP) {
        return true;
    }
    if (request->bmRequestType_bit.type == TUSB_REQ_TYPE_VENDOR &&
        request->bRequest == VENDOR_REQUEST_MICROSOFT && request->wIndex == 7) {
        // Microsoft OS 2.0 descriptor set.
        return tud_control_xfer(rhport, request, (void *)desc_ms_os_20, MS_OS_20_DESC_LEN);
    }
    // Stall anything else.
    return false;
}

bool usb_xinput_ready() {
    return s_ep_in != 0 && tud_ready() && !usbd_edpt_busy(0, s_ep_in);
}

bool usb_xinput_send(const void *report, uint16_t len) {
    if (!usb_xinput_ready() || len > XINPUT_EP_SIZE) {
        return false;
    }
    memcpy(s_in_buf, report, len);
    usbd_edpt_claim(0, s_ep_in);
    bool ok = usbd_edpt_xfer(0, s_ep_in, s_in_buf, len);
    usbd_edpt_release(0, s_ep_in);
    return ok;
}
