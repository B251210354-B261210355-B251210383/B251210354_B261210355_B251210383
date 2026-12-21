/*
 * deadlock.c - Kilitlenme tespit ve kurtarma modülünün gerçekleştirimi
 *
 * Yöntemin ayrıntılı açıklaması deadlock.h dosyasındadır.
 */
#include "deadlock.h"
#include "logger.h"
#include "system.h"
#include "utils.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* İzleyici bir kurbanın yanıt vermesi için kaç kontrol bekleyecek */
#define RETRY_CHECKS 10

/* Ayrıntılı kilitlenme raporu konsola ilk kaç kez yazılsın (sonrası sadece dosyaya) */
#define DETAILED_REPORTS_ON_CONSOLE 5

/*
 * Kaynak tahsis ve bekleme tabloları. Bu tablolar g_dl_mtx ile korunur.
 * g_dl_mtx her zaman en içte ve çok kısa süre tutulur (içindeyken başka
 * kilit istenmez), bu nedenle kendisi bir kilitlenmeye yol açamaz.
 */
static pthread_mutex_t g_dl_mtx = PTHREAD_MUTEX_INITIALIZER;
static ThreadState g_state[MAX_THREADS];   /* iş parçacığı durumu */
static int g_wait_buf[MAX_THREADS];        /* beklediği tampon (-1: yok) */
static unsigned long g_seq[MAX_THREADS];   /* her durum değişikliğinde artan sayaç */
static int g_holder[MAX_BUFFERS];          /* kilidin sahibi iş parçacığı (-1: boş) */

static atomic_int g_victim[MAX_THREADS];   /* kurban istek bayrakları */
static atomic_int g_detected;              /* tespit edilen kilitlenme sayısı */
static atomic_int g_recovered;             /* tamamlanan kurtarma sayısı */

/* Hangi tampona kimlerin ürettiği / kimlerin tükettiği (sabit, dl_init'te hesaplanır) */
static int g_prod_of[MAX_BUFFERS][MAX_THREADS];
static int g_nprod[MAX_BUFFERS];
static int g_cons_of[MAX_BUFFERS][MAX_THREADS];
static int g_ncons[MAX_BUFFERS];

/* İzleyicinin analiz ettiği anlık görüntü */
typedef struct {
    ThreadState st[MAX_THREADS];
    int wb[MAX_THREADS];
    unsigned long seq[MAX_THREADS];
    int holder[MAX_BUFFERS];
    int count[MAX_BUFFERS];
} Snapshot;

/* ------------------------------------------------------------------ */
/*  İş parçacıklarının çağırdığı bildirim fonksiyonları                */
/* ------------------------------------------------------------------ */

void dl_init(void)
{
    for (int b = 0; b < MAX_BUFFERS; b++) {
        g_holder[b] = -1;
        g_nprod[b] = 0;
        g_ncons[b] = 0;
    }
    for (int t = 0; t < MAX_THREADS; t++) {
        g_state[t] = ST_RUNNING;
        g_wait_buf[t] = -1;
        g_seq[t] = 0;
        atomic_init(&g_victim[t], 0);
    }
    atomic_init(&g_detected, 0);
    atomic_init(&g_recovered, 0);

    /* Üretici/tüketici ilişkilerini çıkar (Kaynak Tahsis Grafiğinin sabit kısmı) */
    for (int t = 0; t < g_cfg.nthr; t++) {
        const ThreadConf *c = &g_cfg.threads[t];
        if (c->out_buf >= 0)
            g_prod_of[c->out_buf][g_nprod[c->out_buf]++] = t;
        if (c->in_buf >= 0)
            g_cons_of[c->in_buf][g_ncons[c->in_buf]++] = t;
    }
}

/* g_dl_mtx tutulurken çağrılır */
static void set_state_locked(int t, ThreadState s, int b)
{
    g_state[t] = s;
    g_wait_buf[t] = b;
    g_seq[t]++;
}

void dl_set_state(int t, ThreadState s, int b)
{
    pthread_mutex_lock(&g_dl_mtx);
    set_state_locked(t, s, b);
    pthread_mutex_unlock(&g_dl_mtx);
}

void dl_lock_acquired(int t, int b)
{
    pthread_mutex_lock(&g_dl_mtx);
    g_holder[b] = t;
    set_state_locked(t, ST_RUNNING, -1);
    pthread_mutex_unlock(&g_dl_mtx);
}

