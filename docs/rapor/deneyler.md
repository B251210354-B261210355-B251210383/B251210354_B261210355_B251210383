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

**Ek deney 5b.** Deney 5’teki iki son tüketiciyi kaldırıp aynı aktarım yollarını koruduk. Böylece sistemden çıkamayan öğelerin tampon doluluğu ve ilerleme üzerindeki etkisini inceledik.

### Ölçüm yöntemi ve sonuçlar

Altı yapılandırmayı 2217198 sürümünden derlenen aynı programla, sırayla birer kez çalıştırdık. Docker içinde Alpine Linux 3.24.1 (ARM64), GCC 15.2.0 ve 10 mantıksal işlemci kullandık. Hedef süre her deney için 60 saniyeydi. Ayrıntılı kayıt ve otomatik kurtarma açıktı. İzleyici 100 ms aralıklarla çalıştı. Ana döngü de süreyi 100 ms aralıklarla denetlediği için hedef süre küçük ölçüde aşılabilir. Tablolar kapanıştan sonraki nihai sayaçları gösterir.

| Ölçüm | Deney 1 | Deney 2 | Deney 4 |
| --- | ---: | ---: | ---: |
| Çalışma süresi (s) | 60,05 | 60,07 | 60,09 |
| Sisteme giren öğe | 10.274 | 53.056 | 4.638 |
| Sistemden çıkan öğe | 10.274 | 53.056 | 4.638 |
| Tamponlarda kalan öğe | 0 | 0 | 0 |
| Toplam tüketim işlemi | 10.274 | 53.056 | 4.638 |
| Verim (öğe/s) | 171,09 | 883,27 | 77,18 |
| Öğe beklemesi (ms) | 5,739 | 1,266 | 0,061 |
| Dolu/boş tampon beklemesi (ms) | 259,5 | 145,0 | 39.137,9 |
| Kilit beklemesi (ms) | 15,1 | 995,7 | 1,7 |
| Bloke süresi (ms) | 274,6 | 1.140,8 | 39.139,6 |
| Bloke süresinin payı (%) | 0,5 | 1,9 | 65,1 |
| Kilit çekişmesi (%) | 8,36 | 67,68 | 6,79 |
| CPU kullanımı (%) | 1,2 | 11,6 | 1,7 |
| Kilitlenme sayısı | 0 | 0 | 0 |
| Kilitlenme sıklığı (olay/dk) | 0,00 | 0,00 | 0,00 |
| Kurtarma sayısı | 0 | 0 | 0 |
| Kilit isteği | 20.548 | 106.112 | 9.284 |
| İlk denemede meşgul | 1.718 | 71.817 | 630 |
| İptal edilen kilit isteği | 0 | 0 | 0 |

Verim, son tüketicilerin sistemden çıkardığı öğelerin sayısının ölçülen süreye bölümüdür. Öğe beklemesi, her tamamlanmış çıkarma için o tampondaki kalış süresidir. Bloke süresi, kilit ve tampon beklemelerinin iş parçacığı başına ortalamasıdır. Genel bloke oranı, toplam bloke süresinin toplam çalışan yaşam süresine oranıdır. Kilit çekişmesinde ilk denemede meşgul bulunan istekleri, iptaller dahil tüm isteklere böldük. Oranlar yuvarlamadan önce hesaplandığı için tabloda gösterilen değerler küçük yuvarlama farkları içerebilir.

### Gözlemler

Deney 1’de üretilen 10.274 öğenin tamamı tüketildi. Deney 2’de verim 5,16 katına çıktı. Kilit çekişmesi %8,36 düzeyinden %67,68 düzeyine yükseldi. Tampon kapasitesi de arttığından verim farkının tamamını iş parçacığı sayısına bağlayamayız.

Deney 4’te dört üreticinin toplam nominal hızı 80 öğe/s, on tüketicinin teorik kapasitesi 1.000 öğe/s idi. Çıkış hızı 77,18 öğe/s ile üretim sınırına yaklaştı. Tüketicilerin ortalama bloke oranı %91,2 iken üreticiler de hesaba katıldığında genel oran %65,1 oldu.

Bu üç deneyin olay kayıtlarında her çıkarılan öğeyi o anda sıranın başında bulunan değerle karşılaştırdık. Tampon kapasitesi aşılmadı. Üretilen öğe sayısı, tüketilen ve tamponda kalan öğelerin toplamına eşitti.
