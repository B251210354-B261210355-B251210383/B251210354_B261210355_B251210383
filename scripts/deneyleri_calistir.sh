#!/usr/bin/env bash
# Deneyleri çalıştırır ve çıktıları docs/ciktilar altına kaydeder.
#
#   ./scripts/deneyleri_calistir.sh          -> 5 deneyin hepsi (~5 dk)
#   ./scripts/deneyleri_calistir.sh 1 2 4    -> sadece 1, 2 ve 4. deneyler
#
# Her deney için oluşan dosyalar:
#   docs/ciktilar/deneyN.txt   terminal çıktısı + performans raporu (teslim edilir)
#   docs/ciktilar/deneyN.csv   rapordaki tablolar için özet metrikler
#   logs/deneyN.log            tüm olaylar, kilit olayları dahil (çok büyük, git'e girmez)
set -e
cd "$(dirname "$0")/.."

make

if [ $# -eq 0 ]; then
    set -- 1 2 3 4 5
fi

mkdir -p docs/ciktilar logs
for n in "$@"; do
    cfg="configs/deney$n.txt"
    if [ ! -f "$cfg" ]; then
        echo "Uyarı: $cfg bulunamadı, atlanıyor" >&2
        continue
    fi
    echo ">>> Deney $n çalışıyor (60 sn)..."
    rm -f "docs/ciktilar/deney$n.csv"
    ./bin/uretici_tuketici "$cfg" -l "logs/deney$n.log" -c "docs/ciktilar/deney$n.csv" \
        | tee "docs/ciktilar/deney$n.txt"
done
echo ">>> Bitti. Çıktılar: docs/ciktilar/"
