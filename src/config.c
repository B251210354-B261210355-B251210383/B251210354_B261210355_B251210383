/*
 * config.c - Yapılandırma dosyası ayrıştırıcısının gerçekleştirimi
 *
 * Ayrıştırma iki aşamada yapılır:
 *   1) Satırlar tek tek okunur; bağlantılardaki tampon isimleri önce metin
 *      olarak saklanır (tampon tanımı dosyada bağlantıdan sonra da gelebilir).
 *   2) Dosya bittikten sonra isimler tampon indislerine çevrilir ve tüm
 *      yapılandırma tutarlılık açısından doğrulanır.
 */
#include "config.h"
#include "utils.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* 1. aşamada iş parçacıklarının giriş/çıkış tampon isimleri burada tutulur */
static char g_in_names[MAX_THREADS][MAX_NAME];
static char g_out_names[MAX_THREADS][MAX_NAME];

/* "P12" veya "C3" biçiminde bir iş parçacığı kimliği mi? */
static int is_thread_id(const char *s)
{
    if ((s[0] != 'P' && s[0] != 'C') || s[1] == '\0')
        return 0;
    for (int i = 1; s[i]; i++) {
        if (!isdigit((unsigned char)s[i]))
            return 0;
    }
    return 1;
}

/* Geçerli bir tampon adı mı? (harfle başlar, harf/rakam/_ içerir, kimlik değildir) */
static int is_buffer_name(const char *s)
{
    size_t len = strlen(s);
    if (len == 0 || len >= MAX_NAME || !isalpha((unsigned char)s[0]))
        return 0;
    for (size_t i = 0; i < len; i++) {
        if (!isalnum((unsigned char)s[i]) && s[i] != '_')
            return 0;
    }
    return !is_thread_id(s);
}

/* Pozitif tamsayı ayrıştırır. Başarılıysa 0 döner. */
static int parse_int(const char *s, int *out)
{
    char *end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || errno != 0 || v < 0 || v > INT_MAX)
        return -1;
    *out = (int)v;
    return 0;
}

int config_find_buffer(const Config *cfg, const char *name)
{
    for (int i = 0; i < cfg->nbuf; i++) {
        if (strcmp(cfg->buffers[i].name, name) == 0)
            return i;
    }
    return -1;
}

/* Kimliği verilen iş parçacığını bulur; yoksa yeni kayıt açar. Hata: -1 */
static int find_or_add_thread(Config *cfg, const char *id, int line)
{
    for (int i = 0; i < cfg->nthr; i++) {
        if (strcmp(cfg->threads[i].id, id) == 0)
            return i;
    }
    if (cfg->nthr >= MAX_THREADS) {
        fprintf(stderr, "HATA (satır %d): en fazla %d iş parçacığı tanımlanabilir\n",
                line, MAX_THREADS);
        return -1;
    }

    int idx = cfg->nthr++;
    ThreadConf *t = &cfg->threads[idx];
    snprintf(t->id, sizeof(t->id), "%s", id);
    t->kind = (id[0] == 'P') ? TH_PRODUCER : TH_CONSUMER;
    t->in_buf = -1;
    t->out_buf = -1;
    t->period_ms = -1;  /* henüz zamanlama verilmedi */
    g_in_names[idx][0] = '\0';
    g_out_names[idx][0] = '\0';
    return idx;
}

