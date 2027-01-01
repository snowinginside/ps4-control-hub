/*
 * Ruhemodus, Ausschalten, Neustart und freier Speicher.
 * Die Systemfunktionen werden erst bei Bedarf gesucht: fehlt eine auf einer
 * Firmware, laufen Sensor und Cheats trotzdem.
 */
#pragma once

#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/param.h>
#include <sys/mount.h>

int sceKernelLoadStartModule(const char *name, size_t argc, const void *argv,
                             uint32_t flags, void *option, int *result);
int sceKernelDlsym(int handle, const char *symbol, void **address);
int _fstatfs(int fd, struct statfs *buffer);

static void *system_symbol(const char *name) {
    static int module = 0;
    if (module <= 0)
        module = sceKernelLoadStartModule("libSceSystemService.sprx", 0, 0, 0, 0, 0);
    if (module <= 0)
        module = sceKernelLoadStartModule("/system/common/lib/libSceSystemService.sprx", 0, 0, 0, 0, 0);
    void *address = 0;
    if (module <= 0 || sceKernelDlsym(module, name, &address)) return 0;
    return address;
}

/* 'R' Ruhemodus, 'O' ausschalten, 'B' neu starten. >= 0 = angenommen. */
static int32_t power_action(char action) {
    const char *first, *second;
    if (action == 'R') {
        /* Ruhemodus: erster Weg mit Argument 2, Ersatz mit Argument 0 */
        int (*request)(int) = (int (*)(int))system_symbol("sceShellCoreUtilRequestShutdown");
        int32_t rc = request ? request(2) : -1;
        if (rc >= 0) return rc;
        int (*standby)(int) = (int (*)(int))system_symbol("sceSystemStateMgrEnterStandby");
        return standby ? standby(0) : rc;
    } else if (action == 'O') {
        first = "sceSystemStateMgrTurnOff";
        second = "sceSystemServiceRequestPowerOff";
    } else if (action == 'B') {
        first = "sceSystemStateMgrReboot";
        second = "sceSystemServiceRequestReboot";
    } else {
        return -1;
    }
    int (*call)(void) = (int (*)(void))system_symbol(first);
    int32_t rc = call ? call() : -1;
    if (rc >= 0) return rc;
    call = (int (*)(void))system_symbol(second);
    return call ? call() : rc;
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
