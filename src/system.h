/*
 * Ruhemodus, Ausschalten, Neustart und freier Speicher.
 * Die Systemfunktionen sind schwach gebunden: fehlt eine auf einer Firmware,
 * laufen Sensor und Cheats trotzdem.
 */
#pragma once

#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/types.h>
#include <string.h>
#include <ps4/authid.h>
#include <ps4/kernel.h>

#include "notify.h"

int _fstatfs(int fd, struct statfs *buffer);
int sceKernelLoadStartModule(const char *name, size_t argc, const void *argv,
                             uint32_t flags, void *option, int *result);
int sceKernelDlsym(int handle, const char *symbol, void **address);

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

/* libSceSystemStateMgr hat keinen Stub im SDK, deshalb erst zur Laufzeit. */
static void *state_symbol(const char *name) {
    static int module = 0;
    if (module <= 0)
        module = sceKernelLoadStartModule("/system/common/lib/libSceSystemStateMgr.sprx", 0, 0, 0, 0, 0);
    if (module <= 0)
        module = sceKernelLoadStartModule("/system/priv/lib/libSceSystemStateMgr.sprx", 0, 0, 0, 0, 0);
    void *address = 0;
    if (module <= 0 || sceKernelDlsym(module, name, &address)) return 0;
    return address;
}

/* Ein Durchlauf mit den jetzigen Rechten. >= 0 = angenommen. */
static int32_t power_attempt(char action) {
    int32_t rc = POWER_MISSING;
    int (*call)(void) = 0;
    if (action == 'R') {
        if (sceShellCoreUtilRequestShutdown) rc = sceShellCoreUtilRequestShutdown(2);
        if (rc >= 0) return rc;
        int (*standby)(int) = (int (*)(int))state_symbol("sceSystemStateMgrEnterStandby");
        if (!standby) standby = sceSystemStateMgrEnterStandby;
        if (standby) rc = standby(0);
    } else if (action == 'O') {
        call = (int (*)(void))state_symbol("sceSystemStateMgrTurnOff");
        if (!call) call = sceSystemStateMgrTurnOff;
        if (call) rc = call();
        if (rc < 0 && sceSystemServiceRequestPowerOff) rc = sceSystemServiceRequestPowerOff();
    } else if (action == 'B') {
        call = (int (*)(void))state_symbol("sceSystemStateMgrReboot");
        if (!call) call = sceSystemStateMgrReboot;
        if (call) rc = call();
        if (rc < 0 && sceSystemServiceRequestReboot) rc = sceSystemServiceRequestReboot();
    }
    return rc;
}

/*
 * 'R' Ruhemodus, 'O' ausschalten, 'B' neu starten. Lehnt die PS4 ab, folgt ein
 * Versuch mit den Rechten von Systemprozessen; danach gelten wieder die alten.
 * Schlägt alles fehl, zeigt die PS4 die Codes als Einblendung.
 */
static int32_t power_action(char action) {
    if (action != 'R' && action != 'O' && action != 'B') return -1;

    int32_t plain = power_attempt(action);
    if (plain >= 0) return plain;

    static const uint64_t authids[2] = {
        0x3800000000000010ULL, /* SceShellCore */
        SCE_AUTHID_SYSCORE,
    };
    int32_t raised[2] = {POWER_MISSING, POWER_MISSING};
    pid_t self = getpid();
    uint64_t old_authid = kernel_get_ucred_authid(self);
    uint8_t old_caps[16], all_caps[16];
    memset(all_caps, 0xFF, sizeof(all_caps));

    if (old_authid && !kernel_get_ucred_caps(self, old_caps)) {
        kernel_set_ucred_caps(self, all_caps);
        for (int i = 0; i < 2; i++) {
            if (kernel_set_ucred_authid(self, authids[i])) continue;
            raised[i] = power_attempt(action);
            if (raised[i] >= 0) break;
        }
        kernel_set_ucred_authid(self, old_authid);
        kernel_set_ucred_caps(self, old_caps);
    }

    for (int i = 0; i < 2; i++)
        if (raised[i] >= 0) return raised[i];

    NOTIFY("Ein/Aus abgelehnt: %08X %08X %08X", plain, raised[0], raised[1]);
    return plain;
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