/* "A[22]" biçimindeki tampon tanımını işler */
static int parse_buffer_line(Config *cfg, char *line, int ln)
{
    char *lb = strchr(line, '[');
    char *rb = strchr(line, ']');
    if (rb == NULL || rb < lb || rb[1] != '\0') {
        fprintf(stderr, "HATA (satır %d): tampon tanımı 'A[10]' biçiminde olmalı\n", ln);
        return -1;
    }
    *lb = '\0';
    *rb = '\0';

    const char *name = line;
    int cap;
    if (!is_buffer_name(name)) {
        fprintf(stderr, "HATA (satır %d): geçersiz tampon adı '%s'\n", ln, name);
        return -1;
    }
    if (parse_int(lb + 1, &cap) != 0 || cap <= 0) {
        fprintf(stderr, "HATA (satır %d): '%s' tamponunun boyutu pozitif tamsayı olmalı\n",
                ln, name);
        return -1;
    }

    int idx = config_find_buffer(cfg, name);
    if (idx >= 0) {
        fprintf(stderr, "UYARI (satır %d): '%s' tamponu yeniden tanımlandı, son değer kullanılıyor\n",
                ln, name);
    } else {
        if (cfg->nbuf >= MAX_BUFFERS) {
            fprintf(stderr, "HATA (satır %d): en fazla %d tampon tanımlanabilir\n", ln, MAX_BUFFERS);
            return -1;
        }
        idx = cfg->nbuf++;
        /* uzunluk is_buffer_name içinde denetlendi; %.*s derleyiciye de bunu söyler */
        snprintf(cfg->buffers[idx].name, MAX_NAME, "%.*s", MAX_NAME - 1, name);
    }
    cfg->buffers[idx].capacity = cap;
    return 0;
}

/* "P1>A", "A>C1", "B>C3>A" biçimindeki bağlantı satırlarını işler */
static int parse_link_line(Config *cfg, char *line, int ln)
{
    char *tok[4];
    int nt = 0;
    char *p = line;

    /* '>' karakterine göre parçalara ayır */
    while (nt < 4) {
        tok[nt++] = p;
        char *q = strchr(p, '>');
        if (q == NULL)
            break;
        *q = '\0';
        p = q + 1;
    }

    for (int i = 0; i < nt; i++) {
        if (tok[i][0] == '\0' || strlen(tok[i]) >= MAX_NAME) {
            fprintf(stderr, "HATA (satır %d): bağlantı satırında boş veya çok uzun parça\n", ln);
            return -1;
        }
    }

    if (nt == 2) {
        const char *a = tok[0], *b = tok[1];

        if (is_thread_id(a) && is_buffer_name(b)) {
            /* P1>A : üretici çıkışı (veya C3>A : tüketicinin ayrıca belirtilen çıkışı) */
            int t = find_or_add_thread(cfg, a, ln);
            if (t < 0)
                return -1;
            snprintf(g_out_names[t], MAX_NAME, "%s", b);
            return 0;
        }
        if (is_buffer_name(a) && is_thread_id(b)) {
            /* A>C1 : tüketici girişi */
            if (b[0] == 'P') {
                fprintf(stderr, "HATA (satır %d): üretici (%s) bir tampondan tüketemez\n", ln, b);
                return -1;
            }
            int t = find_or_add_thread(cfg, b, ln);
            if (t < 0)
                return -1;
            snprintf(g_in_names[t], MAX_NAME, "%s", a);
            return 0;
        }
    } else if (nt == 3 && p != NULL && strchr(p, '>') == NULL) {
        const char *a = tok[0], *c = tok[1], *b = tok[2];

        /* B>C3>A : aktarıcı tüketici */
        if (is_buffer_name(a) && is_thread_id(c) && c[0] == 'C' && is_buffer_name(b)) {
            int t = find_or_add_thread(cfg, c, ln);
            if (t < 0)
                return -1;
            snprintf(g_in_names[t], MAX_NAME, "%s", a);
            snprintf(g_out_names[t], MAX_NAME, "%s", b);
            return 0;
        }
    }

    fprintf(stderr, "HATA (satır %d): bağlantı anlaşılamadı (beklenen: P1>A, A>C1 veya B>C3>A)\n", ln);
    return -1;
}

