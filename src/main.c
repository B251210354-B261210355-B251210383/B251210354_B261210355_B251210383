/*
 * main.c - Üretici-Tüketici sistemi ve kilitlenme izleyicisi: ana program
 *
 * Kullanım:
 *   ./bin/uretici_tuketici <yapilandirma_dosyasi> [seçenekler]
 *
 * Seçenekler:
 *   -v          konsola üretim/tüketim olaylarını da yaz
 *   -vv         konsola kilit alma/bırakma olaylarını da yaz (çok ayrıntılı)
 *   -l <dosya>  tüm olayları (kilit olayları dahil) log dosyasına yaz
 *   -c <dosya>  özet metrikleri CSV dosyasına ekle (deney tabloları için)
 *   -t <sn>     yapılandırmadaki çalışma süresini geçersiz kıl
 *   -h          yardım
 *
 * Akış:
 *   1) Yapılandırma dosyası okunur ve doğrulanır.
 *   2) Tamponlar ve kilitlenme tabloları hazırlanır.
 *   3) Üretici, tüketici ve izleyici iş parçacıkları başlatılır.
 *   4) Ana iş parçacığı süre dolana kadar periyodik durum yazar.
 *   5) Süre dolunca (veya Ctrl+C) tüm iş parçacıklarına dur sinyali verilir,
 *      hepsi join ile beklenir ve performans raporu yazdırılır.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

#include "buffer.h"
#include "config.h"
#include "consumer.h"
#include "deadlock.h"
#include "logger.h"
#include "producer.h"
#include "stats.h"
#include "system.h"
#include "utils.h"

/* system.h'de bildirilen genel değişkenlerin tanımları */
Config g_cfg;
Buffer g_buffers[MAX_BUFFERS];
ThreadCtx g_threads[MAX_THREADS];
atomic_int g_stop;
atomic_long g_total_produced;
atomic_long g_total_consumed;

/* Ctrl+C ile erken sonlandırma bayrağı */
static volatile sig_atomic_t g_sigint = 0;

static void on_sigint(int sig)
{
    (void)sig;
    g_sigint = 1;
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "Kullanım: %s <yapilandirma_dosyasi> [-v|-vv] [-l log] [-c csv] [-t sn]\n"
            "  -v        üretim/tüketim olaylarını konsola yaz\n"
            "  -vv       kilit alma/bırakma olaylarını da konsola yaz\n"
            "  -l dosya  tüm olayları log dosyasına yaz\n"
            "  -c dosya  özet metrikleri CSV dosyasına ekle\n"
            "  -t sn     çalışma süresini geçersiz kıl\n",
            prog);
}

/* Toplam süreç CPU zamanı (kullanıcı + sistem), saniye */
static double process_cpu_seconds(void)
{
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0)
        return 0.0;
    return (double)ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6 +
           (double)ru.ru_stime.tv_sec + ru.ru_stime.tv_usec / 1e6;
}

/* Periyodik durum satırı: "t=5s üretilen=.. tüketilen=.. | A:3/22 B:5/12 | kilitlenme=0" */
static void print_status(int sec)
{
    char bufs[256] = "";
    size_t pos = 0;
    for (int b = 0; b < g_cfg.nbuf && pos < sizeof(bufs); b++) {
        pos += (size_t)snprintf(bufs + pos, sizeof(bufs) - pos, "%s%s:%d/%d",
                                b ? " " : "", g_buffers[b].name, buf_count(b),
                                g_buffers[b].capacity);
    }
    log_msg(LOG_INFO, "ANA", "durum t=%ds üretilen=%ld tüketilen=%ld | %s | kilitlenme=%d",
            sec, atomic_load(&g_total_produced), atomic_load(&g_total_consumed),
            bufs, dl_detected_count());
}

