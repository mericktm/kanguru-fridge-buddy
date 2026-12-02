# Aşama 9 bölüm 3 test kaydı

Firmware: 0.9.2+build.19 → 0.9.3+build.20  Tarih: 23.11.2026

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| Derleme (`idf.py reconfigure` sonra `build`; mdns bileşeni indirilir) | Geçti | Kullanıcı: sorunsuz çalışıyor |
| Donanımsız testler (`tests/host/run.sh`) | Geçti | Geliştirme ortamında |
| Panel sayfası sahte API ile Chrome'da | Geçti | Geliştirme ortamında |
| Ayarlar › Yönetim paneli › Aç: adres ve IP görünüyor | Geçti | Kullanıcı: sorunsuz çalışıyor |
| `http://fridgebuddy.local` açılıyor mu (Windows/Mac/telefon) | | |
| QR kodu → IP adresi açılıyor | | |
| Durum: bilgiler, sağlık, canlı CPU grafiği | Geçti | Kullanıcı: sorunsuz çalışıyor |
| Ayarlar: parlaklık, dil, saat dilimi değişiyor (cihazda hemen) | Geçti | Kullanıcı: sorunsuz çalışıyor |
| Favoriler sırası değişiyor | | |
| Haber kaynağı ekle/sil, haberler güncelleniyor | | |
| Yedeği indir; dosyada Wi-Fi şifresi yok | | |
| Geri yükle: kontrol → cihazda onay → yeniden başlama → ayarlar geri geldi | Geçti | Kullanıcı testi |
| Onay 30 sn beklenirse iptal; "Reddet" iptal | | |
| OTA: .bin yükle → ilerleme → yeniden başlama → sürüm | Geçti | 0.9.2 (ota_0) → 0.9.3+build.20 (ota_1), panelden |
| OTA: yanlış dosya (ör. bootloader.bin) reddediliyor | Geçti | Reddedildi, ama cihaz onayından sonra ve anlaşılmaz mesajla; 0.9.4'te tarayıcıda onaydan önce kontrol ediliyor |
| Wi-Fi: yanlış şifreyle deneme → eski ağa dönüş | Geçti | Kullanıcı testi |
| API anahtarı kaydet → maskeli görünüyor; sil | | |
| Ekran görüntüsü (snapshot açıksa) | | |
| 15 dk sonra kendiliğinden kapanma | | |
| Panel açıkken `heap` / `tasks` | Geçti | 0.9.3: iç RAM 48 KB boş, en düşük 40 KB, en büyük blok 31 KB (0.9.2'de 34 / 10 KB idi) |

## Bulunan hata

| Ne | Sonuç | Not |
| --- | --- | --- |
| 0.9.3'te kendiliğinden yeniden başlama | Düzeltildi (0.9.4) | coredump: `taskLVGL`, `app_market.c:38` `strcmp`, LoadProhibited 0xf. Altın ↔ Döviz geçişinde artık geçerli olmayan zamanlayıcı. |
