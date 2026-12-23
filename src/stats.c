/*
 * stats.c - Performans raporunun gerçekleştirimi
 *
 * Bu fonksiyonlar tüm iş parçacıkları sonlandıktan (join) sonra çağrılır;
 * bu nedenle istatistiklere kilitsiz erişmek güvenlidir.
 */
#include "stats.h"
#include "deadlock.h"
#include "system.h"
#include "utils.h"

#include <unistd.h>

/* Sistem geneli toplamlar */
typedef struct {
    int nprod, ncons;
    long src_produced;   /* üreticilerin ürettiği (sisteme giren) öğe */
    long exited;         /* son tüketicilerin tükettiği (sistemden çıkan) öğe */
    long consumed_ops;   /* tüm tüketim işlemleri (aktarıcılar dahil) */
    long dropped, rollbacks;
    long dropped_inside;    /* tüketicilerin attığı (sisteme girmiş) öğeler */
    long long block_ns, lockwait_ns;
    long long life_ns;      /* tüm iş parçacıklarının toplam yaşam süresi */
    long in_hand;           /* sonlanmada elde kalan öğe */
    long in_buffers;        /* sonlanmada tamponlarda kalan öğe */
    long acquires, contended, cancelled;
    long removed;
    long long item_wait_ns;
} Totals;

static void compute(Totals *T)
{
    *T = (Totals){0};

    for (int i = 0; i < g_cfg.nthr; i++) {
        const ThreadConf *c = &g_cfg.threads[i];
        const ThreadStats *s = &g_threads[i].st;

        if (c->kind == TH_PRODUCER) {
            T->nprod++;
            T->src_produced += s->produced;
        } else {
            T->ncons++;
            T->consumed_ops += s->consumed;
            if (c->out_buf < 0)
                T->exited += s->consumed;
        }
        T->dropped += s->dropped;
        if (c->kind == TH_CONSUMER)
            T->dropped_inside += s->dropped;  /* sisteme girmiş öğeler */
        T->rollbacks += s->rollbacks;
        T->block_ns += s->block_ns;
        T->lockwait_ns += s->lockwait_ns;
        T->life_ns += s->life_ns;
        T->in_hand += s->in_hand_at_stop;
    }
    for (int b = 0; b < g_cfg.nbuf; b++) {
        const Buffer *B = &g_buffers[b];
        T->acquires += B->acquires;
        T->contended += atomic_load(&B->contended);
        T->cancelled += atomic_load(&B->cancelled);
        T->removed += B->removed;
        T->item_wait_ns += B->wait_ns_total;
        T->in_buffers += B->count;
    }
}

/* Bloke süresinin, iş parçacığının yaşam süresine oranı (%, en fazla 100) */
static double blocked_pct(long long blocked_ns, long long life_ns)
{
    if (life_ns <= 0)
        return 0.0;
    double p = 100.0 * (double)blocked_ns / (double)life_ns;
    return p > 100.0 ? 100.0 : p;
}

/*
 * Kaynak çekişmesi oranı: meşgul bulunan istek / toplam kilit isteği.
 * Toplam istek = başarıyla alınan + beklerken iptal edilen. Böylece oran
 * hiçbir zaman %100'ü geçemez (meşgul bulunan her istek ya alınır ya iptal edilir).
 */
static double contention_pct(long contended, long acquires, long cancelled)
{
    long requests = acquires + cancelled;
    return requests > 0 ? 100.0 * (double)contended / (double)requests : 0.0;
}

static long cpu_count(void)
{
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? n : 1;
}