/* "t:20", "P1:2", "holdwait:1" gibi anahtar:değer satırlarını işler */
static int parse_keyvalue_line(Config *cfg, char *line, int ln)
{
    char *colon = strchr(line, ':');
    *colon = '\0';
    const char *key = line;
    int v;

    if (parse_int(colon + 1, &v) != 0) {
        fprintf(stderr, "HATA (satır %d): '%s' için değer negatif olmayan tamsayı olmalı\n", ln, key);
        return -1;
    }

    if (strcmp(key, "t") == 0) {
        if (v <= 0) {
            fprintf(stderr, "HATA (satır %d): çalışma süresi (t) pozitif olmalı\n", ln);
            return -1;
        }
        cfg->duration_s = v;
    } else if (strcmp(key, "holdwait") == 0) {
        cfg->holdwait = (v != 0);
    } else if (strcmp(key, "recover") == 0) {
        cfg->recover = (v != 0);
    } else if (strcmp(key, "monitor") == 0) {
        if (v < 10) {
            fprintf(stderr, "HATA (satır %d): monitor aralığı en az 10 ms olmalı\n", ln);
            return -1;
        }
        cfg->monitor_ms = v;
    } else if (is_thread_id(key)) {
        if (v <= 0) {
            fprintf(stderr, "HATA (satır %d): %s için süre pozitif olmalı (ms)\n", ln, key);
            return -1;
        }
        int t = find_or_add_thread(cfg, key, ln);
        if (t < 0)
            return -1;
        cfg->threads[t].period_ms = v;
    } else {
        fprintf(stderr, "HATA (satır %d): bilinmeyen anahtar '%s'\n", ln, key);
        return -1;
    }
    return 0;
}

/* 2. aşama: isimleri indislere çevir ve tutarlılığı denetle. Hata sayısını döndürür. */
static int resolve_and_validate(Config *cfg)
{
    int errors = 0;

    if (cfg->nbuf == 0) {
        fprintf(stderr, "HATA: hiç tampon tanımlanmamış (örn. A[10])\n");
        errors++;
    }
    if (cfg->nthr == 0) {
        fprintf(stderr, "HATA: hiç iş parçacığı tanımlanmamış\n");
        errors++;
    } else if (cfg->nthr < 3) {
        fprintf(stderr, "HATA: en az 3 iş parçacığı tanımlanmalı (şu an %d)\n", cfg->nthr);
        errors++;
    }
    if (cfg->duration_s <= 0) {
        fprintf(stderr, "UYARI: çalışma süresi (t) verilmemiş, 20 sn kullanılıyor\n");
        cfg->duration_s = 20;
    }

    for (int i = 0; i < cfg->nthr; i++) {
        ThreadConf *t = &cfg->threads[i];

        if (g_in_names[i][0]) {
            t->in_buf = config_find_buffer(cfg, g_in_names[i]);
            if (t->in_buf < 0) {
                fprintf(stderr, "HATA: %s için tanımsız tampon '%s'\n", t->id, g_in_names[i]);
                errors++;
            }
        }
        if (g_out_names[i][0]) {
            t->out_buf = config_find_buffer(cfg, g_out_names[i]);
            if (t->out_buf < 0) {
                fprintf(stderr, "HATA: %s için tanımsız tampon '%s'\n", t->id, g_out_names[i]);
                errors++;
            }
        }

        if (t->kind == TH_PRODUCER && !g_out_names[i][0]) {
            fprintf(stderr, "HATA: üretici %s için çıkış tamponu yok (örn. %s>A)\n", t->id, t->id);
            errors++;
        }
        if (t->kind == TH_CONSUMER && !g_in_names[i][0]) {
            fprintf(stderr, "HATA: tüketici %s için giriş tamponu yok (örn. A>%s)\n", t->id, t->id);
            errors++;
        }
        if (t->in_buf >= 0 && t->in_buf == t->out_buf) {
            fprintf(stderr, "HATA: %s aynı tampondan tüketip aynı tampona üretemez\n", t->id);
            errors++;
        }
        if (t->period_ms <= 0) {
            fprintf(stderr, "UYARI: %s için zamanlama verilmemiş, 10 ms kullanılıyor\n", t->id);
            t->period_ms = 10;
        }
    }

    /* Üreticisi veya tüketicisi olmayan tamponlar sonsuz beklemeye yol açar: uyar */
    if (errors == 0) {
        for (int b = 0; b < cfg->nbuf; b++) {
            int has_prod = 0, has_cons = 0;
            for (int i = 0; i < cfg->nthr; i++) {
                if (cfg->threads[i].out_buf == b) has_prod = 1;
                if (cfg->threads[i].in_buf == b) has_cons = 1;
            }
            if (!has_prod)
                fprintf(stderr, "UYARI: %s tamponuna üreten iş parçacığı yok\n", cfg->buffers[b].name);
            if (!has_cons)
                fprintf(stderr, "UYARI: %s tamponundan tüketen iş parçacığı yok\n", cfg->buffers[b].name);
        }
    }
    return errors;
}

