/*
 * Spielzeit je Titel, gespeichert auf der PS4 (die App liest die Datei per FTP).
 * Format je Zeile: Titel-ID, Sekunden, zuletzt gespielt (Unix-Zeit).
 */
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#define PLAY_DIR "/data/pscontrol"
#define PLAY_FILE PLAY_DIR "/playtime.txt"
#define PLAY_MAX 512
#define PLAY_STEP 10 /* Sekunden zwischen zwei Messungen */
#define PLAY_GAP 30  /* längere Lücken (Ruhemodus) zählen nicht */

static struct play_entry {
    char id[10];
    unsigned long seconds, last;
} plays[PLAY_MAX];
static int play_count = 0, play_dirty = 0;
static uint32_t play_game = 0;
static time_t play_measured = 0, play_saved = 0;

static time_t monotonic_seconds(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec;
}

static void playtime_load(void) {
    FILE *file = fopen(PLAY_FILE, "r");
    if (!file) return;
    struct play_entry e;
    while (play_count < PLAY_MAX && fscanf(file, "%9s %lu %lu", e.id, &e.seconds, &e.last) == 3)
        plays[play_count++] = e;
    fclose(file);
}

/* Erst in eine zweite Datei schreiben, damit ein Abbruch nichts zerstört. */
static void playtime_save(void) {
    play_saved = monotonic_seconds();
    if (!play_dirty) return;
    mkdir(PLAY_DIR, 0777);
    FILE *file = fopen(PLAY_FILE ".tmp", "w");
    if (!file) return;
    for (int i = 0; i < play_count; i++)
        fprintf(file, "%s %lu %lu\n", plays[i].id, plays[i].seconds, plays[i].last);
    if (!fclose(file) && !rename(PLAY_FILE ".tmp", PLAY_FILE)) play_dirty = 0;
}

static void playtime_add(uint32_t cusa, time_t seconds) {
    char id[10];
    snprintf(id, sizeof(id), "CUSA%05u", cusa % 100000);
    int i = 0;
    while (i < play_count && strcmp(plays[i].id, id)) i++;
    if (i == play_count) {
        if (play_count == PLAY_MAX) return;
        memset(&plays[i], 0, sizeof(plays[i]));
        memcpy(plays[i].id, id, sizeof(id));
        play_count++;
    }
    plays[i].seconds += (unsigned long)seconds;
    plays[i].last = (unsigned long)time(0);
    play_dirty = 1;
}

/* Regelmäßig aufrufen; cusa = laufendes Spiel oder 0. */
static void playtime_tick(uint32_t (*current_game)(void)) {
    time_t now = monotonic_seconds();
    time_t passed = now - play_measured;
    if (passed < PLAY_STEP) return;
    uint32_t game = current_game();
    if (game && game == play_game && passed <= PLAY_GAP) playtime_add(game, passed);
    int changed = game != play_game;
    play_game = game;
    play_measured = now;
    if (changed || now - play_saved >= 60) playtime_save();
}
