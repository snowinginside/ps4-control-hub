/*
 * Der Dienst der App (payloads/ps4debug.bin). Port 9096: Cheats (ps4/cheat.h).
 * Port 9095: Temperatur, laufendes Spiel, Starten und Beenden.
 * Anfrage: 12 Bytes. Beginnt sie mit 'L', folgt die Titel-ID eines Spiels, das
 * gestartet werden soll; Antwort dann 0xFFAABBCC, 0x4C4E4348, Rückgabecode, 0.
 * Beginnt sie mit 'K', wird dieses Spiel beendet: 0xFFAABBCC, 0x4B494C4C, Code, 0.
 * 'P' + 'R'/'O'/'B' (Ruhemodus, aus, Neustart): 0xFFAABBCC, 0x50575221, Code, 0.
 * 'D' (Speicherplatz): 0xFFAABBCC, 0x44534B53, gesamt in MB, frei in MB.
 * Sonst (Statusabfrage) ist die Antwort: 4 x uint32
 *   0xFFAABBCC, Grad Celsius, CUSA-Nummer des laufenden Spiels (0 = keins),
 *   Prozess-ID des Spiels (0xFFFFFFFF = keins, 0 = nicht feststellbar).
 */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/user.h>

#include "launch.h"
#include "notify.h"
#include "ps4/cheat.h" /* app_info_t, sceKernelGetAppInfo */
#include "system.h"
#include "playtime.h"

#define PORT 9095
#define CHEAT_PORT 9096

int sceKernelGetCpuTemperature(int *);

/* Sucht den Prozess eines Spiels (Titel-ID CUSAxxxxx), bevorzugt eboot.bin. */
static void running_game(uint32_t *cusa, uint32_t *game_pid) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t size = 0;

    *cusa = 0;
    *game_pid = 0;
    if (sysctl(mib, 4, NULL, &size, NULL, 0)) return;
    size += size / 8;
    char *buf = malloc(size);
    if (!buf) return;

    if (!sysctl(mib, 4, buf, &size, NULL, 0)) {
        *game_pid = 0xFFFFFFFFu;
        for (char *ptr = buf; ptr < buf + size;) {
            struct kinfo_proc *ki = (struct kinfo_proc *)ptr;
            if (ki->ki_structsize <= 0) break;
            ptr += ki->ki_structsize;

            app_info_t info;
            memset(&info, 0, sizeof(info));
            if (sceKernelGetAppInfo(ki->ki_pid, &info) ||
                strncmp(info.title_id, "CUSA", 4)) continue;
            *cusa = (uint32_t)strtoul(info.title_id + 4, NULL, 10);
            *game_pid = (uint32_t)ki->ki_pid;
            if (!strcmp(ki->ki_comm, "eboot.bin")) break;
        }
    }
    free(buf);
}

static uint32_t current_game(void) {
    uint32_t cusa = 0, pid = 0;
    running_game(&cusa, &pid);
    return cusa;
}

static int open_server(uint16_t port) {
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) return -1;

    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(server, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        listen(server, 8) < 0) {
        close(server);
        return -1;
    }
    return server;
}

/*
 * Beendet das Spiel, aber nur wenn genau dieses gerade die große App ist.
 * 0 = beendet, -2 = läuft nicht (mehr), sonst Fehlercode des Systems.
 */
static int32_t close_title(const char *title_id) {
    uint32_t cusa = 0, pid = 0;
    running_game(&cusa, &pid);
    if (!pid || pid == 0xFFFFFFFFu) return -2;

    app_info_t info;
    memset(&info, 0, sizeof(info));
    if (sceKernelGetAppInfo((pid_t)pid, &info) ||
        strncmp(info.title_id, title_id, 9)) return -2;

    int32_t big_app = sceSystemServiceGetAppIdOfBigApp();
    if (big_app <= 0 || (uint32_t)big_app != info.app_id) return -2;

    return sceSystemServiceKillApp(info.app_id, -1, 0, 0);
}

