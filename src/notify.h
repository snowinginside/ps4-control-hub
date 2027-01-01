#pragma once
#include <stdio.h>
#include <string.h>

typedef struct notify_request {
    char reserved[45];
    char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

#define NOTIFY(...) do {                                                  \
    notify_request_t req;                                                 \
    memset(&req, 0, sizeof(req));                                         \
    snprintf(req.message, sizeof(req.message), __VA_ARGS__);              \
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);            \
} while (0)
