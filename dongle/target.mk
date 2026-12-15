# USB receiver 0.4.8.5. Keep the application objects in link order.
NAME := F5-Dongle-0485
SHA256 := 3116de578957f4745b794a75a412ab9ef6d098e3da4d639889bedc4e9edd2519
DONGLE_REFERENCE ?= ../OTA_F5_Dongle_V0485_1130.bin
REFERENCE ?= $(DONGLE_REFERENCE)
CPPFLAGS += -DF5_DONGLE
APP := irq control queue identity entry state pairing crc16 update transmit hopping \
       channels radio_timing radio defaults parse link receive tick usb_device status test_mode cycle \
       xinput endpoints desktop usb commands usb_hid scheduler axes \
       reports report_sum route calibration crc32 checksum

# Keep the factory RAM layout in declaration order. Both files contain only data.
$(BUILD)/state.o $(BUILD)/reports.o: CFLAGS += -fno-toplevel-reorder
