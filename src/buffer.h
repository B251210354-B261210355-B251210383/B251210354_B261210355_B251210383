/*
 * buffer.h - Paylaşılan sınırlı tampon (bounded buffer)
 *
 * Her tampon dairesel bir dizi (circular array) olarak gerçekleştirilmiştir.
 * Senkronizasyon araçları:
 *   - lock      : karşılıklı dışlama (mutual exclusion) sağlayan mutex.
 *                 Tamponun içeriğine (head, tail, count) sadece bu kilidi
 *                 tutan iş parçacığı erişebilir -> kritik bölge.
 *   - not_full  : tampon doluyken üreticilerin beklediği koşul değişkeni.
 *   - not_empty : tampon boşken tüketicilerin beklediği koşul değişkeni.
 *
 * Kilit ve koşul beklemeleri zaman aşımlı (timed) yapılır. Böylece:
 *   - program süresi dolduğunda bekleyen iş parçacıkları sonlanabilir,
 *   - kilitlenme izleyicisi bir iş parçacığını "kurban" seçtiğinde
 *     o iş parçacığı beklemeyi bırakıp kurtarma işlemini yapabilir.
 *
 * Kullanım kuralı: buf_wait_*, buf_put, buf_get çağrılmadan önce buf_lock
 * ile tamponun kilidi alınmalı, iş bitince buf_unlock ile bırakılmalıdır.
 */
#ifndef BUFFER_H
#define BUFFER_H

#include <pthread.h>
#include <stdatomic.h>

#include "config.h"

/* İş parçacığı bağlamı system.h içinde tanımlıdır (döngüsel include'u önlemek için) */
typedef struct ThreadCtx ThreadCtx;

/* Tampon işlemlerinin dönüş kodları */
enum {
    BUF_OK = 0,      /* işlem başarılı */
    BUF_STOP = -1,   /* program sonlanıyor, iş parçacığı döngüden çıkmalı */
    BUF_VICTIM = -2  /* kilitlenme izleyicisi bu iş parçacığını kurban seçti */
};

/* buf_put'un "mode" parametresi */
enum {
    BUF_PUT_NEW = 0,      /* yeni öğe ekleniyor */
    BUF_PUT_ROLLBACK = 1, /* kilitlenme kurtarması: alma işlemi geri alınıyor */
    BUF_PUT_UNDO = 2      /* program sonlanırken alma işlemi geri alınıyor */
};

/* Zaman aşımlı beklemelerde durum kontrolü aralığı (ms) */
#define LOCK_POLL_MS 20
#define COND_POLL_MS 20

/* Tamponda tutulan öğe */
typedef struct {
    int value;              /* üretilen tamsayı */
    long long t_insert_ns;  /* tampona eklendiği an (bekleme süresi ölçümü için) */
    long long last_wait_ns; /* son çıkarılışında tamponda beklediği süre */
} Item;

/* Paylaşılan sınırlı tampon */
typedef struct {
    char name[MAX_NAME];
    int index;
    int capacity;

    Item *items;  /* dairesel dizi */
    int head;     /* bir sonraki çıkarılacak öğenin konumu */
    int tail;     /* bir sonraki eklenecek konum */
    int count;    /* tampondaki öğe sayısı */

    pthread_mutex_t lock;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;

    /* İstatistikler (count dışındakiler kilit altında güncellenir) */
    long inserted;          /* eklenen öğe sayısı */
    long removed;           /* çıkarılan öğe sayısı */
    long rollbacks;         /* kurtarma sırasında geri bırakılan öğe sayısı */
    long long wait_ns_total;/* öğelerin tamponda toplam bekleme süresi */
    long acquires;          /* kilidin kaç kez alındığı */
    atomic_long contended;  /* kilit istendiğinde meşgul bulunma sayısı (çekişme) */
    atomic_long cancelled;  /* beklenirken vazgeçilen kilit istekleri (kurban / sonlanma) */
} Buffer;

int  buffer_init(Buffer *b, int index, const char *name, int capacity);
void buffer_destroy(Buffer *b);

/* Dolu / boş kontrolleri (kilit tutulurken çağrılmalı) */
int buf_is_full(const Buffer *b);
int buf_is_empty(const Buffer *b);

/* Öğe sayısını kilitsiz (atomik) okur; izleyici ve durum raporu için */
int buf_count(int b);

/* b indisli tamponun kilidini alır. BUF_OK / BUF_STOP / BUF_VICTIM */
int buf_lock(ThreadCtx *t, int b);

/* b indisli tamponun kilidini bırakır. */
void buf_unlock(ThreadCtx *t, int b);

/* Tampon doluysa yer açılana kadar bekler (kilit tutulurken çağrılır). */
int buf_wait_space(ThreadCtx *t, int b);

/* Tampon boşsa veri gelene kadar bekler (kilit tutulurken çağrılır). */
int buf_wait_data(ThreadCtx *t, int b);

/*
 * Tampona öğe ekler (kilit tutulmalı ve yer olmalı). Eklendikten sonraki
 * doluluğu döndürür. mode: BUF_PUT_NEW / BUF_PUT_ROLLBACK / BUF_PUT_UNDO.
 * ROLLBACK ve UNDO'da daha önceki çıkarma işlemi istatistiklerden de geri alınır.
 */
int buf_put(ThreadCtx *t, int b, Item item, int mode);

/* Tampondan öğe çıkarır (kilit tutulmalı ve öğe olmalı). */
Item buf_get(ThreadCtx *t, int b, int *count_after);

/* Program sonunda bekleyen tüm iş parçacıklarını uyandırır. */
void buf_wake_all(void);

#endif /* BUFFER_H */