void dl_lock_released(int t, int b)
{
    pthread_mutex_lock(&g_dl_mtx);
    if (g_holder[b] == t)
        g_holder[b] = -1;
    g_seq[t]++;
    pthread_mutex_unlock(&g_dl_mtx);
}

void dl_cond_begin(int t, ThreadState s, int b)
{
    /* pthread_cond_wait mutex'i geçici olarak bırakır: tabloda da sahipsiz göster */
    pthread_mutex_lock(&g_dl_mtx);
    if (g_holder[b] == t)
        g_holder[b] = -1;
    set_state_locked(t, s, b);
    pthread_mutex_unlock(&g_dl_mtx);
}

void dl_cond_end(int t, int b)
{
    pthread_mutex_lock(&g_dl_mtx);
    g_holder[b] = t;
    set_state_locked(t, ST_RUNNING, -1);
    pthread_mutex_unlock(&g_dl_mtx);
}

void dl_sleep(int t, int ms)
{
    dl_set_state(t, ST_SLEEPING, -1);
    sleep_ms(ms);
    dl_set_state(t, ST_RUNNING, -1);
}

int dl_victim_requested(int t)
{
    return atomic_load(&g_victim[t]);
}

void dl_victim_done(int t)
{
    if (atomic_exchange(&g_victim[t], 0))
        atomic_fetch_add(&g_recovered, 1);
}

void dl_victim_cancel(int t)
{
    atomic_store(&g_victim[t], 0);
}

int dl_detected_count(void)
{
    return atomic_load(&g_detected);
}

int dl_recovered_count(void)
{
    return atomic_load(&g_recovered);
}

const char *dl_state_name(ThreadState s)
{
    switch (s) {
    case ST_RUNNING:    return "çalışıyor";
    case ST_SLEEPING:   return "uyuyor";
    case ST_WAIT_LOCK:  return "kilit-bekliyor";
    case ST_WAIT_SPACE: return "yer-bekliyor";
    case ST_WAIT_DATA:  return "veri-bekliyor";
    case ST_DONE:       return "bitti";
    }
    return "?";
}

/* ------------------------------------------------------------------ */
/*  Analiz                                                             */
/* ------------------------------------------------------------------ */

static void take_snapshot(Snapshot *s)
{
    pthread_mutex_lock(&g_dl_mtx);
    memcpy(s->st, g_state, sizeof(g_state));
    memcpy(s->wb, g_wait_buf, sizeof(g_wait_buf));
    memcpy(s->seq, g_seq, sizeof(g_seq));
    memcpy(s->holder, g_holder, sizeof(g_holder));
    pthread_mutex_unlock(&g_dl_mtx);

    for (int b = 0; b < g_cfg.nbuf; b++)
        s->count[b] = buf_count(b);
}

static int is_blocked(ThreadState s)
{
    return s == ST_WAIT_LOCK || s == ST_WAIT_SPACE || s == ST_WAIT_DATA;
}

/*
 * İlerleyebilirlik (sabit nokta) analizi. dead[t]=1 olan iş parçacıkları
 * kilitlenmiş kümededir. Küme büyüklüğünü döndürür.
 */
static int analyze(const Snapshot *s, int *dead)
{
    int n = g_cfg.nthr;
    int can[MAX_THREADS];

    for (int t = 0; t < n; t++)
        can[t] = (s->st[t] == ST_RUNNING || s->st[t] == ST_SLEEPING);

    int changed = 1;
    while (changed) {
        changed = 0;
        for (int t = 0; t < n; t++) {
            if (can[t] || !is_blocked(s->st[t]))
                continue;

            int b = s->wb[t];
            int ok = 0;

            if (b < 0) {
                ok = 1;  /* tutarsız ara durum: güvenli tarafta kal */
            } else {
                /*
                 * Her bekleme türünde, devam edebilmek için tamponun kilidi
                 * gerekir. Koşul değişkeninde bekleyen iş parçacığı da uyandığında
                 * mutex'i yeniden almak zorundadır; mutex kilitlenmiş birindeyse
                 * koşul sağlanmış olsa bile ilerleyemez.
                 */
                int h = s->holder[b];
                int lock_ok = (h < 0 || h == t || can[h]);

                if (s->st[t] == ST_WAIT_LOCK) {
                    ok = lock_ok;
                } else if (s->st[t] == ST_WAIT_SPACE) {
                    int cond_ok = (s->count[b] < g_buffers[b].capacity);
                    for (int i = 0; !cond_ok && i < g_ncons[b]; i++)
                        cond_ok = can[g_cons_of[b][i]];
                    ok = lock_ok && cond_ok;
                } else { /* ST_WAIT_DATA */
                    int cond_ok = (s->count[b] > 0);
                    for (int i = 0; !cond_ok && i < g_nprod[b]; i++)
                        cond_ok = can[g_prod_of[b][i]];
                    ok = lock_ok && cond_ok;
                }
            }

            if (ok) {
                can[t] = 1;
                changed = 1;
            }
        }
    }

    int nd = 0;
    for (int t = 0; t < n; t++) {
        dead[t] = is_blocked(s->st[t]) && !can[t];
        nd += dead[t];
    }
    return nd;
}

