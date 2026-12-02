#pragma once

#include <stdint.h>

// One composite HID interface with two report IDs:
//   1 = boot-style keyboard, 2 = relative mouse.
extern const uint8_t hid_report_descriptor[];
extern const uint8_t hid_configuration_descriptor[];
