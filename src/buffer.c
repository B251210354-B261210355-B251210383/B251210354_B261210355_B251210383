/*
 * buffer.c - Paylaşılan sınırlı tamponun gerçekleştirimi
 *
 * Tüm kilit alma/bırakma ve bekleme olayları hem loglanır hem de
 * kilitlenme izleyicisine (deadlock.c) bildirilir.
 */
#include "buffer.h"
#include "deadlock.h"
#include "logger.h"
#include "system.h"
#include "utils.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

int buffer_init(Buffer *b, int index, const char *name, int capacity)
{
    memset(b, 0, sizeof(*b));
    snprintf(b->name, sizeof(b->name), "%s", name);
    b->index = index;
    b->capacity = capacity;

    b->items = calloc((size_t)capacity, sizeof(Item));
    if (b->items == NULL)
        return -1;

    if (pthread_mutex_init(&b->lock, NULL) != 0 ||
        pthread_cond_init(&b->not_full, NULL) != 0 ||
        pthread_cond_init(&b->not_empty, NULL) != 0) {
        free(b->items);
        return -1;
    }
    atomic_init(&b->contended, 0);
    atomic_init(&b->cancelled, 0);
    return 0;
}

void buffer_destroy(Buffer *b)
{
    pthread_mutex_destroy(&b->lock);
    pthread_cond_destroy(&b->not_full);
    pthread_cond_destroy(&b->not_empty);
    free(b->items);
    b->items = NULL;
}

int buf_is_full(const Buffer *b)
{
    return b->count >= b->capacity;
}

int buf_is_empty(const Buffer *b)
{
    return b->count == 0;
}

int buf_count(int b)
{
    /* count sadece kilit altında değişir; izleyici kilitsiz okuyabilsin diye atomik erişim */
    return __atomic_load_n(&g_buffers[b].count, __ATOMIC_RELAXED);
}

/* ------------------------------------------------------------------ */
/*  Kilit işlemleri                                                    */
/* ------------------------------------------------------------------ */

int buf_lock(ThreadCtx *t, int b)
{
    Buffer *B = &g_buffers[b];
    const char *me = t->conf->id;

    /* Önce beklemeden dene: kilit boşsa çekişme yok demektir */
    if (pthread_mutex_trylock(&B->lock) != 0) {
        atomic_fetch_add(&B->contended, 1);
        t->st.lock_contended++;
        dl_set_state(t->idx, ST_WAIT_LOCK, b);
        log_msg(LOG_LOCK, me, "%s kilidi meşgul, bekliyor", B->name);

        long long t0 = now_ns();
        for (;;) {
            struct timespec ts;
            abs_deadline(&ts, LOCK_POLL_MS);
            int r = pthread_mutex_timedlock(&B->lock, &ts);
            if (r == 0)
                break;  /* kilit alındı */

            if (r != ETIMEDOUT)
                log_msg(LOG_WARN, me, "pthread_mutex_timedlock hatası: %s", strerror(r));

            /* Zaman aşımı: sonlanma veya kurban isteği var mı? */
            int stop = atomic_load(&g_stop);
            if (stop || dl_victim_requested(t->idx)) {
                /*
                 * İstek iptal edildi: kilit alınmadı. Toplam istek sayısı
                 * (alınan + iptal edilen) çekişme oranının paydasıdır.
                 */
                atomic_fetch_add(&B->cancelled, 1);
                t->st.lock_cancelled++;
                t->st.lockwait_ns += now_ns() - t0;
                dl_set_state(t->idx, ST_RUNNING, -1);
                return stop ? BUF_STOP : BUF_VICTIM;
            }
        }
        t->st.lockwait_ns += now_ns() - t0;
    }

    /* --- KRİTİK BÖLGE BAŞLANGICI --- */
    dl_lock_acquired(t->idx, b);
    dl_victim_cancel(t->idx);  /* ilerleyebildik: bekleyen kurban isteği geçersiz */
    B->acquires++;
    t->st.lock_acquires++;
    log_msg(LOG_LOCK, me, "%s kilidini aldı", B->name);
    return BUF_OK;
}

void buf_unlock(ThreadCtx *t, int b)
{
    Buffer *B = &g_buffers[b];
    log_msg(LOG_LOCK, t->conf->id, "%s kilidini bıraktı", B->name);
    dl_lock_released(t->idx, b);
    pthread_mutex_unlock(&B->lock);
    /* --- KRİTİK BÖLGE SONU --- */
}