void stats_report(FILE *o, double elapsed, double cpu_s)
{
    Totals T;
    compute(&T);
    if (elapsed <= 0)
        elapsed = 1e-9;

    fprintf(o, "\n==================== PERFORMANS RAPORU ====================\n");
    fprintf(o, "Yapılandırma         : %s\n", g_cfg.path);
    fprintf(o, "Çalışma süresi       : %.2f s\n", elapsed);
    fprintf(o, "İş parçacığı sayısı  : %d (%d üretici, %d tüketici)\n",
            g_cfg.nthr, T.nprod, T.ncons);

    /* --- İş parçacığı bazında --- */
    fprintf(o, "\n--- İş parçacığı bazında ---\n");
    fprintf(o, "ID    Tür        Üretilen Tüketilen Atılan GeriAl  Dolu/Boş bek.(ms) Kilit bek.(ms) Bloke(%%)\n");
    for (int i = 0; i < g_cfg.nthr; i++) {
        const ThreadConf *c = &g_cfg.threads[i];
        const ThreadStats *s = &g_threads[i].st;
        const char *kind = (c->kind == TH_PRODUCER) ? "üretici"
                         : (c->out_buf >= 0)        ? "aktarıcı" : "tüketici";
        double blk_ms = s->block_ns / 1e6;
        double lck_ms = s->lockwait_ns / 1e6;
        double pct = blocked_pct(s->block_ns + s->lockwait_ns, s->life_ns);

        fprintf(o, "%-5s ", c->id);
        fprint_pad(o, kind, 10);
        fprintf(o, " %8ld %9ld %6ld %6ld %17.1f %14.1f %8.1f\n",
                s->produced, s->consumed, s->dropped, s->rollbacks, blk_ms, lck_ms, pct);
    }

    /* --- Tampon bazında --- */
    fprintf(o, "\n--- Tampon bazında ---\n");
    fprintf(o, "Tampon Kapasite Eklenen Çıkarılan Kalan Ort.bekleme(ms) Kilit isteği  İptal Çekişme(%%)\n");
    for (int b = 0; b < g_cfg.nbuf; b++) {
        const Buffer *B = &g_buffers[b];
        long cont = atomic_load(&B->contended);
        long canc = atomic_load(&B->cancelled);
        double avg_wait = B->removed > 0 ? (B->wait_ns_total / 1e6) / (double)B->removed : 0.0;
        double cont_pct = contention_pct(cont, B->acquires, canc);
        fprintf(o, "%-6s %8d %7ld %9ld %5d %15.3f %12ld %6ld %9.1f\n",
                B->name, B->capacity, B->inserted, B->removed, B->count,
                avg_wait, B->acquires + canc, canc, cont_pct);
    }

    /* --- Sistem metrikleri --- */
    double avg_item_wait = T.removed > 0 ? (T.item_wait_ns / 1e6) / (double)T.removed : 0.0;
    double avg_blk = g_cfg.nthr > 0 ? (T.block_ns / 1e6) / g_cfg.nthr : 0.0;
    double avg_lck = g_cfg.nthr > 0 ? (T.lockwait_ns / 1e6) / g_cfg.nthr : 0.0;
    double blk_pct = blocked_pct(T.block_ns + T.lockwait_ns, T.life_ns);
    double cpu_pct = cpu_s / elapsed * 100.0;
    double cont_pct = contention_pct(T.contended, T.acquires, T.cancelled);
    int dl = dl_detected_count();

    fprintf(o, "\n--- Sistem metrikleri ---\n");
    fprintf(o, "Verim (sistemden çıkan öğe)       : %.2f öğe/s  (%ld öğe)\n", T.exited / elapsed, T.exited);
    fprintf(o, "Verim (tüm tüketim işlemleri)     : %.2f işlem/s (%ld işlem)\n", T.consumed_ops / elapsed, T.consumed_ops);
    fprintf(o, "Üretim hızı (üreticiler)          : %.2f öğe/s  (%ld öğe)\n", T.src_produced / elapsed, T.src_produced);
    fprintf(o, "Ortalama öğe bekleme süresi       : %.3f ms (öğenin tamponda geçirdiği süre)\n", avg_item_wait);
    fprintf(o, "Ort. bloke süresi (iş parçacığı)  : %.1f ms (süre oranı %%%.1f)\n", avg_blk + avg_lck, blk_pct);
    fprintf(o, "   - dolu/boş tampon beklemesi    : %.1f ms\n", avg_blk);
    fprintf(o, "   - kilit beklemesi              : %.1f ms\n", avg_lck);
    fprintf(o, "Kaynak çekişmesi                  : %%%.2f (%ld / %ld kilit isteği meşgul buldu; %ld istek iptal edildi)\n",
            cont_pct, T.contended, T.acquires + T.cancelled, T.cancelled);
    fprintf(o, "CPU kullanımı                     : %%%.1f (tek çekirdeğe göre), %%%.1f (%ld çekirdeğe göre), CPU süresi %.2f s\n",
            cpu_pct, cpu_pct / (double)cpu_count(), cpu_count(), cpu_s);
    /* Öğe dengesi: sisteme giren her öğe ya çıkmış, ya tamponda, ya atılmış, ya elde olmalı */
    /* Üreticinin attığı öğe tampona hiç girmediği için dengeye katılmaz */
    long accounted = T.exited + T.in_buffers + T.dropped_inside + T.in_hand;
    fprintf(o, "Öğe dengesi                       : giren %ld = çıkan %ld + tamponda %ld + atılan %ld + elde %ld  [%s]\n",
            T.src_produced, T.exited, T.in_buffers, T.dropped_inside, T.in_hand,
            accounted == T.src_produced ? "TUTARLI, kayıp yok" : "TUTARSIZ");
    fprintf(o, "Tespit edilen kilitlenme          : %d\n", dl);
    fprintf(o, "Başarılı kurtarma                 : %d (geri alınan öğe: %ld, atılan öğe: %ld)\n",
            dl_recovered_count(), T.rollbacks, T.dropped);
    fprintf(o, "Kilitlenme sıklığı                : %.2f / dakika\n", dl / (elapsed / 60.0));
    fprintf(o, "===========================================================\n");
}

