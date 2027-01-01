/*
 * Ruhemodus, Ausschalten, Neustart und freier Speicher.
 * Die Systemfunktionen sind schwach gebunden: fehlt eine auf einer Firmware,
 * laufen Sensor und Cheats trotzdem.
 */
#pragma once

#include <fcntl.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/param.h>
#include <sys/mount.h>

int _fstatfs(int fd, struct statfs *buffer);

/*
 * Schwach gebunden: der Lader des SDK sucht sie beim Start (auch solche, die
 * dlsym sperrt). Fehlt eine, bleibt sie 0 und der Dienst läuft trotzdem.
 */
#define WEAK __attribute__((weak))
WEAK int sceShellCoreUtilRequestShutdown(int);
WEAK int sceSystemStateMgrEnterStandby(int);
WEAK int sceSystemStateMgrTurnOff(void);
WEAK int sceSystemStateMgrReboot(void);
WEAK int sceSystemServiceRequestPowerOff(void);
WEAK int sceSystemServiceRequestReboot(void);

#define POWER_MISSING (-2) /* keine passende Funktion auf dieser Firmware */

/* 'R' Ruhemodus, 'O' ausschalten, 'B' neu starten. >= 0 = angenommen. */
static int32_t power_action(char action) {
    int32_t rc = POWER_MISSING;
    if (action == 'R') {
        if (sceShellCoreUtilRequestShutdown) rc = sceShellCoreUtilRequestShutdown(2);
        if (rc < 0 && sceSystemStateMgrEnterStandby) rc = sceSystemStateMgrEnterStandby(0);
    } else if (action == 'O') {
        if (sceSystemStateMgrTurnOff) rc = sceSystemStateMgrTurnOff();
        if (rc < 0 && sceSystemServiceRequestPowerOff) rc = sceSystemServiceRequestPowerOff();
    } else if (action == 'B') {
        if (sceSystemStateMgrReboot) rc = sceSystemStateMgrReboot();
        if (rc < 0 && sceSystemServiceRequestReboot) rc = sceSystemServiceRequestReboot();
    }
    return rc;
}

/* Größe und freier Platz der internen Festplatte (/user) in MB. */
static int disk_space(uint32_t *total_mb, uint32_t *free_mb) {
    int fd = open("/user", O_RDONLY);
    if (fd < 0) return -1;
    struct statfs info;
    int rc = _fstatfs(fd, &info);
    close(fd);
    if (rc) return -1;
    *total_mb = (uint32_t)(info.f_blocks * info.f_bsize >> 20);
    *free_mb = info.f_bavail > 0 ? (uint32_t)((uint64_t)info.f_bavail * info.f_bsize >> 20) : 0;
    return 0;
}
