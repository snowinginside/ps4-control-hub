/*
 * Spiele starten und beenden. Nach dem Vorbild des Payloads von HEN Companion
 * (https://github.com/iPedriNNz/Hen-Companion), MIT-Lizenz,
 * Copyright (c) 2026 Pedro Luiz Ferreira Vidal Cipriano. Siehe THIRD_PARTY.md.
 */
#pragma once

#include <stdint.h>
#include <string.h>

typedef struct {
    uint32_t size;
    uint32_t user_id;
    uint32_t app_opt;
    uint64_t crash_report;
    int32_t check_flag;
} lnc_app_param_t;

typedef struct { int32_t user_id[4]; } login_user_list_t;

int sceUserServiceInitialize(void *params);
int sceUserServiceGetForegroundUser(int32_t *user_id);
int sceUserServiceGetLoginUserIdList(login_user_list_t *list);
int sceUserServiceGetInitialUser(int32_t *user_id);
int32_t sceLncUtilLaunchApp(const char *title_id, const char *argv[], lnc_app_param_t *param);
int32_t sceSystemServiceLaunchApp(const char *title_id, const char *argv[], lnc_app_param_t *param);

int32_t sceSystemServiceGetAppIdOfBigApp(void);
int32_t sceSystemServiceKillApp(uint32_t app_id, int32_t opt, int32_t method, int32_t reason);

static int valid_user(int32_t id) {
    return id != -1 && id != 0 && id != 0xFF;
}

static int32_t current_user(void) {
    uint32_t priority = 0x2FF;
    /* Fehler egal: meist ist der Dienst schon gestartet. */
    sceUserServiceInitialize(&priority);

    int32_t id = -1;
    if (!sceUserServiceGetForegroundUser(&id) && valid_user(id)) return id;

    login_user_list_t list = {{-1, -1, -1, -1}};
    if (!sceUserServiceGetLoginUserIdList(&list)) {
        for (int i = 0; i < 4; i++) {
            if (valid_user(list.user_id[i])) return list.user_id[i];
        }
    }

    id = -1;
    if (!sceUserServiceGetInitialUser(&id) && valid_user(id)) return id;
    return -1;
}

/* Titel-ID: 4 Großbuchstaben + 5 Ziffern. */
static int valid_title_id(const char *t) {
    for (int i = 0; i < 4; i++) {
        if (t[i] < 'A' || t[i] > 'Z') return 0;
    }
    for (int i = 4; i < 9; i++) {
        if (t[i] < '0' || t[i] > '9') return 0;
    }
    return t[9] == 0;
}

/* Rückgabe >= 0: gestartet. Negativ: Fehlercode des Systems, -1 = kein Benutzer. */
static int32_t launch_title(const char *title_id) {
    int32_t user = current_user();
    if (user == -1) return -1;

    lnc_app_param_t param;
    memset(&param, 0, sizeof(param));
    param.size = sizeof(param);
    param.user_id = (uint32_t)user;
    param.check_flag = 2; /* LaunchApp_SkipSystemUpdate */

    const char *argv[] = {0};
    int32_t rc = sceLncUtilLaunchApp(title_id, argv, &param);
    if (rc < 0) {
        int32_t fallback = sceSystemServiceLaunchApp(title_id, argv, &param);
        if (fallback >= 0) rc = fallback;
    }
    return rc;
}
