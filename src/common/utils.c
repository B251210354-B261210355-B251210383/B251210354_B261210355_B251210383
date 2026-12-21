/*
 * utils.c - Yardımcı fonksiyonların gerçekleştirimi
 */
#include "utils.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* Program başlangıç zamanı (time_start ile bir kez yazılır, sonra sadece okunur) */
static long long g_start_ns = 0;

long long now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

void time_start(void)
{
    g_start_ns = now_ns();
}

double elapsed_s(void)
{
    return (double)(now_ns() - g_start_ns) / 1e9;
}

void sleep_ms(int ms)
{
    if (ms <= 0)
        return;

    struct timespec req, rem;
    req.tv_sec = ms / 1000;
    req.tv_nsec = (long)(ms % 1000) * 1000000L;

    /* Bir sinyal uykuyu yarıda keserse kalan süre kadar uyumaya devam et */
    while (nanosleep(&req, &rem) == -1 && errno == EINTR)
        req = rem;
}

void abs_deadline(struct timespec *ts, int ms)
{
    clock_gettime(CLOCK_REALTIME, ts);
    ts->tv_sec += ms / 1000;
    ts->tv_nsec += (long)(ms % 1000) * 1000000L;

    /* Nanosaniye alanı 1 saniyeyi aşarsa saniyeye aktar */
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

char *str_trim(char *s)
{
    while (isspace((unsigned char)*s))
        s++;

    if (*s == '\0')
        return s;

    char *end = s + strlen(s) - 1;
    while (end > s && isspace((unsigned char)*end))
        *end-- = '\0';

    return s;
}

void str_remove_spaces(char *s)
{
    char *dst = s;
    for (; *s; s++) {
        if (!isspace((unsigned char)*s))
            *dst++ = *s;
    }
    *dst = '\0';
}

int rand_range(unsigned int *seed, int lo, int hi)
{
    if (hi <= lo)
        return lo;
    return lo + (int)(rand_r(seed) % (unsigned int)(hi - lo + 1));
}

/* UTF-8 metindeki karakter sayısı (devam baytları 10xxxxxx sayılmaz) */
static int utf8_len(const char *s)
{
    int n = 0;
    for (; *s; s++) {
        if (((unsigned char)*s & 0xC0) != 0x80)
            n++;
    }
    return n;
}

void fprint_pad(FILE *out, const char *s, int width)
{
    fputs(s, out);
    for (int i = utf8_len(s); i < width; i++)
        fputc(' ', out);
}