/* Bekleme grafiğinde t'nin beklediği (kilitlenmiş kümedeki) iş parçacıkları */
static int successors(const Snapshot *s, const int *dead, int t, int *out)
{
    int k = 0;
    int b = s->wb[t];
    if (b < 0)
        return 0;

    /* Tamponun kilidi kilitlenmiş birindeyse her bekleme türü için o kişiyi bekler */
    int h = s->holder[b];
    if (h >= 0 && h != t && dead[h])
        out[k++] = h;

    if (s->st[t] == ST_WAIT_LOCK) {
        /* sadece kilit sahibi (yukarıda eklendi) */
    } else if (s->st[t] == ST_WAIT_SPACE) {
        for (int i = 0; i < g_ncons[b]; i++) {
            int c = g_cons_of[b][i];
            if (c != t && dead[c])
                out[k++] = c;
        }
    } else if (s->st[t] == ST_WAIT_DATA) {
        for (int i = 0; i < g_nprod[b]; i++) {
            int p = g_prod_of[b][i];
            if (p != t && dead[p])
                out[k++] = p;
        }
    }
    return k;
}

/* DFS ile döngü arama. color: 0=ziyaret edilmedi, 1=yığında, 2=bitti */
static int dfs(const Snapshot *s, const int *dead, int u, int *color, int *parent,
               int *cyc_start, int *cyc_end)
{
    int succ[MAX_THREADS];
    int k = successors(s, dead, u, succ);

    color[u] = 1;
    for (int i = 0; i < k; i++) {
        int v = succ[i];
        if (color[v] == 0) {
            parent[v] = u;
            if (dfs(s, dead, v, color, parent, cyc_start, cyc_end))
                return 1;
        } else if (color[v] == 1) {
            /* geri kenar bulundu -> döngü: v -> ... -> u -> v */
            *cyc_start = v;
            *cyc_end = u;
            return 1;
        }
    }
    color[u] = 2;
    return 0;
}

/* Döngüyü cycle[] dizisine yazar, uzunluğunu döndürür (yoksa 0) */
static int find_cycle(const Snapshot *s, const int *dead, int *cycle)
{
    int color[MAX_THREADS] = {0};
    int parent[MAX_THREADS];
    int cs = -1, ce = -1;

    for (int t = 0; t < g_cfg.nthr; t++) {
        if (dead[t] && color[t] == 0 && dfs(s, dead, t, color, parent, &cs, &ce))
            break;
    }
    if (cs < 0)
        return 0;

    /* ce'den parent zinciriyle cs'ye geri git, sonra ters çevir */
    int len = 0;
    for (int x = ce; x != cs; x = parent[x])
        cycle[len++] = x;
    cycle[len++] = cs;
    for (int i = 0; i < len / 2; i++) {
        int tmp = cycle[i];
        cycle[i] = cycle[len - 1 - i];
        cycle[len - 1 - i] = tmp;
    }
    return len;
}

/* t'nin tuttuğu kilitlerin isimlerini yazar; en az bir kilit tutuyorsa 1 döner */
static int held_locks(const Snapshot *s, int t, char *out, size_t sz)
{
    int any = 0;
    out[0] = '\0';
    for (int b = 0; b < g_cfg.nbuf; b++) {
        if (s->holder[b] == t) {
            size_t len = strlen(out);
            snprintf(out + len, sz - len, "%s%s", any ? "," : "", g_buffers[b].name);
            any = 1;
        }
    }
    if (!any)
        snprintf(out, sz, "-");
    return any;
}

