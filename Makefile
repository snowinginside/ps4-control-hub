ifndef PS4_PAYLOAD_SDK
    $(error PS4_PAYLOAD_SDK ist nicht gesetzt)
endif
include $(PS4_PAYLOAD_SDK)/toolchain/orbis.mk

CFLAGS := -Wall -Werror -O2
BINS := payloads/fan-threshold.bin payloads/ps4debug.bin payloads/ps4/cheat.bin

all: $(BINS)

# ELF-Dateien; der Name .bin bleibt, weil die App danach sucht.
payloads/fan-threshold.bin: src/fan_threshold.c src/notify.h
	$(CC) $(CFLAGS) -o $@ $<
	$(STRIP) $@

payloads/ps4debug.bin: src/temp_sensor.c src/launch.h src/notify.h
	$(CC) $(CFLAGS) -o $@ $< -lSceSystemService -lSceUserService
	$(STRIP) $@

# Neue Payloads liegen nach Konsole getrennt (src/ps4, payloads/ps4).
payloads/ps4/cheat.bin: src/ps4/cheat.c src/notify.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $<
	$(STRIP) $@
