# Üretici–Tüketici Sistemi ve Kilitlenme Tespiti

Sakarya Üniversitesi, Bilgisayar Mühendisliği, 2026–2027 Güz, İşletim Sistemleri Dönem Projesi

[Teknik rapor (PDF)](docs/REPORT.pdf) · [Deneyler](docs/rapor/deneyler.md) · [Performans değerlendirmesi](docs/rapor/performans.md)

**Grup:** B251210354_B261210355_B251210383
**Üyeler:**
- Kerem OKAN (B251210354)
- Nazlıcan AYDEMİR (B261210355)
- Yusuf Talha KARAYİĞİT (B251210383)

Proje C ve POSIX thread (pthread) ile yazıldı. Üretici ve tüketici iş parçacıkları paylaşılan sınırlı tamponlar üzerinden eşzamanlı çalışır. Ayrı bir izleyici iş parçacığı kilitlenmeleri tespit eder, kullanıcıya gösterir ve kurtarma yapar.

## Derleme

Linux veya WSL üzerinde `gcc` ve `make` gerekir. Deney betiği Bash kullanır.

```bash
make            # bin/uretici_tuketici oluşturur
make clean      # derleme çıktılarını siler
```

## Çalıştırma

```bash
./bin/uretici_tuketici <yapilandirma_dosyasi> [seçenekler]
```

| Seçenek | Açıklama |
|---|---|
| `-v` | Üretim ve tüketim olaylarını konsola yazar |
| `-vv` | Kilit alma ve bırakma olaylarını da konsola yazar (çok ayrıntılı) |
| `-l dosya` | Tüm olayları, kilit olayları dahil, log dosyasına yazar |
| `-c dosya` | Özet metrikleri CSV dosyasına ekler |
| `-t sn` | Yapılandırmadaki çalışma süresinin yerine bu süreyi kullanır |

Örnekler:

```bash
make run                                              # ödevdeki örnek yapılandırma
./bin/uretici_tuketici configs/ornek.txt -t 5 -vv     # 5 sn, tüm kilit olaylarıyla
mkdir -p logs
./bin/uretici_tuketici configs/deney3.txt -l logs/d3.log
make deney3                                           # Deney 3 (60 sn), çıktılar docs/ciktilar/
make deneyler                                         # 5 deneyin hepsi (~5 dk)
./scripts/deneyleri_calistir.sh 1 2 4                 # seçilen deneyler
# Ek deney 5b, ayrıntılı kayıtla
mkdir -p logs docs/ciktilar
./bin/uretici_tuketici configs/deney5b_ek.txt -l logs/deney5b.log -c docs/ciktilar/deney5b.csv | tee docs/ciktilar/deney5b.txt
```

Ctrl+C ile program erken sonlandırılabilir; o durumda da performans raporu yazılır.

## Yapılandırma dosyası

Biçim, ödev metnindeki örnekle aynıdır:

```
A[22]      // A tamponu, kapasite 22
B[12]      // B tamponu, kapasite 12
t:20       // çalışma süresi (saniye)
P1>A       // P1 üreticisi A'ya üretir
A>C1       // C1 tüketicisi A'dan tüketir
B>C3>A     // C3, B'den tüketir, işler ve A'ya üretir (aktarıcı tüketici)
P1:2       // P1 her 2 ms'de bir üretir
C1:2       // C1 her tüketimden sonra 2 ms işlem süresi harcar
```

Açıklamalar `//` veya `#` ile yazılır. Boşluklar önemsizdir. Hatalı satırlar satır numarasıyla bildirilir ve program başlamaz.

Projeye özgü isteğe bağlı anahtarlar:

| Anahtar | Varsayılan | Açıklama |
|---|---|---|
| `holdwait:1` | 0 | Aktarıcı tüketiciler giriş tamponunun kilidini tutarken çıkış tamponunun kilidini ister. Deney 3'teki yapay kilitlenme bununla oluşturulur. |
| `recover:0` | 1 | Kilitlenme tespit edilince kurtarma yapılmaz (kilitlenme süre sonuna kadar kalır). |
| `monitor:50` | 100 | Kilitlenme izleyicisinin kontrol aralığı (ms). |

## Tasarım özeti

| Modül | Görev |
|---|---|
| `src/main.c` | Argümanlar, iş parçacıklarının başlatılması, süre kontrolü, sonlandırma |
| `src/config.c` | Yapılandırma ayrıştırıcısı ve doğrulama |
| `src/buffer.c` | Dairesel sınırlı tampon; ekleme, çıkarma, dolu/boş kontrolü; mutex ve koşul değişkenleri |
| `src/producer.c` | Üretici iş parçacığı |
| `src/consumer.c` | Tüketici iş parçacığı: son tüketici, aktarıcı, tut-ve-bekle aktarıcı |
| `src/deadlock.c` | Kaynak tahsis ve bekleme tabloları, izleyici iş parçacığı, tespit ve kurtarma |
| `src/stats.c` | Performans metrikleri, rapor ve CSV çıktısı |
| `src/logger.c` | İş parçacığı güvenli loglama |
| `src/common/utils.c` | Zaman, milisaniyelik uyku, metin yardımcıları |