/* u'nun beklediği şeyin kısa açıklaması: "B kilidi", "A tamponunda yer" ... */
static void wait_desc(const Snapshot *s, int u, char *out, size_t sz)
{
    int b = s->wb[u];
    const char *name = (b >= 0) ? g_buffers[b].name : "?";
    /* Koşul sağlanmış ama hâlâ bekliyorsa aslında mutex'i geri almayı bekliyordur */
    int cond_met = (b >= 0) &&
        ((s->st[u] == ST_WAIT_SPACE && s->count[b] < g_buffers[b].capacity) ||
         (s->st[u] == ST_WAIT_DATA && s->count[b] > 0));

    switch (s->st[u]) {
    case ST_WAIT_LOCK:  snprintf(out, sz, "%s kilidi", name); break;
    case ST_WAIT_SPACE:
    case ST_WAIT_DATA:
        if (cond_met)
            snprintf(out, sz, "%s kilidi (uyandı)", name);
        else
            snprintf(out, sz, "%s tamponunda %s", name, s->st[u] == ST_WAIT_SPACE ? "yer" : "veri");
        break;
    default:            snprintf(out, sz, "-"); break;
    }
}

/* Kilitlenmenin ayrıntılarını kullanıcıya gösterir */
static void report_deadlock(const Snapshot *s, const int *dead, int nd, int id)
{
    /* İlk birkaç rapor konsolda ayrıntılı, sonrakiler sadece log dosyasında ayrıntılı */
    LogLevel detail = (id <= DETAILED_REPORTS_ON_CONSOLE) ? LOG_WARN : LOG_EVENT;

    log_msg(LOG_WARN, "IZLEYICI",
            "*** KİLİTLENME TESPİT EDİLDİ (#%d) - %d iş parçacığı kalıcı olarak bloke ***", id, nd);

    /* Bloke olmuş iş parçacıkları */
    for (int t = 0; t < g_cfg.nthr; t++) {
        if (!dead[t])
            continue;
        char held[64], wait[64];
        held_locks(s, t, held, sizeof(held));
        wait_desc(s, t, wait, sizeof(wait));
        log_msg(detail, "IZLEYICI", "  bloke: %-4s bekliyor: %-20s tuttuğu kilitler: %s",
                g_cfg.threads[t].id, wait, held);
    }

    /* Döngüsel bekleme (Bekleme Grafiği üzerinde) */
    int cycle[MAX_THREADS];
    int len = find_cycle(s, dead, cycle);
    if (len > 0) {
        char line[700];
        size_t pos = 0;
        for (int i = 0; i < len && pos < sizeof(line) - 1; i++) {
            char w[64];
            wait_desc(s, cycle[i], w, sizeof(w));
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%s --(%s)--> ",
                                    g_cfg.threads[cycle[i]].id, w);
        }
        if (pos < sizeof(line) - 1)
            snprintf(line + pos, sizeof(line) - pos, "%s", g_cfg.threads[cycle[0]].id);
        log_msg(detail, "IZLEYICI", "  döngüsel bekleme: %s", line);
    } else {
        log_msg(detail, "IZLEYICI", "  döngü bulunamadı: bekledikleri kaynağı üretecek iş parçacığı yok");
    }

    /* Kaynak çekişmesi: her kilidin sahibi ve bekleyen sayısı */
    for (int b = 0; b < g_cfg.nbuf; b++) {
        int waiters = 0;
        for (int t = 0; t < g_cfg.nthr; t++) {
            if (s->st[t] == ST_WAIT_LOCK && s->wb[t] == b)
                waiters++;
        }
        if (waiters > 0 || s->holder[b] >= 0) {
            log_msg(detail, "IZLEYICI", "  kaynak çekişmesi: %s kilidi sahibi=%s, bekleyen=%d, doluluk=%d/%d",
                    g_buffers[b].name,
                    s->holder[b] >= 0 ? g_cfg.threads[s->holder[b]].id : "yok",
                    waiters, s->count[b], g_buffers[b].capacity);
        }
    }
}

/*
 * Kurban seçimi. Önce "tut ve bekle" yapanlar (kilit tutarken kilit bekleyen),
 * yoksa elinde öğeyle yer bekleyenler aday olur. Adaylar arasından rastgele
 * seçilir (hep aynı iş parçacığı kurban olup aç kalmasın diye).
 */
