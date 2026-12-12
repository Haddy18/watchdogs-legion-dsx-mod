#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "log.h"

static FILE *g_log = NULL;
static CRITICAL_SECTION g_lock;

/* Keep the last session instead of dropping it: a crash closes the game
 * before the log is read, so the file must survive the next start. */
static void rotate_log(const char *path)
{
    char prev[MAX_PATH];
    if (strlen(path) + 8 >= sizeof(prev))
        return;
    snprintf(prev, sizeof(prev), "%s.prev", path);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
        return;
    if (!MoveFileExA(path, prev, MOVEFILE_REPLACE_EXISTING))
        DeleteFileA(path);
}

/* The log is off unless wdlegion.ini says log = 1. */
void log_open(void)
{
    if (!g_cfg.log)
        return;
    char path[MAX_PATH];
    const char *base = getenv("LOCALAPPDATA");
    snprintf(path, sizeof(path), "%s\\wdlegion-hook.log", base ? base : ".");
    rotate_log(path);
    g_log = fopen(path, "w");
    if (!g_log)
        return;
    InitializeCriticalSection(&g_lock);
}

void log_line(const char *fmt, ...)
{
    if (!g_log)
        return;
    va_list ap;
    va_start(ap, fmt);
    EnterCriticalSection(&g_lock);
    vfprintf(g_log, fmt, ap);
    fputc('\n', g_log);
    fflush(g_log);
    LeaveCriticalSection(&g_lock);
    va_end(ap);
}
