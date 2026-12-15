# Controller radio 1.0.4.8. Keep the application objects in link order.
NAME := F5-RF-1048
SHA256 := b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec
CONTROLLER_REFERENCE ?= ../OTA_F5_8208_V1048_1130.bin
REFERENCE ?= $(CONTROLLER_REFERENCE)
CPPFLAGS += -DF5_CONTROLLER
SDK_EXTRA := uart
APP := irq control queue reports settings identity entry crc16 state update radio_timing usb_device \
       hopping radio link test_mode cycle storage host desktop usb endpoints \
       report_sum usb_hid input xinput cache calibration crc32 checksum
ORDERED_DATA := state