int main(int argc, char **argv)
{
    const char *cfg_path = NULL, *log_path = NULL, *csv_path = NULL;
    int verbosity = 0, t_override = -1;

    /* --- Komut satırı argümanları --- */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-v") == 0) {
            verbosity = 1;
        } else if (strcmp(argv[i], "-vv") == 0) {
            verbosity = 2;
        } else if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) {
            log_path = argv[++i];
        } else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            csv_path = argv[++i];
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            t_override = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else if (argv[i][0] != '-' && cfg_path == NULL) {
            cfg_path = argv[i];
        } else {
            usage(argv[0]);
            return 1;
        }
    }
    if (cfg_path == NULL) {
        usage(argv[0]);
        return 1;
    }

    /* --- 1) Yapılandırma --- */
    if (config_load(cfg_path, &g_cfg) != 0) {
        fprintf(stderr, "Yapılandırma dosyasında hata var, program sonlandırılıyor.\n");
        return 1;
    }
    if (t_override > 0)
        g_cfg.duration_s = t_override;

    time_start();
    if (log_init(log_path, verbosity) != 0)
        return 1;

    config_print(stdout, &g_cfg);
    if (log_file())
        config_print(log_file(), &g_cfg);

    /* --- 2) Tamponlar ve kilitlenme tabloları --- */
    for (int b = 0; b < g_cfg.nbuf; b++) {
        if (buffer_init(&g_buffers[b], b, g_cfg.buffers[b].name, g_cfg.buffers[b].capacity) != 0) {
            fprintf(stderr, "HATA: %s tamponu oluşturulamadı\n", g_cfg.buffers[b].name);
            return 1;
        }
    }
    dl_init();
    atomic_init(&g_stop, 0);
    atomic_init(&g_total_produced, 0);
    atomic_init(&g_total_consumed, 0);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_sigint;
    sigaction(SIGINT, &sa, NULL);

    /* --- 3) İş parçacıklarını başlat --- */
    log_msg(LOG_INFO, "ANA", "%d iş parçacığı başlatılıyor, süre %d sn", g_cfg.nthr, g_cfg.duration_s);
    long long run_start = now_ns();

    int started = 0;
    for (int i = 0; i < g_cfg.nthr; i++) {
        ThreadCtx *t = &g_threads[i];
        memset(t, 0, sizeof(*t));
        t->idx = i;
        t->conf = &g_cfg.threads[i];
        t->seed = (unsigned int)time(NULL) ^ (unsigned int)(i * 2654435761u);

        void *(*fn)(void *) = (t->conf->kind == TH_PRODUCER) ? producer_main : consumer_main;
        int rc = pthread_create(&t->tid, NULL, fn, t);
        if (rc != 0) {
            fprintf(stderr, "HATA: %s başlatılamadı: %s\n", t->conf->id, strerror(rc));
            break;
        }
        started++;
    }

    pthread_t monitor;
    int monitor_ok = 0;
    if (started == g_cfg.nthr) {
        monitor_ok = (pthread_create(&monitor, NULL, dl_monitor_main, NULL) == 0);
        if (!monitor_ok)
            fprintf(stderr, "HATA: kilitlenme izleyicisi başlatılamadı\n");
    }

    /* --- 4) Süre dolana kadar bekle, 5 saniyede bir durum yaz --- */
    if (started == g_cfg.nthr && monitor_ok) {
        long long end = run_start + (long long)g_cfg.duration_s * 1000000000LL;
        int next_status = 5;
        while (now_ns() < end) {
            sleep_ms(100);
            if (g_sigint) {
                log_msg(LOG_WARN, "ANA", "Ctrl+C alındı, program erken sonlandırılıyor");
                break;
            }
            int sec = (int)((now_ns() - run_start) / 1000000000LL);
            if (sec >= next_status) {
                print_status(sec);
                next_status += 5;
            }
        }
    }

    /* --- 5) Sonlandırma --- */
    double elapsed = (now_ns() - run_start) / 1e9;
    log_msg(LOG_INFO, "ANA", "süre doldu, iş parçacıkları durduruluyor");
    atomic_store(&g_stop, 1);
    buf_wake_all();

    for (int i = 0; i < started; i++)
        pthread_join(g_threads[i].tid, NULL);
    if (monitor_ok)
        pthread_join(monitor, NULL);

    log_msg(LOG_INFO, "ANA", "tüm iş parçacıkları sonlandı");

    double cpu = process_cpu_seconds();
    stats_report(stdout, elapsed, cpu);
    if (log_file())
        stats_report(log_file(), elapsed, cpu);
    if (csv_path)
        stats_csv(csv_path, elapsed, cpu);

    for (int b = 0; b < g_cfg.nbuf; b++)
        buffer_destroy(&g_buffers[b]);
    log_close();

    return (started == g_cfg.nthr) ? 0 : 1;
}