int config_load(const char *path, Config *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->duration_s = -1;
    cfg->holdwait = 0;
    cfg->recover = 1;
    cfg->monitor_ms = 100;
    snprintf(cfg->path, sizeof(cfg->path), "%s", path);

    FILE *f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "HATA: '%s' açılamadı: %s\n", path, strerror(errno));
        return -1;
    }

    char line[512];
    int ln = 0;
    int errors = 0;

    while (fgets(line, sizeof(line), f) != NULL) {
        ln++;

        /* Açıklamaları sil: "//" ve "#" sonrası */
        char *cm = strstr(line, "//");
        if (cm) *cm = '\0';
        cm = strchr(line, '#');
        if (cm) *cm = '\0';

        str_remove_spaces(line);
        if (line[0] == '\0')
            continue;  /* boş satır */

        int rc;
        if (strchr(line, '['))
            rc = parse_buffer_line(cfg, line, ln);
        else if (strchr(line, '>'))
            rc = parse_link_line(cfg, line, ln);
        else if (strchr(line, ':'))
            rc = parse_keyvalue_line(cfg, line, ln);
        else {
            fprintf(stderr, "HATA (satır %d): satır anlaşılamadı: '%s'\n", ln, line);
            rc = -1;
        }
        if (rc != 0)
            errors++;
    }
    fclose(f);

    errors += resolve_and_validate(cfg);
    return errors ? -1 : 0;
}

void config_print(FILE *out, const Config *cfg)
{
    fprintf(out, "=== Yapılandırma: %s ===\n", cfg->path);
    fprintf(out, "Çalışma süresi: %d sn | İzleyici aralığı: %d ms | Kurtarma: %s | Tut-ve-bekle: %s\n",
            cfg->duration_s, cfg->monitor_ms,
            cfg->recover ? "açık" : "kapalı",
            cfg->holdwait ? "AÇIK (yapay kilitlenme)" : "kapalı");

    fprintf(out, "Tamponlar:");
    for (int b = 0; b < cfg->nbuf; b++)
        fprintf(out, " %s[%d]", cfg->buffers[b].name, cfg->buffers[b].capacity);
    fprintf(out, "\nİş parçacıkları (%d):\n", cfg->nthr);

    for (int i = 0; i < cfg->nthr; i++) {
        const ThreadConf *t = &cfg->threads[i];
        const char *in = t->in_buf >= 0 ? cfg->buffers[t->in_buf].name : "";
        const char *outb = t->out_buf >= 0 ? cfg->buffers[t->out_buf].name : "";
        const char *kind;
        if (t->kind == TH_PRODUCER) kind = "üretici";
        else if (t->out_buf >= 0)   kind = "aktarıcı";
        else                        kind = "tüketici";

        fprintf(out, "  %-4s ", t->id);
        fprint_pad(out, kind, 9);
        fprintf(out, " %4s -> %-4s her %d ms\n", in, outb, t->period_ms);
    }
    fprintf(out, "\n");
}
