/*
 * logger.h - Loglama modülü
 *
 * Tüm iş parçacıkları aynı anda log yazabildiği için satırların birbirine
 * karışmaması amacıyla yazma işlemi ayrı bir mutex ile korunur.
 *
 * Log seviyeleri (küçükten büyüğe):
 *   LOG_LOCK  : kilit alma / bırakma / kilit bekleme olayları
 *   LOG_EVENT : üretim, tüketim, tampon dolu/boş bekleme olayları
 *   LOG_INFO  : başlangıç, bitiş, periyodik durum bilgisi
 *   LOG_WARN  : kilitlenme (deadlock) tespiti ve kurtarma
 *
 * Konsola hangi seviyelerin yazılacağı -v / -vv parametresiyle seçilir.
 * Log dosyası (-l) verilmişse TÜM seviyeler dosyaya yazılır.
 */
#ifndef LOGGER_H
#define LOGGER_H

#include <stdio.h>

typedef enum {
    LOG_LOCK = 0,
    LOG_EVENT = 1,
    LOG_INFO = 2,
    LOG_WARN = 3
} LogLevel;

/*
 * path      : log dosyası yolu (NULL ise dosyaya yazılmaz)
 * verbosity : 0 -> konsola INFO ve üstü
 *             1 -> konsola EVENT ve üstü (üretim/tüketim de görünür)
 *             2 -> konsola her şey (kilit olayları dahil)
 * Başarılıysa 0, dosya açılamazsa -1 döner.
 */
int log_init(const char *path, int verbosity);

/* Log dosyasını kapatır. */
void log_close(void);

/* Log dosyasının FILE göstericisi (yoksa NULL). Rapor dosyaya da yazılsın diye. */
FILE *log_file(void);

/* Belirtilen seviyedeki mesajın en az bir hedefe (konsol/dosya) yazılıp yazılmayacağı */
int log_enabled(LogLevel lvl);

/*
 * Log satırı yazar. Biçim:
 *   [   12.345 s] [OLAY ] P1   A tamponuna 57 ekledi (doluluk 3/22)
 * who: olayı gerçekleştiren iş parçacığının kimliği (P1, C2, IZLEYICI ...)
 */
void log_msg(LogLevel lvl, const char *who, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

#endif /* LOGGER_H */