**Senkronizasyon.** Her tamponda bir `pthread_mutex_t` (karşılıklı dışlama) ile iki koşul değişkeni (`not_full`, `not_empty`) vardır. Tampon içeriğine yalnızca kilidi tutan iş parçacığı erişir. Beklemeler zaman aşımlıdır (`pthread_mutex_timedlock`, `pthread_cond_timedwait`). Böylece süre dolunca bütün iş parçacıkları temiz biçimde sonlanır ve izleyici, kurban seçtiği iş parçacığına ulaşabilir.

**Zamanlama.** C'deki `sleep()` saniye cinsinden çalıştığı için milisaniyelik aralıklar `nanosleep()` ile uygulanmıştır.

**Kilitlenme tespiti.** İş parçacıkları durumlarını (çalışıyor, uyuyor, kilit/yer/veri bekliyor) ve tuttukları kilitleri izleyiciye bildirir. İzleyici her 100 ms'de bir anlık görüntü alır ve şu adımları uygular:
1. İlerleyebilirlik analizi (sabit nokta): hiçbir zaman ilerleyemeyecek bloke iş parçacıklarının kümesi bulunur.
2. Bu küme üzerinde Bekleme Grafiği (wait-for graph) kurulur ve DFS ile döngüsel bekleme aranır.
3. Her kilidin sahibi ve bekleyen sayısı (kaynak çekişmesi) raporlanır.

Yanlış alarmı önlemek için bir kilitlenme, ancak art arda iki kontrolde değişmeden kalırsa onaylanır.

**Kurtarma.** Kurban önce "kilit tutarken kilit bekleyen" iş parçacıkları arasından seçilir. Kurban elindeki öğeyi kaynak tampona geri koyar (rollback), kilidini bırakır ve rastgele bir süre geri çekilir. Böyle bir aday yoksa, elinde öğeyle yer bekleyen bir iş parçacığı öğeyi atar.

## Olay kayıtları

[Gerçek olay kayıtlarından kesitler](docs/ciktilar/olay_ornekleri.txt) ilk üç veri işlemini ve Deney 3’teki ilk kilitlenme ile kapanışı gösterir. Betik çalışırken ayrıntılı kayıtlar `logs/` dizinine yazılır. Terminal çıktısında durum özetleri ve uyarılar bulunur.

Seviyeler: `KILIT` (kilit olayları), `OLAY` (üretim, tüketim, bekleme), `BILGI` (durum), `UYARI` (kilitlenme ve kurtarma).

## Deneyler

| Dosya | Deney |
|---|---|
| `configs/deney1.txt` | Düşük yük: 2 üretici, 2 tüketici (10 ms), A[6] |
| `configs/deney2.txt` | Yüksek yük: 10 üretici, 10 tüketici (10 ms), A[20] |
| `configs/deney3.txt` | Kilitlenme: 4 üretici, 5 tüketici, A[5] B[5], kilitler zıt sırada |
| `configs/deney4.txt` | Darboğaz: 4 üretici (50 ms), 10 tüketici (10 ms), A[5] |
| `configs/deney5.txt` | Döngüsel bağımlılık: 2 üretici (100 ms), 10 tüketici, A[5] B[5] |
| `configs/deney5b_ek.txt` | Ek: Deney 5'in, öğeleri sistemden çıkaran tüketiciler olmadan hali |

Altı yapılandırmayı 2217198 sürümünden derlenen aynı programla, sırayla birer kez çalıştırdık. Docker içinde Alpine Linux 3.24.1 (ARM64), GCC 15.2.0 ve 10 mantıksal işlemci kullandık. Hedef süre her deney için 60 saniyeydi. Ayrıntılı kayıt ve otomatik kurtarma açıktı. İzleyici 100 ms aralıklarla çalıştı. Ana döngü de süreyi 100 ms aralıklarla denetlediği için hedef süre küçük ölçüde aşılabilir. Tablolar kapanıştan sonraki nihai sayaçları gösterir.

Terminal çıktıları ve 21 sütunlu CSV dosyaları [docs/ciktilar](docs/ciktilar/) altındadır. Deney betiği seçilen deneylerin TXT, CSV ve ayrıntılı kayıt dosyalarını yeniden oluşturur. Ek deney örneğinde `-c` mevcut CSV dosyasına satır ekler. Karşılaştırma için son satırı kullanın. İş parçacıklarının sırası değişebileceğinden sonraki çalıştırmalarda ölçümler farklı olabilir.

Ölçülen metrikler: verim, ortalama öğe bekleme süresi, iş parçacığı bloke süreleri (kilit beklemesi ve dolu/boş beklemesi ayrı), kaynak çekişmesi, CPU kullanımı, kilitlenme sayısı ve sıklığı.

## Dizin yapısı

```
├── Makefile
├── README.md
├── configs/            yapılandırma dosyaları
├── scripts/            deney çalıştırma betiği
├── src/                kaynak kodlar (.c, .h)
│   └── common/         yardımcı fonksiyonlar
└── docs/
    ├── REPORT.pdf      teknik rapor
    ├── rapor/          deney ve performans bölümleri
    └── ciktilar/       deneylerin terminal çıktıları ve CSV'ler
```
