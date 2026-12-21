## Deneyler

Beş deneyde üretici ve tüketici sayılarının, işlem sürelerinin ve tamponlar arası bağlantıların sistemin çalışmasına etkisi incelenir. Her deney için hedef süre 60 saniyedir. Tablodaki süreler her bir iş parçacığı için ayrı ayrı geçerlidir. İzleyici, iş parçacığı sayılarına dahil değildir.

| Deney | Üretici sayısı | Üretim aralığı | Tüketici sayısı | İşlem süresi | Tampon kapasitesi |
|---|---:|---:|---:|---:|---|
| 1. Düşük yük | 2 | 10 ms | 2 | 10 ms | A = 6 |
| 2. Yüksek yük | 10 | 10 ms | 10 | 10 ms | A = 20 |
| 3. Kilitlenme | 4 | 10 ms | 5 | 10 ms | A = 5, B = 5 |
| 4. Darboğaz | 4 | 50 ms | 10 | 10 ms | A = 5 |
| 5. Döngüsel bağımlılık | 2 | 100 ms | 10 | 10 ms | A = 5, B = 5 |

### Deneylerin amacı ve düzeni

**1. Düşük yük.** İki üretici A tamponuna veri ekler, iki tüketici verileri aynı tampondan alır. Üretim ve tüketim hızlarının dengeli olduğu bu düzen, yüksek yük deneyine karşılaştırma noktası sağlar.

**2. Yüksek yük.** Üretici ve tüketici sayıları beş katına çıkar. Yirmi iş parçacığı aynı tamponu paylaşır. Amaç, daha çok iş parçacığı aynı kilidi istediğinde verimin ve kilit çekişmesinin nasıl değiştiğini ölçmektir. Tampon kapasitesi de arttığı için farkın tamamı iş parçacığı sayısına bağlanamaz.

**3. Kilitlenme.** İkişer üretici A ve B tamponlarını besler. C1, A kilidini tutarken B kilidini ister. C2 ise B kilidini tutarken A kilidini ister. Diğer üç tüketiciden ikisi A’dan, biri B’den veri alır. Bu düzen, izleyicinin karşılıklı beklemeyi tespit edip kilitlerden birini serbest bıraktırmasını sınar.

**4. Darboğaz.** Dört üreticinin toplam nominal üretim hızı saniyede 80 öğedir. On tüketici ise yeterli veri bulunduğunda teorik olarak saniyede 1.000 öğe işleyebilir. Bu farkın tüketicilerin boş tampon önünde geçirdiği süreye etkisi ölçülür.

**5. Döngüsel bağımlılık.** İki üretici A’yı besler. İki tüketici A’dan B’ye, altı tüketici B’den A’ya veri aktarır. İki tüketici de öğeleri A’dan alıp sistemden çıkarır. Aktarıcılar ikinci kilidi istemeden önce ilk kilidi bırakır. Böylece döngüsel veri akışı ile üçüncü deneydeki döngüsel kilit beklemesi karşılaştırılabilir.

### Ölçüm yöntemi ve sonuçlar

Deney 1, 2 ve 4, Docker üzerinde Alpine Linux 3.24.1 (ARM64) ve GCC 15.2.0 ile aynı program sürümünde (0716be8) birer kez, sırayla çalıştırıldı. Ayrıntılı olay kaydı açıktı. Ana iş parçacığı süreyi 100 ms aralıklarla kontrol ettiğinden gerçek süre hedefi az miktarda aştı. Verim, sistemden çıkan öğe sayısının ölçülen süreye bölünmesiyle hesaplandı.

| Ölçüm | Deney 1 | Deney 2 | Deney 4 |
|---|---:|---:|---:|
| Süre (s) | 60,09 | 60,01 | 60,05 |
| Üretilen öğe | 10217 | 52905 | 4653 |
| Tüketilen öğe | 10217 | 52898 | 4653 |
| Tamponda kalan öğe | 0 | 7 | 0 |
| Verim (öğe/s) | 170,04 | 881,41 | 77,49 |
| Ortalama öğe beklemesi (ms) | 1,856 | 3,164 | 0,085 |
| Ortalama bloke süresi (ms) | 503,1 | 1759,6 | 39081,2 |
| Dolu veya boş tampon beklemesi (ms) | 466,7 | 72,0 | 39077,9 |
| Kilit beklemesi (ms) | 36,4 | 1687,7 | 3,3 |
| Bloke süresinin payı (%) | 0,8 | 2,9 | 65,1 |
| Kilit çekişmesi (%) | 17,97 | 72,17 | 9,11 |
| CPU kullanımı, tek çekirdek (%) | 1,5 | 13,1 | 1,5 |
| Kilitlenme sayısı | 0 | 0 | 0 |
| Kilitlenme sıklığı (olay/dk) | 0,00 | 0,00 | 0,00 |

Öğe beklemesi, bir öğenin tamponda kaldığı süredir. Bloke süresi ise her iş parçacığının deney boyunca tampon ve kilit için beklediği toplam sürenin tüm iş parçacıkları üzerinden ortalamasıdır. Yuvarlama nedeniyle bileşenlerin toplamı küçük farklar gösterebilir.

### Gözlemler

**Düşük yük.** Üretilen 10.217 öğenin tamamı tüketildi. A tamponunda aynı anda en fazla dört öğe bulundu. Üreticiler dolu tampon nedeniyle beklemedi.

**Yüksek yük.** Verim düşük yüktekinin 5,18 katına çıktı. Aynı kilidi paylaşan iş parçacığı sayısı 4’ten 20’ye çıkınca kilidi ilk denemede meşgul bulan isteklerin oranı %17,97’den %72,17’ye yükseldi. Üretilen 52.905 öğenin 52.898’i tüketildi. Kalan 7 öğe deney sonunda A tamponundaydı.

**Darboğaz.** Saniyede 77,49 öğe tüketildi. Bu değer, üreticilerin nominal 80 öğe/s hızına yakındır. Yalnızca tüketiciler ele alındığında ortalama bloke oranı %91,1’e ulaştı. Öğeler tamponda ortalama 0,085 ms kaldı. Üreticiler yeni öğeleri yeterince hızlı sağlayamadığı için tüketiciler çoğu zaman boş tamponu bekledi.

Üç çalıştırmada da kilitlenme tespit edilmedi. Olay kayıtlarında öğelerin giriş sırasına göre tüketildiği ve tampon kapasitesinin aşılmadığı doğrulandı.
