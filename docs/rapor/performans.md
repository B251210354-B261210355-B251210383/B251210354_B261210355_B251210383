# Performans değerlendirmesi

## Zorunlu deneylerin karşılaştırılması

Altı yapılandırmayı 2217198 sürümünden derlenen aynı programla, sırayla birer kez çalıştırdık. Docker içinde Alpine Linux 3.24.1 (ARM64), GCC 15.2.0 ve 10 mantıksal işlemci kullandık. Hedef süre her deney için 60 saniyeydi. Ayrıntılı kayıt ve otomatik kurtarma açıktı. İzleyici 100 ms aralıklarla çalıştı. Ana döngü de süreyi 100 ms aralıklarla denetlediği için hedef süre küçük ölçüde aşılabilir. Tablolar kapanıştan sonraki nihai sayaçları gösterir.

| Ölçüm | Deney 1 | Deney 2 | Deney 3 | Deney 4 | Deney 5 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Çalışma süresi (s) | 60,05 | 60,07 | 60,10 | 60,09 | 60,06 |
| Sisteme giren öğe | 10.274 | 53.056 | 647 | 4.638 | 1.182 |
| Sistemden çıkan öğe | 10.274 | 53.056 | 640 | 4.638 | 1.182 |
| Tamponlarda kalan öğe | 0 | 0 | 7 | 0 | 0 |
| Toplam tüketim işlemi | 10.274 | 53.056 | 908 | 4.638 | 3.854 |
| Verim (öğe/s) | 171,09 | 883,27 | 10,65 | 77,18 | 19,68 |
| Öğe beklemesi (ms) | 5,739 | 1,266 | 366,543 | 0,061 | 0,063 |
| Dolu/boş tampon beklemesi (ms) | 259,5 | 145,0 | 12.509,7 | 39.137,9 | 46.369,3 |
| Kilit beklemesi (ms) | 15,1 | 995,7 | 44.816,6 | 1,7 | 0,6 |
| Bloke süresi (ms) | 274,6 | 1.140,8 | 57.326,3 | 39.139,6 | 46.370,0 |
| Bloke süresinin payı (%) | 0,5 | 1,9 | 95,4 | 65,1 | 77,2 |
| Kilit çekişmesi (%) | 8,36 | 67,68 | 60,47 | 6,79 | 2,10 |
| CPU kullanımı (%) | 1,2 | 11,6 | 0,8 | 1,7 | 1,4 |
| Kilitlenme sayısı | 0 | 0 | 293 | 0 | 0 |
| Kilitlenme sıklığı (olay/dk) | 0,00 | 0,00 | 292,53 | 0,00 | 0,00 |
| Kurtarma sayısı | 0 | 0 | 293 | 0 | 0 |
| Kilit isteği | 20.548 | 106.112 | 2.411 | 9.284 | 7.718 |
| İlk denemede meşgul | 1.718 | 71.817 | 1.458 | 630 | 162 |
| İptal edilen kilit isteği | 0 | 0 | 294 | 0 | 0 |

Verim, son tüketicilerin sistemden çıkardığı öğelerin sayısının ölçülen süreye bölümüdür. Öğe beklemesi, her tamamlanmış çıkarma için o tampondaki kalış süresidir. Bloke süresi, kilit ve tampon beklemelerinin iş parçacığı başına ortalamasıdır. Genel bloke oranı, toplam bloke süresinin toplam çalışan yaşam süresine oranıdır. Kilit çekişmesinde ilk denemede meşgul bulunan istekleri, iptaller dahil tüm isteklere böldük. Oranlar yuvarlamadan önce hesaplandığı için tabloda gösterilen değerler küçük yuvarlama farkları içerebilir. CPU yüzdesi tek çekirdeğe göredir. Kilitlenme sıklığı, tespit sayısının dakika cinsinden ölçülen süreye bölümüdür.

## Deney 1 ve 2 – Yükün etkisi

Deney 1’de üretilen 10.274 öğenin tamamı tüketildi. Deney 2’de verim 5,16 katına çıktı. Kilit çekişmesi %8,36 düzeyinden %67,68 düzeyine yükseldi. Tampon kapasitesi de arttığından verim farkının tamamını iş parçacığı sayısına bağlayamayız.

## Deney 3 – Ters kilit sırası

C1, A kilidini tutarken B’yi, C2 ise B kilidini tutarken A’yı ister. İlk kilitlenme 203. milisaniyede saptandı. A kilidini beş, B kilidini dört iş parçacığı bekliyordu. C1, 793 değerli öğeyi 220. milisaniyede A’ya geri koydu. Bir milisaniye sonra A kilidini bıraktı ve C5 bu öğeyi aldı.

