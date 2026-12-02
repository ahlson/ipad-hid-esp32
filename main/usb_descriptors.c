#include "usb_descriptors.h"
#include "tinyusb.h"
#include "class/hid/hid_device.h"

#define HID_REPORT_ID_KEYBOARD  1
#define HID_REPORT_ID_MOUSE     2

#define TUSB_DESC_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)

// Report descriptor: keyboard + mouse in one HID interface.
// iPadOS supports standard HID keyboard/mouse report protocol over USB-C.
const uint8_t hid_report_descriptor[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(HID_REPORT_ID_KEYBOARD)),
    TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(HID_REPORT_ID_MOUSE)),
};

const uint8_t hid_configuration_descriptor[] = {
    // Configuration: 1 interface, 100 mA, remote wakeup.
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUSB_DESC_TOTAL_LEN,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),

    // HID interface: report protocol, IN endpoint 0x81, 16 bytes, 10 ms polling.
    TUD_HID_DESCRIPTOR(0, 0, false, sizeof(hid_report_descriptor), 0x81, 16, 10),
};
