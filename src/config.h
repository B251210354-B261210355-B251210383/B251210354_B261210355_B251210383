/*
 * config.h - Yapılandırma dosyası ayrıştırıcısı (configuration parser)
 *
 * Desteklenen satır biçimleri (ödevdeki örnekle birebir uyumlu):
 *
 *   A[22]        -> A isimli, 22 kapasiteli paylaşılan tampon
 *   t:20         -> çalışma süresi (saniye)
 *   P1>A         -> P1 üreticisi A tamponuna üretir
 *   A>C1         -> C1 tüketicisi A tamponundan tüketir
 *   B>C3>A       -> C3, B'den tüketir, işler ve A'ya üretir (aktarıcı tüketici)
 *   P1:2         -> P1 her 2 ms'de bir üretir
 *   C1:2         -> C1 her tüketimden sonra 2 ms işlem süresi harcar
 *   // ...       -> açıklama satırı (# da kabul edilir)
 *
 * Projeye özgü ek (opsiyonel) anahtarlar:
 *
 *   holdwait:1   -> aktarıcı tüketiciler kaynak tamponun kilidini TUTARKEN
 *                   hedef tamponun kilidini ister ("tut ve bekle").
 *                   Deney 3'teki yapay kilitlenme bu şekilde oluşturulur.
 *   recover:0/1  -> kilitlenme tespit edildiğinde kurtarma yapılsın mı (vars. 1)
 *   monitor:100  -> kilitlenme izleyicisinin kontrol aralığı (ms, vars. 100)
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdio.h>

#define MAX_BUFFERS 26   /* en fazla tampon sayısı */
#define MAX_THREADS 128  /* en fazla iş parçacığı sayısı */
#define MAX_NAME    16   /* tampon / iş parçacığı adı uzunluğu */

/* Tampon tanımı */
typedef struct {
    char name[MAX_NAME];
    int capacity;
} BufferConf;

/* İş parçacığı türü */
typedef enum {
    TH_PRODUCER,  /* P ile başlayan kimlikler */
    TH_CONSUMER   /* C ile başlayan kimlikler */
} ThreadKind;

/* İş parçacığı tanımı */
typedef struct {
    char id[MAX_NAME];  /* P1, C3 ... */
    ThreadKind kind;
    int in_buf;         /* tükettiği tamponun indisi (-1: yok) */
    int out_buf;        /* ürettiği tamponun indisi  (-1: yok) */
    int period_ms;      /* üretim aralığı / tüketim (işlem) süresi */
} ThreadConf;

/* Tüm yapılandırma */
typedef struct {
    BufferConf buffers[MAX_BUFFERS];
    int nbuf;
    ThreadConf threads[MAX_THREADS];
    int nthr;
    int duration_s;   /* t: çalışma süresi */
    int holdwait;     /* tut-ve-bekle modu (yapay kilitlenme) */
    int recover;      /* kilitlenme kurtarma açık mı */
    int monitor_ms;   /* izleyici kontrol aralığı */
    char path[256];   /* dosya yolu (rapor için) */
} Config;

/*
 * Dosyayı okur ve cfg yapısını doldurur. Hatalı satırlar satır numarasıyla
 * stderr'e yazılır. Başarılıysa 0, hata varsa -1 döner.
 */
int config_load(const char *path, Config *cfg);

/* İsmi verilen tamponun indisini döndürür, yoksa -1. */
int config_find_buffer(const Config *cfg, const char *name);

/* Yapılandırmanın okunabilir özetini yazar. */
void config_print(FILE *out, const Config *cfg);

#endif /* CONFIG_H */
