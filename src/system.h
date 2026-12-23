/*
 * system.h - Tüm modüllerin paylaştığı genel (global) yapılar
 *
 * Yapılandırma, tampon dizisi, iş parçacığı bağlamları ve programın
 * sonlanma bayrağı burada bildirilir; tanımları main.c içindedir.
 */
#ifndef SYSTEM_H
#define SYSTEM_H

#include <pthread.h>
#include <stdatomic.h>

#include "buffer.h"
#include "config.h"

/* Her iş parçacığının kendi istatistikleri (sadece kendisi yazar, sonda okunur) */
typedef struct {
    long produced;          /* tampona eklediği yeni öğe sayısı */
    long consumed;          /* tampondan aldığı (ve işlediği) öğe sayısı */
    long dropped;           /* kurtarma sırasında attığı öğe sayısı */
    long rollbacks;         /* kurtarma sırasında geri bıraktığı öğe sayısı */
    long long block_ns;     /* tampon dolu/boş diye koşul değişkeninde bekleme süresi */
    long long lockwait_ns;  /* meşgul kilidi bekleme süresi */
    long lock_acquires;     /* aldığı kilit sayısı */
    long lock_contended;    /* kilidi meşgul bulma sayısı */
    long lock_cancelled;    /* beklerken vazgeçtiği kilit isteği sayısı */
    long in_hand_at_stop;   /* program sonlanırken elinde kalan (tampona konamayan) öğe */
    long long life_ns;      /* iş parçacığının çalıştığı toplam süre (bloke oranı için) */
} ThreadStats;

/* İş parçacığı bağlamı: pthread_create'e argüman olarak verilir */
struct ThreadCtx {
    int idx;                 /* g_threads içindeki indis */
    const ThreadConf *conf;  /* yapılandırmadaki tanımı */
    pthread_t tid;
    unsigned int seed;       /* rand_r tohumu */
    ThreadStats st;
};

extern Config g_cfg;
extern Buffer g_buffers[MAX_BUFFERS];
extern ThreadCtx g_threads[MAX_THREADS];

/* 1 olduğunda tüm iş parçacıkları döngülerinden çıkar */
extern atomic_int g_stop;

/* Anlık durum raporu için toplam sayaçlar */
extern atomic_long g_total_produced;
extern atomic_long g_total_consumed;

#endif /* SYSTEM_H */
