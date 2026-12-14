# USB receiver 0.4.8.5. Keep the application objects in link order.
NAME := F5-Dongle-0485
SHA256 := 3116de578957f4745b794a75a412ab9ef6d098e3da4d639889bedc4e9edd2519
DONGLE_REFERENCE ?= ../OTA_F5_Dongle_V0485_1130.bin
REFERENCE ?= $(DONGLE_REFERENCE)
CPPFLAGS += -DF5_DONGLE
APP := irq control queue entry crc16 update settings transmit channels radio_timing radio \
       defaults parse receive tick link cycle buffers xinput endpoints desktop groups usb queues \
       usb_hid state scheduler axes reports report_sum route calibration crc32 checksum

# The layout of these data tables follows their declaration order.
ORDERED := state reports settings defaults queues
$(addprefix $(BUILD)/,$(addsuffix .o,$(ORDERED))): CFLAGS += -fno-toplevel-reorder
