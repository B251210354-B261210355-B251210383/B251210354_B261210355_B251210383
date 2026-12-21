/*
 * consumer.c - Tüketici iş parçacığının gerçekleştirimi
 */
#include "consumer.h"
#include "deadlock.h"
#include "logger.h"
#include "system.h"
#include "utils.h"

/* Tüketilen verinin "işlenmesi": aktarıcı tüketiciler sonucu sonraki tampona yazar */
static int process_value(int v)
{
    return (v * 2) % 100000 + 1;
}

/* Kurtarma sırasında rastgele kısa bekleme: iki iş parçacığı hemen yine çarpışmasın */
static void backoff(ThreadCtx *t)
{
    dl_sleep(t->idx, rand_range(&t->seed, 1, 20));
}

/* ------------------------------------------------------------------ */
/*  1) Son tüketici: A>C1                                              */
/* ------------------------------------------------------------------ */
static void run_terminal(ThreadCtx *t)
{
    const ThreadConf *c = t->conf;
    const int in = c->in_buf;
    Buffer *IN = &g_buffers[in];

    while (!atomic_load(&g_stop)) {
        int rc = buf_lock(t, in);
        if (rc == BUF_STOP)
            break;
        if (rc == BUF_VICTIM) {
            dl_victim_cancel(t->idx);
            continue;
        }

        rc = buf_wait_data(t, in);
        if (rc != BUF_OK) {
            buf_unlock(t, in);
            if (rc == BUF_STOP)
                break;
            dl_victim_cancel(t->idx);
            continue;
        }

        int cnt;
        Item item = buf_get(t, in, &cnt);
        t->st.consumed++;
        atomic_fetch_add(&g_total_consumed, 1);
        log_msg(LOG_EVENT, c->id, "%d tüketti <- %s (doluluk %d/%d)",
                item.value, IN->name, cnt, IN->capacity);
        buf_unlock(t, in);

        /* Hesaplama simülasyonu */
        dl_sleep(t->idx, c->period_ms);
    }
}

/* ------------------------------------------------------------------ */
/*  2) Aktarıcı (güvenli): B>C3>A, kilitler ayrı ayrı alınır            */
/* ------------------------------------------------------------------ */
static void run_forward_safe(ThreadCtx *t)
{
    const ThreadConf *c = t->conf;
    const int in = c->in_buf, out = c->out_buf;
    Buffer *IN = &g_buffers[in], *OUT = &g_buffers[out];

    while (!atomic_load(&g_stop)) {
        /* --- Giriş tamponundan al --- */
        int rc = buf_lock(t, in);
        if (rc == BUF_STOP)
            break;
        if (rc == BUF_VICTIM) {
            dl_victim_cancel(t->idx);
            continue;
        }
        rc = buf_wait_data(t, in);
        if (rc != BUF_OK) {
            buf_unlock(t, in);
            if (rc == BUF_STOP)
                break;
            dl_victim_cancel(t->idx);
            continue;
        }
        int cnt;
        Item item = buf_get(t, in, &cnt);
        t->st.consumed++;
        atomic_fetch_add(&g_total_consumed, 1);
        log_msg(LOG_EVENT, c->id, "%d tüketti <- %s (doluluk %d/%d)",
                item.value, IN->name, cnt, IN->capacity);
        buf_unlock(t, in);

        /* --- İşle (hiçbir kilit tutulmuyor) --- */
        dl_sleep(t->idx, c->period_ms);
        Item outitem = {0};
        outitem.value = process_value(item.value);

        /* --- Çıkış tamponuna ekle --- */
        rc = buf_lock(t, out);
        if (rc == BUF_STOP) {
            /* Sonlanma: öğe elde kaldı (kayıp değil, raporda ayrıca sayılır) */
            t->st.in_hand_at_stop++;
            break;
        }
        if (rc == BUF_VICTIM) {
            /* kilit tutmadığı için normalde seçilmez; seçildiyse öğeyi at */
            t->st.dropped++;
            dl_victim_done(t->idx);
            continue;
        }
        rc = buf_wait_space(t, out);
        if (rc != BUF_OK) {
            buf_unlock(t, out);
            if (rc == BUF_STOP) {
                /* Sonlanma: çıkış tamponu doluydu, öğe elde kaldı */
                t->st.in_hand_at_stop++;
                break;
            }
            /* Kurban: döngüsel bağımlılığı kırmak için elindeki öğeyi at */
            t->st.dropped++;
            log_msg(LOG_WARN, c->id, "KURTARMA: %d değerli öğe atıldı (%s yer açılmıyordu)",
                    outitem.value, OUT->name);
            dl_victim_done(t->idx);
            continue;
        }
        cnt = buf_put(t, out, outitem, BUF_PUT_NEW);
        t->st.produced++;
        log_msg(LOG_EVENT, c->id, "%d işledi, %d üretti -> %s (doluluk %d/%d)",
                item.value, outitem.value, OUT->name, cnt, OUT->capacity);
        buf_unlock(t, out);
    }
}

