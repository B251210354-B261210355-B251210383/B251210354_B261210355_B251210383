/*
 * producer.h - Üretici iş parçacığı
 *
 * Üretici, yapılandırmada verilen aralıkla (P1:2 -> 2 ms) rastgele tamsayılar
 * üretir ve çıkış tamponuna ekler. Tampon doluysa yer açılana kadar bekler.
 */
#ifndef PRODUCER_H
#define PRODUCER_H

/* pthread_create'e verilen fonksiyon; arg bir ThreadCtx göstericisidir */
void *producer_main(void *arg);

#endif /* PRODUCER_H */