int stats_csv(const char *path, double elapsed, double cpu_s)
{
    Totals T;
    compute(&T);
    if (elapsed <= 0)
        elapsed = 1e-9;

    FILE *f = fopen(path, "a+");
    if (f == NULL) {
        perror("CSV dosyası açılamadı");
        return -1;
    }

    /* Dosya boşsa başlık satırı yaz */
    fseek(f, 0, SEEK_END);
    if (ftell(f) == 0) {
        fprintf(f, "yapilandirma,sure_s,uretici,tuketici,uretilen,sistemden_cikan,verim_oge_s,"
                   "tuketim_islem_s,ort_oge_bekleme_ms,ort_bloke_ms,bloke_yuzde,ort_kilit_bekleme_ms,"
                   "cekisme_yuzde,cpu_yuzde,kilitlenme,kurtarma,kilitlenme_dk,atilan,geri_alinan,kilit_istegi,iptal_edilen_istek\n");
    }

    double avg_item_wait = T.removed > 0 ? (T.item_wait_ns / 1e6) / (double)T.removed : 0.0;
    double avg_blk = (T.block_ns + T.lockwait_ns) / 1e6 / g_cfg.nthr;
    double blk_pct = blocked_pct(T.block_ns + T.lockwait_ns, T.life_ns);
    double avg_lck = T.lockwait_ns / 1e6 / g_cfg.nthr;
    double cont_pct = contention_pct(T.contended, T.acquires, T.cancelled);
    int dl = dl_detected_count();

    fprintf(f, "%s,%.2f,%d,%d,%ld,%ld,%.2f,%.2f,%.3f,%.1f,%.1f,%.1f,%.2f,%.1f,%d,%d,%.2f,%ld,%ld,%ld,%ld\n",
            g_cfg.path, elapsed, T.nprod, T.ncons, T.src_produced, T.exited,
            T.exited / elapsed, T.consumed_ops / elapsed, avg_item_wait,
            avg_blk, blk_pct, avg_lck,
            cont_pct, cpu_s / elapsed * 100.0, dl, dl_recovered_count(),
            dl / (elapsed / 60.0), T.dropped, T.rollbacks,
            T.acquires + T.cancelled, T.cancelled);
    fclose(f);
    return 0;
}
