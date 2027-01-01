/*
 * Kleiner Dienst auf Port 9095, der die CPU-Temperatur liefert.
 * Anfrage: 12 Bytes. Antwort: 4 x uint32 (0xFFAABBCC, Grad Celsius, 0, 0).
 */
#include <errno.h>
#include <stdint.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "notify.h"

#define PORT 9095

int sceKernelGetCpuTemperature(int *);

static void serve(int server) {
    for (;;) {
        int client = accept(server, 0, 0);
        if (client < 0) {
            if (errno == EINTR) continue;
            return; /* z.B. nach Ruhemodus: Dienst beenden, neu senden */
        }

        struct timeval timeout = {2, 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        uint8_t request[12];
        if (recv(client, request, sizeof(request), MSG_WAITALL) == sizeof(request)) {
            int temp = 0;
            if (sceKernelGetCpuTemperature(&temp) != 0) temp = 0;
            uint32_t response[4] = {0xFFAABBCCu, (uint32_t)temp, 0, 0};
            send(client, response, sizeof(response), MSG_NOSIGNAL);
        }
        close(client);
    }
}

int main(void) {
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) {
        NOTIFY("Temp-Sensor: kein Socket (%d)", errno);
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
        NOTIFY("Temp-Sensor: Port %d belegt, laeuft er schon?", PORT);
        close(server);
        return 1;
    }

    /* Eigener Prozess, damit der Payload-Loader nicht blockiert wird. */
    pid_t pid = fork();
    if (pid < 0) {
        NOTIFY("Temp-Sensor: Start fehlgeschlagen (%d)", errno);
        close(server);
        return 1;
    }
    if (pid == 0) {
        serve(server);
        close(server);
        _exit(0);
    }

    close(server);
    NOTIFY("Temp-Sensor laeuft auf Port %d", PORT);
    return 0;
}
