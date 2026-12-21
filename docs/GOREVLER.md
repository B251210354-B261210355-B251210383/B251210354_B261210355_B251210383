# Ekip görevleri

Kodu ana geliştirici yazdı. Diğer iki üyenin görevi deneyleri çalıştırmak, sonuçları yüklemek ve raporun ilgili bölümlerini yazmaktır. Her üye bu işleri **kendi GitHub hesabından** commit'ler.

## Hazırlık (herkes)

Linux veya Windows'ta WSL (Ubuntu) gerekir.

```bash
sudo apt install build-essential git         # gcc ve make yoksa
git clone <REPO_ADRESI>
cd <REPO_KLASORU>
git config user.name  "Ad Soyad"
git config user.email "github-hesabindaki@eposta.com"
make
./bin/uretici_tuketici configs/ornek.txt -t 5 -v   # 5 sn'lik deneme
```

## 2. üye: Deney 1, 2 ve 4

1. Deneyleri çalıştır (yaklaşık 3 dakika sürer, bu sürede bilgisayarda ağır iş yapma):
   ```bash
   ./scripts/deneyleri_calistir.sh 1 2 4
   ```
   Çıktılar `docs/ciktilar/deney1.txt`, `deney1.csv` vb. olarak oluşur.
2. Sonuçları yükle:
   ```bash
   git pull
   git add docs/ciktilar/deney1.* docs/ciktilar/deney2.* docs/ciktilar/deney4.*
   git commit -m "Deney 1, 2 ve 4 sonuçları eklendi"
   git push
   ```
3. Raporun **"Deneyler"** bölümünü `docs/rapor/deneyler.md` dosyasına yaz:
   - her deneyin amacı ve yapılandırması (5 deneyin hepsi),
   - 1, 2 ve 4'ün sonuç tabloları (`.txt` dosyalarının sonundaki "Sistem metrikleri"nden),
   - gözlemler (ör. Deney 2'de çekişme neden arttı, Deney 4'te darboğaz nerede).
   - Rapor kaynak kodu içermemeli.
4. `git add docs/rapor/deneyler.md`, `git commit -m "Rapor: deneyler bölümü"`, `git push`

## 3. üye: Deney 3 ve 5

1. Deneyleri çalıştır (yaklaşık 2 dakika):
   ```bash
   ./scripts/deneyleri_calistir.sh 3 5
   ```
   İstersen ek deneyi de çalıştır: `./bin/uretici_tuketici configs/deney5b_ek.txt -t 60 -c docs/ciktilar/deney5b.csv | tee docs/ciktilar/deney5b.txt`
2. Sonuçları yükle:
   ```bash
   git pull
   git add docs/ciktilar/deney3.* docs/ciktilar/deney5*
   git commit -m "Deney 3 ve 5 sonuçları eklendi"
   git push
   ```
3. Raporun **"Performans değerlendirmesi"** bölümünü `docs/rapor/performans.md` dosyasına yaz:
   - 5 deneyin metriklerini karşılaştıran tablo (verim, ortalama bekleme, bloke süresi, çekişme, CPU, kilitlenme sıklığı),
   - Deney 3'teki kilitlenmenin nasıl oluştuğu ve kurtarmanın verime etkisi,
   - Deney 5'te neden kilitlenme olmadığı, 5b'de neden olduğu.
   - Rapor kaynak kodu içermemeli.
4. `README.md` dosyasındaki grup adı ve üye bilgilerini doldur.
5. `git add docs/rapor/performans.md README.md`, `git commit -m "Rapor: performans bölümü, README"`, `git push`

## Ana geliştirici

Giriş, tasarım yaklaşımı, senkronizasyon tasarımı, kilitlenme tespit yöntemi ve sonuç bölümlerini yazar; tüm bölümleri `docs/REPORT.pdf` olarak birleştirir (kapakta 3 üyenin adı olmalı, 6–10 sayfa).

## Önemli

- Push'tan önce her zaman `git pull` yap.
- `logs/` klasöründeki dosyalar çok büyük, git'e eklenmez (`.gitignore`'da).
- Hoca, commit'te ne yaptığını sorarsa anlatabilmelisin: çalıştırdığın deneyler ve yazdığın bölüm senin işin.
