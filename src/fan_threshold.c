/* Setzt die Temperaturschwelle des PS4-Luefters ueber /dev/icc_fan. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/ioctl.h>

#include "notify.h"

#define FAN_SET 0xC01C8F07UL
#define FAN_GET 0xC01C8F08UL

/* Die App ueberschreibt das Byte hinter "OPCTEMP" mit der Zieltemperatur. */
static volatile const uint8_t config[8] = {'O', 'P', 'C', 'T', 'E', 'M', 'P', 68};

int main(void) {
    uint8_t profile[28] = {0};
    uint8_t target = config[7];

    if (target < 55 || target > 79) target = 68;

    int fd = open("/dev/icc_fan", O_RDWR);
    if (fd < 0) {
        NOTIFY("Luefter: /dev/icc_fan nicht erreichbar (%d)", errno);
        return 1;
    }

    /* Erst lesen, damit die uebrigen Regelparameter erhalten bleiben. */
    if (ioctl(fd, FAN_GET, profile) < 0) {
        NOTIFY("Luefter: Profil nicht lesbar (%d), nichts geaendert", errno);
        close(fd);
        return 1;
    }

    uint8_t previous = profile[5];
    profile[5] = target;

    if (ioctl(fd, FAN_SET, profile) < 0) {
        NOTIFY("Luefter: Setzen fehlgeschlagen (%d)", errno);
        close(fd);
        return 1;
    }

    memset(profile, 0, sizeof(profile));
    if (ioctl(fd, FAN_GET, profile) < 0 || profile[5] != target) {
        NOTIFY("Luefter: Schwelle wurde nicht uebernommen");
        close(fd);
        return 1;
    }

    close(fd);
    NOTIFY("Luefter-Schwelle: %u C (vorher %u C)", target, previous);
    return 0;
}
