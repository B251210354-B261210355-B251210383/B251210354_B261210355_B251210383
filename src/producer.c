/*
 * producer.c - Üretici iş parçacığının gerçekleştirimi
 */
#include "producer.h"
#include "deadlock.h"
#include "logger.h"
#include "system.h"
#include "utils.h"

void *producer_main(void *arg)
{
    ThreadCtx *t = (ThreadCtx *)arg;
    const ThreadConf *c = t->conf;
    const int out = c->out_buf;
    Buffer *B = &g_buffers[out];
    long long t_start = now_ns();

    log_msg(LOG_INFO, c->id, "üretici başladı: %s tamponuna her %d ms'de bir üretir",
            B->name, c->period_ms);

    while (!atomic_load(&g_stop)) {
        /* 1) Öğeyi üret (kilit dışında: kritik bölgeyi kısa tutmak için) */
        Item item = {0};
        item.value = rand_range(&t->seed, 1, 1000);

        /* 2) Tamponun kilidini al */
        int rc = buf_lock(t, out);
        if (rc == BUF_STOP)
            break;
        if (rc == BUF_VICTIM) {
            /* Üretici kilit beklerken başka kilit tutmaz; kurban seçilmez. Güvenlik için tekrar dene. */
            dl_victim_cancel(t->idx);
            continue;
        }

        /* 3) Tampon doluysa yer açılmasını bekle */
        rc = buf_wait_space(t, out);
        if (rc != BUF_OK) {
            buf_unlock(t, out);
            if (rc == BUF_VICTIM) {
                t->st.dropped++;
                log_msg(LOG_WARN, c->id, "KURTARMA: %d değerli öğe atıldı (%s yer açılmıyordu)",
                        item.value, B->name);
                dl_victim_done(t->idx);
                continue;
            }
            break;  /* BUF_STOP */
        }

        /* 4) Öğeyi ekle */
        int cnt = buf_put(t, out, item, BUF_PUT_NEW);
        t->st.produced++;
        atomic_fetch_add(&g_total_produced, 1);
        log_msg(LOG_EVENT, c->id, "%d üretti -> %s (doluluk %d/%d)",
                item.value, B->name, cnt, B->capacity);

        /* 5) Kilidi bırak */
        buf_unlock(t, out);

        /* 6) Bir sonraki üretime kadar bekle */
        dl_sleep(t->idx, c->period_ms);
    }

    t->st.life_ns = now_ns() - t_start;
    dl_set_state(t->idx, ST_DONE, -1);
    log_msg(LOG_INFO, c->id, "üretici sonlandı (üretilen: %ld)", t->st.produced);
    return NULL;
}
