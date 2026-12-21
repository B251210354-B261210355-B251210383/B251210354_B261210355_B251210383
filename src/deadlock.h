/*
 * deadlock.h - Kilitlenme (deadlock) tespit ve kurtarma modülü
 *
 * YÖNTEM
 * ------
 * Her iş parçacığı durumunu (çalışıyor, uyuyor, kilit bekliyor, tamponda
 * yer bekliyor, tamponda veri bekliyor) ve hangi kilitleri tuttuğunu bu
 * modüle bildirir. Böylece bir Kaynak Tahsis Tablosu (hangi kilit kimde)
 * ve bir Bekleme Tablosu (kim neyi bekliyor) tutulur.
 *
 * Ayrı bir izleyici (monitor) iş parçacığı belirli aralıklarla bu tabloların
 * anlık görüntüsünü (snapshot) alır ve şu analizi yapar:
 *
 *  1) İlerleyebilirlik analizi (sabit nokta / fixpoint):
 *     - Çalışan veya uyuyan iş parçacıkları "ilerleyebilir" kabul edilir.
 *     - Kilit bekleyen T, kilidin sahibi ilerleyebiliyorsa ilerleyebilir.
 *     - Yer bekleyen T, tampondan tüketen biri ilerleyebiliyorsa ilerleyebilir.
 *     - Veri bekleyen T, tampona üreten biri ilerleyebiliyorsa ilerleyebilir.
 *     Bu kural değişiklik kalmayana kadar tekrarlanır. Sonunda hâlâ
 *     ilerleyemeyen bloke iş parçacıkları KİLİTLENMİŞ kümeyi oluşturur.
 *
 *  2) Bekleme Grafiği (Wait-for Graph): kilitlenmiş küme üzerinde
 *     "T1 -> T2 (T1, T2'yi bekliyor)" kenarları kurulur ve DFS ile
 *     döngüsel bekleme (circular wait) aranır ve kullanıcıya gösterilir.
 *
 *  3) Kaynak çekişmesi: her kilit için sahibi ve bekleyen sayısı raporlanır.
 *
 * Yanlış alarmı önlemek için bir küme ancak ardışık iki kontrolde aynı
 * kalırsa ve içindeki hiçbir iş parçacığının durumu değişmemişse
 * kilitlenme olarak onaylanır.
 *
 * KURTARMA
 * --------
 * recover:1 ise izleyici kümeden bir "kurban" seçer:
 *   - öncelik: başka kilit tutarken kilit bekleyen (tut-ve-bekle) iş parçacığı
 *     -> elindeki öğeyi kaynak tampona geri bırakır, kilitlerini serbest bırakır
 *   - yoksa: elinde öğeyle yer bekleyen iş parçacığı -> öğeyi atar
 */
#ifndef DEADLOCK_H
#define DEADLOCK_H

/* İş parçacığı durumları */
typedef enum {
    ST_RUNNING = 0,  /* çalışıyor */
    ST_SLEEPING,     /* sleep ile bekliyor (üretim aralığı / işlem süresi) */
    ST_WAIT_LOCK,    /* bir tamponun kilidini bekliyor */
    ST_WAIT_SPACE,   /* tampon dolu, yer açılmasını bekliyor */
    ST_WAIT_DATA,    /* tampon boş, veri gelmesini bekliyor */
    ST_DONE          /* sonlandı */
} ThreadState;

/* Tabloları ilk durumuna getirir (iş parçacıkları başlamadan önce çağrılır). */
void dl_init(void);

/* İş parçacığı t'nin durumunu bildirir; b ilgili tampon (-1: yok). */
void dl_set_state(int t, ThreadState s, int b);

/* t, b tamponunun kilidini aldı / bıraktı. */
void dl_lock_acquired(int t, int b);
void dl_lock_released(int t, int b);

/* Koşul değişkeninde bekleme başlıyor (mutex geçici olarak bırakılır) / bitti. */
void dl_cond_begin(int t, ThreadState s, int b);
void dl_cond_end(int t, int b);

/* Durumu "uyuyor" olarak işaretleyip ms kadar uyur. */
void dl_sleep(int t, int ms);

/* Kurban mekanizması */
int  dl_victim_requested(int t);  /* izleyici t'yi kurban seçti mi? */
void dl_victim_done(int t);       /* t kurtarma işlemini tamamladı */
void dl_victim_cancel(int t);     /* t zaten ilerledi, istek geçersiz */

/* İzleyici iş parçacığının ana fonksiyonu */
void *dl_monitor_main(void *arg);

/* İstatistikler */
int dl_detected_count(void);   /* tespit edilen kilitlenme sayısı */
int dl_recovered_count(void);  /* başarılı kurtarma sayısı */

const char *dl_state_name(ThreadState s);

#endif /* DEADLOCK_H */
