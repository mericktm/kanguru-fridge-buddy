# Aşama 10 test kaydı: uzun süreli testler

Ayrıntı: [docs/long-run-tests.md](../../docs/long-run-tests.md)

| # | Senaryo | Firmware | Tarih | Sonuç | Not |
| --- | --- | --- | --- | --- | --- |
| 0 | Derleme, panelden yükleme, `health` / `crash` / `stress` | 0.9.6 | 2026-11-23 | Geçti | 0.9.6'da derleme uyarısı düzeltildi |
| 1 | `stress nav 500`, panel kapalı (2 tur) | 0.9.6 | 2026-11-23 | Geçti | 1. tur −2,4 KB (önbellek), 2. tur −224 B: kaçak yok; en düşük 23 KB |
| 1b | `stress nav 500`, panel açık | 0.9.6 → 0.9.7 | 2026-11-23 | Düzeltildi, geçti | 0.9.6'da iç RAM 3,9 KB'a, DMA 12 bayta indi; 0.9.7 LVGL belleğini PSRAM'e taşıdı: en düşük 31,7 KB |
| 3 | `stress wifi 50` | 0.9.7 | 2026-11-23 | Geçti | 0 hata, iç RAM +140 B |
| 4 | Gece boyu kesintisiz, pille | 0.9.10 | 2026-11-30 | Geçti | 11,5 sa, yeniden başlama yok; uykuda kayıt boşluğu bulundu → 0.9.11'de düzeltildi |
| 5 | 24+ saat kesintisiz, pille | 0.11.0 / 0.12.1 | 2026-12-01 / 02 | Geçti | 21 sa ve 24,5 sa; iç RAM sabit (80,5 KB), çökme yok, kayıt uykuda 15 dk'da bir |
| 6 | Modem / internet kesintisi | 0.9.10, 0.12.1 | 2026-11-30, 12-01 | Geçti | Veri hataları kesinti süresince, sonra kendiliğinden toparlanma |
| 7 | Art arda OTA | 0.9.x – 0.12.2 | 2026-11 | Geçti | ota_0 / ota_1 sırayla, 60 sn deneme ve onay; yanlış dosya reddi |
| 8 | Elektrik kesintisi | 0.9.x | 2026-11-29 | Geçti | Bir brownout (pil takılırken); ayarlar ve LittleFS sağlam |
| 9 | Pil: USB algılama | 0.9.9 | 2026-11-30 | Geçti | CH343 hattı pilde güvenilmez → voltaj adımıyla algılama |
| 10 | Pil: kalibrasyon ve "dolu" | 0.12.0 / 0.12.1 | 2026-12-01 | Geçti | ADC ~100 mV düşük okuyordu; ilk dolu şarjda kendiliğinden kalibre ("calibrated") |
| 11 | Pil: %100 öğrenme | 0.12.2 / 1.0.0 | | Bekliyor | Dolu şarjdan çıkınca %100'den başlamalı |
| 12 | Pil: tam boşaltma, koruma uykusu | 1.0.0 | | Sürüyor | İlk ölçüm: boşta günde ~%5 |
| 13 | v1.0.0 temiz USB kurulumu, imzalı / imzasız OTA | 1.0.0 | | Bekliyor | docs/release.md §5 |