static void answer(int client) {
    struct timeval timeout = {2, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    uint8_t request[12];
    if (recv(client, request, sizeof(request), MSG_WAITALL) == sizeof(request)) {
        uint32_t response[4] = {0xFFAABBCCu, 0, 0, 0};
        if (request[0] == 'L' || request[0] == 'K') {
            char title_id[10] = {0};
            memcpy(title_id, request + 1, 9);
            if (valid_title_id(title_id)) {
                if (request[0] == 'L') {
                    response[1] = 0x4C4E4348u;
                    response[2] = (uint32_t)launch_title(title_id);
                } else {
                    response[1] = 0x4B494C4Cu;
                    response[2] = (uint32_t)close_title(title_id);
                }
            }
        } else if (request[0] == 'P') {
            response[1] = 0x50575221u;
            playtime_save();
            response[2] = (uint32_t)power_action((char)request[1]);
        } else if (request[0] == 'D') {
            response[1] = 0x44534B53u;
            disk_space(&response[2], &response[3]);
        } else {
            int temp = 0;
            if (sceKernelGetCpuTemperature(&temp) != 0) temp = 0;
            response[1] = (uint32_t)temp;
            running_game(&response[2], &response[3]);
        }
        send(client, response, sizeof(response), MSG_NOSIGNAL);
    }
    close(client);
}

static void answer_cheat(int client) {
    struct timeval timeout = {3, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    cheat_handle(client);
    close(client);
}

static void close_servers(int *servers) {
    for (int i = 0; i < 2; i++) {
        if (servers[i] >= 0) close(servers[i]);
        servers[i] = -1;
    }
}

/*
 * Läuft dauerhaft. Nach Netzwerkabbrüchen (WLAN-Wechsel, Ruhemodus) können die
 * Lausch-Sockets tot sein, ohne dass accept() etwas meldet. Deshalb werden sie
 * bei Fehlern und nach einer Minute ohne Anfrage neu geöffnet.
 */
static void serve(int status_server) {
    static const uint16_t ports[2] = {PORT, CHEAT_PORT};
    int servers[2] = {status_server, -1};
    time_t active = monotonic_seconds();

    for (;;) {
        fd_set readable;
        FD_ZERO(&readable);
        int highest = -1;
        for (int i = 0; i < 2; i++) {
            if (servers[i] < 0) servers[i] = open_server(ports[i]);
            if (servers[i] < 0) continue;
            FD_SET(servers[i], &readable);
            if (servers[i] > highest) highest = servers[i];
        }
        if (highest < 0) {
            sleep(3);
            continue;
        }

        playtime_tick(current_game);

        struct timeval wait = {PLAY_STEP, 0};
        int ready = select(highest + 1, &readable, 0, 0, &wait);
        if (ready < 0 && errno == EINTR) continue;
        if (ready <= 0) {
            if (ready < 0 || monotonic_seconds() - active >= 60) {
                close_servers(servers);
                active = monotonic_seconds();
            }
            continue;
        }
        active = monotonic_seconds();

        for (int i = 0; i < 2; i++) {
            if (servers[i] < 0 || !FD_ISSET(servers[i], &readable)) continue;
            int client = accept(servers[i], 0, 0);
            if (client >= 0) {
                if (i == 0) answer(client);
                else answer_cheat(client);
            } else if (errno != EINTR && errno != ECONNABORTED) {
                close(servers[i]);
                servers[i] = -1;
            }
        }
    }
}

int main(void) {
    int server = open_server(PORT);
    if (server < 0) {
        NOTIFY("PS Control Dienst: Port %d belegt, laeuft er schon?", PORT);
        return 1;
    }

    /*
     * Bewusst ohne fork(): der abgespaltene Prozess wurde auf der PS4 wieder
     * beendet. Der Sensor bleibt deshalb im Thread des Payload-Laders. Dort
     * teilen sich alle Payloads einen Prozess, also weder setsid() noch
     * Signal-Handler ändern (MSG_NOSIGNAL reicht für abgebrochene Verbindungen).
     */
    playtime_load();
    NOTIFY("PS Control Dienst laeuft");
    serve(server);
    return 0;
}
