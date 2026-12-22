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

Deney 1, 2 ve 4, 5ae3322 sürümünde sırayla birer kez çalıştırıldı. Docker üzerinde Alpine Linux 3.24.1 (ARM64) ve GCC 15.2.0 kullanıldı. Ayrıntılı kayıt açıktı. Verim, sistemden çıkan öğe sayısının ölçülen süreye bölümüdür. Süre 100 ms aralıklarla kontrol edildiğinden 60 saniyeyi az miktarda aşabilir.

| Ölçüm | Deney 1 | Deney 2 | Deney 4 |
|---|---:|---:|---:|
| Süre (s) | 60,08 | 60,08 | 60,00 |
| Üretilen öğe | 10256 | 52822 | 4626 |
| Tüketilen öğe | 10250 | 52821 | 4626 |
| Tamponda kalan öğe | 6 | 1 | 0 |
| Verim (öğe/s) | 170,62 | 879,19 | 77,10 |
| Ortalama öğe beklemesi (ms) | 31,968 | 0,687 | 0,106 |
| Ortalama bloke süresi (ms) | 509,3 | 2166,7 | 39070,6 |
| Dolu veya boş tampon beklemesi (ms) | 474,3 | 374,5 | 39068,1 |
| Kilit beklemesi (ms) | 35,0 | 1792,2 | 2,5 |
| Bloke süresinin payı (%) | 0,8 | 3,6 | 65,1 |
| Kilit çekişmesi (%) | 14,49 | 70,67 | 7,48 |
| CPU kullanımı, tek çekirdek (%) | 1,7 | 14,7 | 1,8 |
| Kilitlenme sayısı | 0 | 0 | 0 |
| Kilitlenme sıklığı (olay/dk) | 0,00 | 0,00 | 0,00 |
| Öğe dengesi | Tutarlı | Tutarlı | Tutarlı |

Öğe beklemesi, öğenin tamponda kaldığı süredir. Bloke süresi, tampon ve kilit beklemelerinin iş parçacığı başına ortalamasıdır. Her iş parçacığının bloke oranı kendi çalışma süresine göre hesaplandı. Tablodaki genel oran, toplam bloke süresinin iş parçacıklarının toplam çalışma süresine bölünmesiyle bulundu.

### Gözlemler

**Düşük yük.** Üretilen 10.256 öğenin 10.250’si tüketildi. Kalan 6 öğe A tamponunu doldurdu. Dolu tampon nedeniyle üreticiler yer açılmasını bekledi. Öğeler tamponda ortalama 31,968 ms kaldı.

**Yüksek yük.** Verim düşük yüktekinin 5,15 katına çıktı. Kilidi paylaşan iş parçacığı sayısı 4’ten 20’ye çıkınca kilidi meşgul bulan isteklerin oranı %14,49’dan %70,67’ye yükseldi. Deney sonunda A’da 1 öğe kaldı.

**Darboğaz.** Saniyede 77,10 öğe tüketildi. Bu hız, üreticilerin saniyede 80 öğelik nominal kapasitesine yakındı. Yalnızca tüketicilerin bloke oranlarının ortalaması %91,2 idi. Tüketiciler çoğunlukla boş tamponda veri bekledi.

Üç deneyde de üretilen öğe sayısı, tüketilen ve tamponda kalan öğelerin toplamına eşitti. Atılan veya aktarımda kalan öğe olmadı. Olay kayıtlarında tüketim sırası ve kapasite sınırları doğrulandı.
