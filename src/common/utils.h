/*
 * utils.h - Projenin her yerinde kullanılan yardımcı fonksiyonlar
 *
 * Zaman ölçümü, milisaniye çözünürlüklü uyku, zaman aşımı hesaplama,
 * metin (string) işlemleri ve rastgele sayı üretimi burada toplanmıştır.
 */
#ifndef UTILS_H
#define UTILS_H

#include <stdio.h>
#include <time.h>

/* Monoton saate göre şu anki zaman (nanosaniye). Süre ölçümleri için kullanılır. */
long long now_ns(void);

/* Programın başlangıç anını kaydeder; elapsed_s() bu ana göre hesaplanır. */
void time_start(void);

/* Program başlangıcından bu yana geçen süre (saniye). Log zaman damgası için. */
double elapsed_s(void);

/*
 * Milisaniye cinsinden uyku.
 * Not: C'deki sleep() saniye cinsinden çalıştığı için ödevde istenen
 * milisaniyelik zamanlama nanosleep() ile gerçekleştirilmiştir.
 */
void sleep_ms(int ms);

/*
 * pthread_mutex_timedlock / pthread_cond_timedwait için "şu andan ms
 * milisaniye sonra" anlamına gelen mutlak zaman aşımı değerini hesaplar.
 * Bu fonksiyonlar CLOCK_REALTIME kullandığı için gerçek saat kullanılır.
 */
void abs_deadline(struct timespec *ts, int ms);

/* Metnin başındaki ve sonundaki boşlukları siler, aynı göstericiyi döndürür. */
char *str_trim(char *s);

/* Metindeki tüm boşluk karakterlerini siler ("P1 > A" -> "P1>A"). */
void str_remove_spaces(char *s);

/* [lo, hi] aralığında rastgele tamsayı (iş parçacığı güvenli rand_r ile). */
int rand_range(unsigned int *seed, int lo, int hi);

/*
 * UTF-8 metni ekranda kapladığı karakter sayısına göre sağa boşlukla
 * doldurarak yazar. printf'in %-10s biçimi Türkçe karakterleri (ç, ş, ü...)
 * 2 bayt saydığı için tablolar kayar; bu fonksiyon bunu önler.
 */
void fprint_pad(FILE *out, const char *s, int width);

#endif /* UTILS_H */
