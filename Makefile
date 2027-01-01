ifndef PS4_PAYLOAD_SDK
    $(error PS4_PAYLOAD_SDK ist nicht gesetzt)
endif
include $(PS4_PAYLOAD_SDK)/toolchain/orbis.mk

CFLAGS := -Wall -Werror -O2
BINS := payloads/fan-threshold.bin payloads/ps4debug.bin

all: $(BINS)

# ELF-Dateien; der Name .bin bleibt, weil die App danach sucht.
payloads/fan-threshold.bin: src/fan_threshold.c src/notify.h
	$(CC) $(CFLAGS) -o $@ $<
	$(STRIP) $@

payloads/ps4debug.bin: src/temp_sensor.c src/launch.h src/system.h src/playtime.h src/ps4/cheat.h src/notify.h
	$(CC) $(CFLAGS) -o $@ $< -lSceSystemService -lSceUserService
	$(STRIP) $@
