/*
 * stats.h - Performans metriklerinin hesaplanması ve raporlanması
 *
 * Ölçülen metrikler (ödev Bölüm 2.c):
 *   - Verim (throughput): saniyede sistemden çıkan / tüketilen öğe sayısı
 *   - Ortalama bekleme süresi: bir öğenin tamponda geçirdiği ortalama süre
 *   - İş parçacığı bloke olma süreleri: kilit bekleme + dolu/boş bekleme
 *   - CPU kullanımı: getrusage ile ölçülen süreç CPU zamanı / gerçek süre
 *   - Kilitlenme sıklığı: dakikadaki kilitlenme sayısı
 *   - Kaynak çekişmesi: kilit isteklerinin yüzde kaçının meşgul kilide denk geldiği
 */
#ifndef STATS_H
#define STATS_H

#include <stdio.h>

/* Ayrıntılı performans raporunu yazar. elapsed: çalışma süresi (s), cpu_s: CPU süresi (s) */
void stats_report(FILE *out, double elapsed, double cpu_s);

/* Özet metrikleri CSV dosyasına bir satır olarak ekler (dosya yoksa başlık yazar). */
int stats_csv(const char *path, double elapsed, double cpu_s);

#endif /* STATS_H */