/*
 * Ortak koşul bekleme fonksiyonu.
 * want_space=1: tampon doluyken bekle (üretici tarafı)
 * want_space=0: tampon boşken bekle  (tüketici tarafı)
 * Döndüğünde mutex HER ZAMAN tekrar tutuluyordur.
 */
static int wait_cond(ThreadCtx *t, int b, int want_space)
{
    Buffer *B = &g_buffers[b];
    const char *me = t->conf->id;
    pthread_cond_t *cv = want_space ? &B->not_full : &B->not_empty;

    int must_wait = want_space ? buf_is_full(B) : buf_is_empty(B);
    if (!must_wait)
        return BUF_OK;

    log_msg(LOG_EVENT, me, "%s tamponu %s (%d/%d), bekliyor", B->name,
            want_space ? "DOLU" : "BOŞ", B->count, B->capacity);
    log_msg(LOG_LOCK, me, "%s kilidini bıraktı (koşul değişkeninde bekleme)", B->name);
    dl_cond_begin(t->idx, want_space ? ST_WAIT_SPACE : ST_WAIT_DATA, b);

    long long t0 = now_ns();
    int rc = BUF_OK;

    /* Sahte uyanmalara (spurious wakeup) karşı koşul döngüde kontrol edilir */
    while (want_space ? buf_is_full(B) : buf_is_empty(B)) {
        if (atomic_load(&g_stop)) {
            rc = BUF_STOP;
            break;
        }
        if (dl_victim_requested(t->idx)) {
            rc = BUF_VICTIM;
            break;
        }
        struct timespec ts;
        abs_deadline(&ts, COND_POLL_MS);
        pthread_cond_timedwait(cv, &B->lock, &ts);
    }

    t->st.block_ns += now_ns() - t0;
    dl_cond_end(t->idx, b);
    log_msg(LOG_LOCK, me, "%s kilidini yeniden aldı (bekleme bitti)", B->name);

    if (rc == BUF_OK)
        dl_victim_cancel(t->idx);
    return rc;
}

int buf_wait_space(ThreadCtx *t, int b)
{
    return wait_cond(t, b, 1);
}

int buf_wait_data(ThreadCtx *t, int b)
{
    return wait_cond(t, b, 0);
}

/* ------------------------------------------------------------------ */
/*  Ekleme / çıkarma (kilit tutulurken çağrılır)                       */
/* ------------------------------------------------------------------ */

int buf_put(ThreadCtx *t, int b, Item item, int mode)
{
    (void)t;
    Buffer *B = &g_buffers[b];

    if (mode != BUF_PUT_NEW) {
        /* Çıkarma işlemi geri alınıyor: istatistiği de geri al, öğenin zamanı korunur */
        B->removed--;
        B->wait_ns_total -= item.last_wait_ns;
        if (mode == BUF_PUT_ROLLBACK)
            B->rollbacks++;
    } else {
        item.t_insert_ns = now_ns();
        B->inserted++;
    }

    B->items[B->tail] = item;
    B->tail = (B->tail + 1) % B->capacity;
    __atomic_store_n(&B->count, B->count + 1, __ATOMIC_RELAXED);

    /* Veri bekleyen bir tüketiciyi uyandır */
    pthread_cond_signal(&B->not_empty);
    return B->count;
}

Item buf_get(ThreadCtx *t, int b, int *count_after)
{
    (void)t;
    Buffer *B = &g_buffers[b];

    Item item = B->items[B->head];
    B->head = (B->head + 1) % B->capacity;
    __atomic_store_n(&B->count, B->count - 1, __ATOMIC_RELAXED);

    item.last_wait_ns = now_ns() - item.t_insert_ns;
    B->wait_ns_total += item.last_wait_ns;
    B->removed++;

    /* Yer bekleyen bir üreticiyi uyandır */
    pthread_cond_signal(&B->not_full);

    if (count_after)
        *count_after = B->count;
    return item;
}

void buf_wake_all(void)
{
    for (int b = 0; b < g_cfg.nbuf; b++) {
        pthread_cond_broadcast(&g_buffers[b].not_full);
        pthread_cond_broadcast(&g_buffers[b].not_empty);
    }
}
