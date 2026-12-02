# Aşama 4 test kaydı

Firmware: 0.4.0+build.10  Tarih: 20.11.2026

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| Derleme | Geçti | Kullanıcı testi |
| Donanımsız testler (`tests/host/run.sh`) | Geçti | 74 605 + 25 kontrol, geliştirme ortamında |
| Saat: saniye halkası, tarih, hafta | Geçti | Kullanıcı testi |
| Dünya saati: 5 şehir, fark ve gün doğru (`world` ile karşılaştır) | Geçti | Kullanıcı testi |
| Takvim: bugün vurgulu, ay değiştirme, güne dokunma | Geçti | Kullanıcı testi |
| `cal 2026` çıktısı Diyanet 2026 listesiyle aynı | | |
| Kronometre: başlat/durdur/tur/sıfırla | Geçti | Kullanıcı testi |
| Geri sayım: ayar, duraklatma, iptal, bitiş | Geçti | Kullanıcı testi |
| Pomodoro: çalışma → mola → çalışma, ayarlar kalıcı | Geçti | Kullanıcı testi |
| Bildirim kartı + Kanguru tepkisi | Geçti | Kullanıcı testi |
| Ekran kapalıyken bildirim kuyrukta bekliyor (`lcd sleep`) | Geçti | Kullanıcı testi |
| Uyku sırasında zamanlayıcı devam ediyor, cihazı uyandırmıyor (`sleep 40 timer`) | Geçti | Kullanıcı testi |
| 10 dk kronometre doğruluğu (fark, sn) | | |
| Uygulamalar açıkken `tasks` (core 1 yükü) | | |
| Uygulamaları 20 kez aç/kapat, `heap` (sızıntı yok) | | |

## Aşama 3'ten kalan

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| touchcal ortalama / en kötü hata (px) | | |
