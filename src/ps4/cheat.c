/*
 * Cheat-Dienst für PS4 (GoldHEN), Port 9096.
 * Schreibt Patches aus GoldHEN-JSON-Cheats in das laufende Spiel.
 *
 * Anfrage (Text):
 *   APPLY <TitleId> <Prozess> <1=an|0=aus> <Anzahl>
 *   <Offset hex> <AN-Bytes hex> <AUS-Bytes hex>     (je Patch eine Zeile)
 * Antwort: "OK <geschrieben>" oder "ERR <Grund>".
 *
 * Geschrieben wird nur, wenn an den Code-Stellen bereits die AN- oder die
 * AUS-Bytes stehen. So wird ein Cheat für die falsche Spielversion abgelehnt.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/user.h>

#include <ps4/kernel.h>
#include <ps4/mdbg.h>

#include "../notify.h"

#define PORT 9096
#define MAX_PATCHES 64
#define MAX_LEN 256
#define REQUEST_MAX (MAX_PATCHES * (MAX_LEN * 4 + 32) + 128)

typedef struct app_info {
    uint32_t app_id;
    uint64_t unknown1;
    char title_id[14];
    char unknown2[0x3c];
} app_info_t;

int sceKernelGetAppInfo(pid_t pid, app_info_t *info);

typedef struct patch {
    uint64_t offset;
    size_t len;
    uint8_t on[MAX_LEN];
    uint8_t off[MAX_LEN];
} patch_t;

static char request[REQUEST_MAX + 1];
static patch_t patches[MAX_PATCHES];

static pid_t find_game(const char *title_id, const char *process) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t size = 0;
    pid_t found = -1;

    if (sysctl(mib, 4, NULL, &size, NULL, 0)) return -1;
    size += size / 8; /* falls inzwischen Prozesse dazukommen */
    char *buf = malloc(size);
    if (!buf) return -1;

    if (!sysctl(mib, 4, buf, &size, NULL, 0)) {
        for (char *ptr = buf; ptr < buf + size;) {
            struct kinfo_proc *ki = (struct kinfo_proc *)ptr;
            if (ki->ki_structsize <= 0) break;
            ptr += ki->ki_structsize;

            app_info_t info;
            memset(&info, 0, sizeof(info));
            if (strcmp(ki->ki_comm, process) ||
                sceKernelGetAppInfo(ki->ki_pid, &info)) continue;
            if (!strncmp(info.title_id, title_id, strlen(title_id))) {
                found = ki->ki_pid;
                break;
            }
        }
    }
    free(buf);
    return found;
}

static int nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t parse_hex(const char *text, uint8_t *out) {
    size_t len = strlen(text);
    if (!len || len % 2 || len / 2 > MAX_LEN) return 0;
    for (size_t i = 0; i < len / 2; i++) {
        int high = nibble(text[2 * i]), low = nibble(text[2 * i + 1]);
        if (high < 0 || low < 0) return 0;
        out[i] = (uint8_t)(high << 4 | low);
    }
    return len / 2;
}

/* Echte Code-Stelle: ändert vorhandene Bytes, die sich prüfen lassen. */
static int is_code(const patch_t *p) {
    if (!memcmp(p->on, p->off, p->len)) return 0;
    for (size_t i = 0; i < p->len; i++) {
        if (p->off[i]) return 1;
    }
    return 0;
}

static void reply(int client, const char *text) {
    send(client, text, strlen(text), MSG_NOSIGNAL);
}

