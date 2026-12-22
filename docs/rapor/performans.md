# Performans değerlendirmesi

## Ölçüm sonuçlarının karşılaştırılması

Aşağıdaki tabloda beş deneyin sistem metrikleri karşılaştırılmıştır. Ortalama bloke süresi iş parçacığı başınadır. CPU kullanımı tek çekirdeğe göre verilmiştir.

| Metrik | Deney 1 | Deney 2 | Deney 3 | Deney 4 | Deney 5 |
|---|---:|---:|---:|---:|---:|
| Verim (sistemden çıkan öğe/s) | 170,62 | 879,19 | 10,26 | 77,10 | 19,89 |
| Ortalama öğe beklemesi (ms) | 31,968 | 0,687 | 374,481 | 0,106 | 0,394 |
| Ortalama bloke süresi (ms/iş parçacığı) | 509,3 | 2166,7 | 57488,1 | 39070,6 | 45300,6 |
| Kaynak çekişmesi (%) | 14,49 | 70,67 | 71,87 | 7,48 | 1,18 |
| CPU kullanımı (%) | 1,7 | 14,7 | 3,8 | 1,8 | 4,3 |
| Kilitlenme sayısı | 0 | 0 | 297 | 0 | 0 |
| Kilitlenme sıklığı (olay/dakika) | 0,00 | 0,00 | 296,83 | 0,00 | 0,00 |

Deney 1, 2 ve 4’ün sonuçları mevcut deney çıktılarından; Deney 3 ve 5’in sonuçları bu çalıştırmalarda oluşan çıktılardan alınmıştır. Çalıştırmalar farklı sistemlerde yapılmış olabileceğinden, özellikle CPU ve mutlak hız değerleri donanıma ve işletim ortamına bağlıdır. Karşılaştırmada yapılandırmalar ve gözlenen eğilimler dikkate alınmalıdır.

## Deney 3: Kilitlenme ve kurtarma

Deney 3’te C1, A tamponunun kilidini tutarken B tamponunun kilidini ister. C2 ise B kilidini tutarken A kilidini ister. Böylece C1, C2’nin tuttuğu B kilidini; C2 de C1’in tuttuğu A kilidini bekler. Bu karşılıklı bekleme döngüsü sistemi kilitler.

İzleyici bu döngüyü çalışma boyunca 297 kez tespit etti ve 297 kurtarma gerçekleştirdi. Kurtarma sırasında seçilen aktarıcı elindeki öğeyi kaynak tampona geri koyup kilidini bıraktı. Buna rağmen aynı kilitlenme düzeni yeniden oluştu. Verim 10,26 öğe/s düzeyinde kaldı; ortalama bloke süresi 57.488,1 ms, kaynak çekişmesi %71,87 oldu. Kurtarma ilerlemeyi yeniden başlatsa da kilitlenmelerin sık tekrarlanması verimi düşürdü. Öğe dengesi tutarlıydı; kayıp veya atılan öğe olmadı.

## Deney 5: Kilitlenme oluşmaması

Deney 5’te aktarıcı tüketiciler bir tamponu boşalttıktan sonra diğer tampona erişir; ilk tamponun kilidini tutarken ikinci tamponun kilidini beklemezler. Bu nedenle Deney 3’teki kilit döngüsünü oluşturacak kilit sırası yoktur.

Ayrıca C9 ve C10, A tamponundan öğeleri sistem dışına tüketir. Böylece döngüdeki öğeler sistemden çıkabilir ve tamponlarda sürekli birikmez. Deney boyunca kilitlenme tespit edilmedi. Sistemden çıkan öğe verimi 19,89 öğe/s, kaynak çekişmesi %1,18 oldu. Toplam tüketim işlemi sayısı 5.312 olsa da bunun çoğu A ve B arasında yapılan aktarımlardır; sistemden çıkan öğe sayısı 1.195’tir.

## Deney 5b: Tamponların dolması ve kurtarma

Ek Deney 5b’de C9 ve C10 yoktur; yani A tamponundan öğeleri sistem dışına çıkaran tüketici bulunmaz. Öğeler A ve B arasında dolaşmaya devam eder. Tamponlar dolunca üreticiler veya aktarıcılar dolu hedef tamponda yer beklerken, diğer iş parçacıkları boş kaynak tamponunda veri bekleyebilir. Sistem öğeleri dışarı çıkaramadığı için bu bekleme düzeni kalıcı hâle gelir.

Deney 5b’de izleyici 210 kilitlenme tespit etti ve 210 kurtarma yaptı. Kurtarma sırasında öğeler atıldığı için bazı beklemeler çözüldü; ancak sistemden çıkan öğe verimi 0 oldu. Üretilen 185 öğenin 167’si atıldı, 10’u tamponlarda kaldı ve 8’i iş parçacıklarının elindeydi. Öğe dengesi tutarlıydı. Bu sonuç, mutex kilidi döngüsü bulunmadan da dolu ve boş tampon beklemelerinin sistemi ilerleyemez duruma getirebildiğini gösterir.

## Genel değerlendirme

Deney 2’de iş parçacığı sayısının artması verimi yükseltti, ancak ortak kilit üzerindeki çekişmeyi de artırdı. Deney 4’te tüketiciler üretim hızından daha hızlı çalışabildiği için çoğunlukla boş tamponda bekledi. Deney 3’te zıt sırada kilit isteyen aktarıcılar sık kilitlenmeye neden oldu. Deney 5’te sistemden öğe çıkaran tüketiciler ve kilitleri sırayla kullanma biçimi kilitlenmeyi önledi. Deney 5b’de dışarı tüketim olmayınca tamponlar doldu ve izleyicinin öğe atarak kurtarma yapması gerekti.