Deney 3’te ilk denemede 2.411 isteğin 1.458 tanesi kilidi meşgul buldu. Çekişme %60,47 oldu. İptal edilen 294 istek de bu hesaba dahildir. Bunların 293 tanesi kurtarma sırasında, biri kapanışta iptal edildi. Sonuncusunda C2, 811 değerli öğeyi B’ye geri koydu. İş parçacıkları kilit beklerken ortalama 44,82 saniye geçirdi. İzleyici 293 kilitlenme bildirdi. Her birinde bir öğe kaynak tampona geri kondu. Çıkış verimi 10,65 öğe/s oldu. Kurtarma kilit sırasını değiştirmediği için aynı döngü yeniden oluşabilir. İzleyici ikinci kilitlenmeyi 406. milisaniyede saptadı.

## Deney 4 – Üretim darboğazı

Deney 4’te dört üreticinin toplam nominal hızı 80 öğe/s, on tüketicinin teorik kapasitesi 1.000 öğe/s idi. Çıkış hızı 77,18 öğe/s ile üretim sınırına yaklaştı. Tüketicilerin ortalama bloke oranı %91,2 iken üreticiler de hesaba katıldığında genel oran %65,1 oldu.

## Deney 5 – Aktarım ve çıkış

Deney 5’te 3.854 tüketim işleminin 2.672 tanesi aktarımdı. C9 ve C10 toplam 1.182 öğeyi sistemden çıkardı. Saniyede 64,17 tüketim işlemi gerçekleşirken çıkış verimi 19,68 öğe/s oldu. Aktarıcılar tek seferde bir kilit tuttu. Kilitlenme saptanmadı. C9 ve C10, A’dan öğe çıkararak tamponda yer açtı.

## Ek deney 5b – Son tüketicilerin etkisi

C9 ve C10 kaldırıldığında sistemde son tüketici kalmadı. A ve B dolduğunda on iş parçacığı da hedef tamponda yer açılmasını bekledi. Ayrıntılı kayıtlardaki 207 tespitin tamamında C1 B’de, C3 A’da yer bekliyordu.

İzleyici 60,05 saniyede 207 kilitlenme ve 207 müdahale kaydetti. Aktarıcılar sistemdeki 168 öğeyi attı. Üreticilerin tampona eklemeden attığı 39 öğe giriş sayısına dahil değildir. Üreticinin öğeyi atması tamponda yer açmadı.

Ek deneyde 1.337 tüketim işlemi gerçekleşti. Kilit çekişmesi %5,69, tek çekirdeğe göre CPU kullanımı %1,1 idi. Çıkış verimi 0,00 öğe/s, ortalama öğe beklemesi 438,350 ms, iş parçacığı başına bloke süresi 56.588,3 ms ve kilitlenme sıklığı 206,83 olay/dk oldu.

| Ölçüm | Deney 5 | Deney 5b |
| --- | ---: | ---: |
| Çalışma süresi (s) | 60,06 | 60,05 |
| Sisteme giren öğe | 1.182 | 186 |
| Sistemden çıkan öğe | 1.182 | 0 |
| Tamponlarda kalan öğe | 0 | 10 |
| Toplam tüketim işlemi | 3.854 | 1.337 |
| Verim (öğe/s) | 19,68 | 0,00 |
| Öğe beklemesi (ms) | 0,063 | 438,350 |
| Dolu/boş tampon beklemesi (ms) | 46.369,3 | 56.587,6 |
| Kilit beklemesi (ms) | 0,6 | 0,7 |
| Bloke süresi (ms) | 46.370,0 | 56.588,3 |
| Bloke süresinin payı (%) | 77,2 | 94,2 |
| Kilit çekişmesi (%) | 2,10 | 5,69 |
| CPU kullanımı (%) | 1,4 | 1,1 |
| Kilitlenme sayısı | 0 | 207 |
| Kilitlenme sıklığı (olay/dk) | 0,00 | 206,83 |
| Kurtarma sayısı | 0 | 207 |
| Kilit isteği | 7.718 | 2.901 |
| İlk denemede meşgul | 162 | 165 |
| İptal edilen kilit isteği | 0 | 0 |
| Elde kalan | 0 | 8 |
| Sistem içinde atılan | 0 | 168 |

## Kapanış denetimi

| Deney | Giren | Çıkan | Tamponda | Elde | İçeride atılan |
|---|---:|---:|---:|---:|---:|
| 1 | 10.274 | 10.274 | 0 | 0 | 0 |
| 2 | 53.056 | 53.056 | 0 | 0 | 0 |
| 3 | 647 | 640 | 7 | 0 | 0 |
| 4 | 4.638 | 4.638 | 0 | 0 | 0 |
| 5 | 1.182 | 1.182 | 0 | 0 | 0 |
| 5b | 186 | 0 | 10 | 8 | 168 |

Her satırda giriş sayısı, diğer dört sütunun toplamına eşittir. Üreticilerin tampona girmeden attığı öğeler bu dengeye katılmaz.

Deney 2’de en yüksek çekişmeye rağmen kilitlenme olmadı. Deney 3’te daha düşük çekişmede ters kilit sırası ilerlemeyi durdurdu. Aktarımda ilk kilidi bırakmak ve öğelere bir çıkış yolu sağlamak iki ayrı önlemdir. Bulgular her yapılandırmanın tek çalıştırmasına dayanır.