static int pick_victim(const Snapshot *s, const int *dead, unsigned int *seed, const char **why)
{
    int cand[MAX_THREADS];
    int k = 0;
    char tmp[64];

    for (int t = 0; t < g_cfg.nthr; t++) {
        if (dead[t] && s->st[t] == ST_WAIT_LOCK && held_locks(s, t, tmp, sizeof(tmp)))
            cand[k++] = t;
    }
    if (k > 0) {
        *why = "tuttuğu kilitleri bırakacak, öğeyi kaynak tampona geri koyacak";
        return cand[rand_range(seed, 0, k - 1)];
    }

    for (int t = 0; t < g_cfg.nthr; t++) {
        if (dead[t] && s->st[t] == ST_WAIT_SPACE)
            cand[k++] = t;
    }
    if (k > 0) {
        *why = "elindeki öğeyi atarak döngüyü kıracak";
        return cand[rand_range(seed, 0, k - 1)];
    }
    return -1;
}

static void request_recovery(const Snapshot *s, const int *dead, unsigned int *seed)
{
    const char *why = "";
    int v = pick_victim(s, dead, seed, &why);
    if (v < 0) {
        log_msg(LOG_WARN, "IZLEYICI",
                "  KURTARMA YAPILAMIYOR: kilit veya öğe bırakabilecek aday yok (sadece veri bekleyenler)");
        return;
    }
    atomic_store(&g_victim[v], 1);
    log_msg(LOG_WARN, "IZLEYICI", "  KURTARMA: kurban %s seçildi (%s)", g_cfg.threads[v].id, why);
}

/* ------------------------------------------------------------------ */
/*  İzleyici iş parçacığı                                              */
/* ------------------------------------------------------------------ */

void *dl_monitor_main(void *arg)
{
    (void)arg;

    static Snapshot cur;  /* büyük yapı: yığın yerine statik bellekte */
    static int dead[MAX_THREADS];
    static int prev_dead[MAX_THREADS];
    static unsigned long prev_seq[MAX_THREADS];

    int have_prev = 0;  /* önceki kontrolde kilitlenme adayı var mıydı */
    int episode = 0;    /* şu anki kilitlenme zaten raporlandı mı */
    int since = 0;      /* kurtarma isteğinden beri geçen kontrol sayısı */
    unsigned int seed = (unsigned int)time(NULL) ^ 0x5bd1e995u;

    log_msg(LOG_INFO, "IZLEYICI", "kilitlenme izleyicisi başladı (aralık %d ms, kurtarma %s)",
            g_cfg.monitor_ms, g_cfg.recover ? "açık" : "kapalı");

    while (!atomic_load(&g_stop)) {
        sleep_ms(g_cfg.monitor_ms);
        if (atomic_load(&g_stop))
            break;

        take_snapshot(&cur);
        int nd = analyze(&cur, dead);

        /* Onay: aynı küme, ve kümedeki hiçbir iş parçacığının durumu değişmemiş */
        int confirmed = 0;
        if (nd > 0 && have_prev) {
            confirmed = 1;
            for (int t = 0; t < g_cfg.nthr; t++) {
                if (dead[t] != prev_dead[t] || (dead[t] && cur.seq[t] != prev_seq[t])) {
                    confirmed = 0;
                    break;
                }
            }
        }
        memcpy(prev_dead, dead, sizeof(dead));
        memcpy(prev_seq, cur.seq, sizeof(prev_seq));
        have_prev = (nd > 0);

        if (!confirmed) {
            episode = 0;  /* önceki kilitlenme (varsa) çözüldü */
            continue;
        }

        if (!episode) {
            /* Yeni bir kilitlenme */
            episode = 1;
            since = 0;
            int id = atomic_fetch_add(&g_detected, 1) + 1;
            report_deadlock(&cur, dead, nd, id);
            if (g_cfg.recover)
                request_recovery(&cur, dead, &seed);
            else
                log_msg(LOG_WARN, "IZLEYICI", "  kurtarma kapalı (recover:0): kilitlenme sürecek");
        } else if (g_cfg.recover && ++since >= RETRY_CHECKS) {
            /* Kurban yanıt vermedi (ör. mutex'i yeniden alırken takıldı): başka kurban seç */
            since = 0;
            log_msg(LOG_WARN, "IZLEYICI", "  kilitlenme sürüyor, yeni kurban seçiliyor");
            request_recovery(&cur, dead, &seed);
        }
    }

    log_msg(LOG_INFO, "IZLEYICI", "kilitlenme izleyicisi sonlandı");
    return NULL;
}