/* ------------------------------------------------------------------ */
/*  3) Aktarıcı (tut-ve-bekle): giriş kilidi tutulurken çıkış kilidi   */
/*     istenir. Yapay kilitlenme deneyi (Deney 3) için.                */
/* ------------------------------------------------------------------ */
static void run_forward_holdwait(ThreadCtx *t)
{
    const ThreadConf *c = t->conf;
    const int in = c->in_buf, out = c->out_buf;
    Buffer *IN = &g_buffers[in], *OUT = &g_buffers[out];

    while (!atomic_load(&g_stop)) {
        /* --- 1. kilit: giriş tamponu --- */
        int rc = buf_lock(t, in);
        if (rc == BUF_STOP)
            break;
        if (rc == BUF_VICTIM) {
            dl_victim_cancel(t->idx);
            continue;
        }
        rc = buf_wait_data(t, in);
        if (rc != BUF_OK) {
            buf_unlock(t, in);
            if (rc == BUF_STOP)
                break;
            dl_victim_cancel(t->idx);
            continue;
        }

        int cnt;
        Item item = buf_get(t, in, &cnt);
        log_msg(LOG_EVENT, c->id, "%d aldı <- %s (doluluk %d/%d), %s kilidi tutuluyor",
                item.value, IN->name, cnt, IN->capacity, IN->name);

        /* İşleme, giriş kilidi TUTULURKEN yapılıyor (tehlikeli tasarım, bilerek) */
        dl_sleep(t->idx, c->period_ms);
        Item outitem = {0};
        outitem.value = process_value(item.value);

        /* --- 2. kilit: çıkış tamponu (giriş kilidi hâlâ elde) --- */
        log_msg(LOG_EVENT, c->id, "%s kilidini tutarken %s kilidini istiyor", IN->name, OUT->name);
        rc = buf_lock(t, out);
        if (rc == BUF_OK) {
            rc = buf_wait_space(t, out);
            if (rc != BUF_OK)
                buf_unlock(t, out);
        }

        if (rc == BUF_STOP) {
            /*
             * Program sonlanıyor: elimizdeki öğe kaybolmasın. Giriş kilidi
             * hiç bırakılmadığı için öğeyi geri koyacak yer kesinlikle var.
             * (Kurtarma sayılmaz, sadece alma işlemi geri alınır.)
             */
            buf_put(t, in, item, BUF_PUT_UNDO);
            log_msg(LOG_EVENT, c->id, "sonlanma: %d değerli öğe %s tamponuna geri bırakıldı",
                    item.value, IN->name);
            buf_unlock(t, in);
            break;
        }
        if (rc == BUF_VICTIM) {
            /*
             * KURTARMA (geri alma / rollback): giriş tamponunun kilidi hep
             * elimizde olduğu için tampona kimse ekleme yapamadı; aldığımız
             * öğeyi geri koyacak yer kesinlikle var. Öğeyi geri bırak,
             * kilidi serbest bırak ve rastgele bir süre geri çekil.
             */
            buf_put(t, in, item, BUF_PUT_ROLLBACK);
            t->st.rollbacks++;
            log_msg(LOG_WARN, c->id, "KURTARMA: %d değerli öğe %s tamponuna geri bırakıldı, %s kilidi serbest",
                    item.value, IN->name, IN->name);
            buf_unlock(t, in);
            dl_victim_done(t->idx);
            backoff(t);
            continue;
        }

        /* Başarılı aktarım */
        cnt = buf_put(t, out, outitem, BUF_PUT_NEW);
        t->st.consumed++;
        t->st.produced++;
        atomic_fetch_add(&g_total_consumed, 1);
        log_msg(LOG_EVENT, c->id, "%d işledi, %d üretti -> %s (doluluk %d/%d)",
                item.value, outitem.value, OUT->name, cnt, OUT->capacity);

        /* Kilitleri ters sırada bırak */
        buf_unlock(t, out);
        buf_unlock(t, in);
    }
}

void *consumer_main(void *arg)
{
    ThreadCtx *t = (ThreadCtx *)arg;
    const ThreadConf *c = t->conf;
    const char *in = g_buffers[c->in_buf].name;
    long long t_start = now_ns();

    if (c->out_buf < 0) {
        log_msg(LOG_INFO, c->id, "tüketici başladı: %s tamponundan tüketir, işlem süresi %d ms",
                in, c->period_ms);
        run_terminal(t);
    } else if (g_cfg.holdwait) {
        log_msg(LOG_INFO, c->id, "aktarıcı başladı (TUT-VE-BEKLE): %s -> %s, işlem süresi %d ms",
                in, g_buffers[c->out_buf].name, c->period_ms);
        run_forward_holdwait(t);
    } else {
        log_msg(LOG_INFO, c->id, "aktarıcı başladı: %s -> %s, işlem süresi %d ms",
                in, g_buffers[c->out_buf].name, c->period_ms);
        run_forward_safe(t);
    }

    t->st.life_ns = now_ns() - t_start;
    dl_set_state(t->idx, ST_DONE, -1);
    log_msg(LOG_INFO, c->id, "tüketici sonlandı (tüketilen: %ld)", t->st.consumed);
    return NULL;
}
