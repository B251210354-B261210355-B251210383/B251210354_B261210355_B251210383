/*
 * logger.c - Loglama modülünün gerçekleştirimi
 */
#include "logger.h"
#include "utils.h"

#include <pthread.h>
#include <stdarg.h>
#include <string.h>

static FILE *g_fp = NULL;                 /* log dosyası (opsiyonel) */
static LogLevel g_console_min = LOG_INFO; /* konsola yazılacak en düşük seviye */

/*
 * Log yazımını koruyan mutex. Bu mutex kilitlenme analizine dahil DEĞİLDİR:
 * her zaman en içte ve çok kısa süre tutulur, içindeyken başka hiçbir kilit
 * istenmez; bu yüzden döngüsel beklemeye katılamaz.
 */
static pthread_mutex_t g_log_mtx = PTHREAD_MUTEX_INITIALIZER;

static const char *level_tag(LogLevel lvl)
{
    switch (lvl) {
    case LOG_LOCK:  return "KILIT";
    case LOG_EVENT: return "OLAY ";
    case LOG_INFO:  return "BILGI";
    case LOG_WARN:  return "UYARI";
    }
    return "?????";
}

int log_init(const char *path, int verbosity)
{
    if (verbosity >= 2)
        g_console_min = LOG_LOCK;
    else if (verbosity == 1)
        g_console_min = LOG_EVENT;
    else
        g_console_min = LOG_INFO;

    if (path != NULL) {
        g_fp = fopen(path, "w");
        if (g_fp == NULL) {
            perror("Log dosyası açılamadı");
            return -1;
        }
        /* Çok sayıda satır yazılacağı için büyük tamponla yaz (performans) */
        setvbuf(g_fp, NULL, _IOFBF, 1 << 16);
    }
    return 0;
}

void log_close(void)
{
    if (g_fp != NULL) {
        fclose(g_fp);
        g_fp = NULL;
    }
}

FILE *log_file(void)
{
    return g_fp;
}

int log_enabled(LogLevel lvl)
{
    return lvl >= g_console_min || g_fp != NULL;
}

void log_msg(LogLevel lvl, const char *who, const char *fmt, ...)
{
    int to_console = (lvl >= g_console_min);
    int to_file = (g_fp != NULL);

    /* Hiçbir hedefe yazılmayacaksa metni biçimlendirme zahmetine girme */
    if (!to_console && !to_file)
        return;

    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    double t = elapsed_s();

    pthread_mutex_lock(&g_log_mtx);
    if (to_console) {
        printf("[%9.3f s] [%s] %-8s %s\n", t, level_tag(lvl), who ? who : "-", msg);
    }
    if (to_file) {
        fprintf(g_fp, "[%9.3f s] [%s] %-8s %s\n", t, level_tag(lvl), who ? who : "-", msg);
    }
    pthread_mutex_unlock(&g_log_mtx);
}
