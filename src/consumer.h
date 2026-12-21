/*
 * consumer.h - Tüketici iş parçacığı
 *
 * Üç çalışma biçimi vardır:
 *   1) Son tüketici  (A>C1)      : A'dan alır, işlem süresi kadar bekler.
 *   2) Aktarıcı      (B>C3>A)    : B'den alır, işler, sonucu A'ya ekler.
 *      Kilitleri sırayla ve ayrı ayrı alır (önce B al-bırak, sonra A al-bırak).
 *   3) Aktarıcı, tut-ve-bekle (holdwait:1):
 *      B'nin kilidini TUTARKEN A'nın kilidini ister. İki aktarıcı kilitleri
 *      zıt sırada isterse (A>C1>B ve B>C2>A) döngüsel bekleme oluşur.
 *      Deney 3'teki yapay kilitlenme bu biçimle elde edilir.
 */
#ifndef CONSUMER_H
#define CONSUMER_H

/* pthread_create'e verilen fonksiyon; arg bir ThreadCtx göstericisidir */
void *consumer_main(void *arg);

#endif /* CONSUMER_H */