static void handle(int client) {
    size_t used = 0;
    int lines = 0, expected = 1;
    char title[16], process[32];
    int enable = 0, count = 0;

    while (lines < expected && used < REQUEST_MAX) {
        ssize_t n = recv(client, request + used, REQUEST_MAX - used, 0);
        if (n <= 0) return;
        for (ssize_t i = 0; i < n; i++) {
            if (request[used + i] == '\n') lines++;
        }
        used += n;
        request[used] = 0;
        if (expected == 1 && lines >= 1) {
            if (sscanf(request, "APPLY %15s %31s %d %d", title, process, &enable, &count) != 4 ||
                count < 1 || count > MAX_PATCHES) {
                reply(client, "ERR Anfrage ungueltig\n");
                return;
            }
            expected = 1 + count;
        }
    }
    if (lines < expected) {
        reply(client, "ERR Anfrage unvollstaendig\n");
        return;
    }

    char *line = strchr(request, '\n') + 1;
    for (int i = 0; i < count; i++) {
        char *end = strchr(line, '\n');
        *end = 0;
        char offset[20], on[MAX_LEN * 2 + 2], off[MAX_LEN * 2 + 2];
        if (sscanf(line, "%19s %513s %513s", offset, on, off) != 3) {
            reply(client, "ERR Patch ungueltig\n");
            return;
        }
        patches[i].offset = strtoull(offset, NULL, 16);
        patches[i].len = parse_hex(on, patches[i].on);
        if (!patches[i].len || parse_hex(off, patches[i].off) != patches[i].len) {
            reply(client, "ERR Bytes ungueltig\n");
            return;
        }
        line = end + 1;
    }

    pid_t pid = find_game(title, process);
    if (pid < 0) {
        reply(client, "ERR Spiel laeuft nicht\n");
        return;
    }
    intptr_t base = kernel_dynlib_mapbase_addr(pid, 0);
    if (!base) {
        reply(client, "ERR Spielspeicher nicht gefunden\n");
        return;
    }

    /*
     * Erst alles prüfen, dann erst schreiben. Master Codes enthalten auch reine
     * Datenwerte (AN == AUS) und freie Bereiche für neuen Code (AUS nur Nullen).
     * Deren Inhalt ist zur Laufzeit beliebig. Passt mindestens eine echte
     * Code-Stelle, ist die Spielversion bestätigt und diese dürfen abweichen.
     */
    uint8_t current[MAX_LEN];
    int verified = 0, unknown = 0;
    for (int i = 0; i < count; i++) {
        patch_t *p = &patches[i];
        if (mdbg_copyout(pid, base + p->offset, current, p->len)) {
            reply(client, "ERR Speicher nicht lesbar\n");
            return;
        }
        int matches = !memcmp(current, p->on, p->len) || !memcmp(current, p->off, p->len);
        if (is_code(p)) {
            if (!matches) {
                reply(client, "ERR Bytes passen nicht zur Spielversion\n");
                return;
            }
            verified++;
        } else if (!matches) {
            unknown++;
        }
    }
    if (unknown && !verified) {
        reply(client, "ERR Bytes passen nicht zur Spielversion\n");
        return;
    }

    /* An: erst Daten und neuer Code, dann die Sprünge dorthin. Aus: umgekehrt. */
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < count; i++) {
            patch_t *p = &patches[i];
            if (is_code(p) != (enable ? pass == 1 : pass == 0)) continue;
            const uint8_t *wanted = enable ? p->on : p->off;
            if (mdbg_copyin(pid, wanted, base + p->offset, p->len) ||
                mdbg_copyout(pid, base + p->offset, current, p->len) ||
                memcmp(current, wanted, p->len)) {
                /* Reine Datenwerte darf das Spiel sofort wieder ändern. */
                if (!memcmp(p->on, p->off, p->len)) continue;
                reply(client, "ERR Schreiben fehlgeschlagen\n");
                return;
            }
        }
    }

    char ok[32];
    snprintf(ok, sizeof(ok), "OK %d\n", count);
    reply(client, ok);
}

static void serve(int server) {
    for (;;) {
        int client = accept(server, 0, 0);
        if (client < 0) {
            if (errno == EINTR) continue;
            return; /* z.B. nach Ruhemodus: Dienst beenden, neu senden */
        }
        struct timeval timeout = {3, 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        handle(client);
        close(client);
    }
}

int main(void) {
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) {
        NOTIFY("Cheat-Dienst: kein Socket (%d)", errno);
        return 1;
    }

    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    address.sin_port = htons(PORT);
    address.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(server, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        listen(server, 4) < 0) {
        NOTIFY("Cheat-Dienst: Port %d belegt, laeuft er schon?", PORT);
        close(server);
        return 1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        NOTIFY("Cheat-Dienst: Start fehlgeschlagen (%d)", errno);
        close(server);
        return 1;
    }
    if (pid == 0) {
        serve(server);
        close(server);
        _exit(0);
    }

    close(server);
    NOTIFY("Cheat-Dienst laeuft auf Port %d", PORT);
    return 0;
}
