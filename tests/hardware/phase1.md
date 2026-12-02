# Aşama 1 ölçüm raporu

Kart revizyonu: ______  Firmware: 0.1.0+build.1  ESP-IDF: v5.5.6  Tarih: 19.11.2026

Pil: ______ mAh  Akım ölçer: ______

## Görev sonuçları

| # | Görev | Sonuç (geçti / kaldı) | Not |
| --- | --- | --- | --- |
| 1 | Proje iskeleti | | |
| 2 | Pinler ve veri yolları | Geçti | 0x15 ve 0x6B bulundu |
| 3 | Ekran ve LVGL | Geçti | 52 FPS (40 MHz), renk ve yön doğru |
| 4 | Dokunmatik | Geçti (yön, güvenilirlik) | Sol x=35, sağ x=196, üst y=37, alt y=223, merkez 124,133; ilk dokunuş kaybolmuyor (presses=1, int=1); dokunuş başına ~10 INT darbesi; i2c_err=0. Piksel hassasiyeti Aşama 3'te ekran hedefleriyle |
| 5 | IMU | Geçti | INT1 = GPIO4, INT2 = GPIO3 (şemayla aynı); edges sonucu build.2 ile yorumlandı |
| 6 | Batarya | | |
| 7 | Depolama ve kimlik | Geçti | 500 atomik yazma OK; `fs stress` sırasında tekrarlanan güç kesmelerinde `fs check` her seferinde OK (örn. #639). Not: kesme sonrası açılış logu monitörde görünmez, sonuç `fs check` ile okunur |
| 8 | Wi-Fi ve saat | Geçti | Neden: 20 dBm TX gücü, kart varsayılanı 8,5 dBm. Buzdolabı kapağında bağlandı (RSSI -63/-70); `wifi loop 50`: 50/50 (-844 B); `wifi loop 20`: 20/20 (-768 B). Döngü sonları arasında 20 oturumda yalnızca ~100 B fark: farkın çoğu döngünün ilk oturumunda ayrılıp boşta geri verilen bellek |
| 9 | Teşhis | Geçti | core 0 %1,4, core 1 %3,4 |
| 10 | Ölçüm raporu | Kısmen | build.6: `sleep 20 timer` ve `sleep 20` (dokunuşla 4.874 ms'de uyandı, cause touch GPIO5) OK; gri ekran çözüldü. Pille uyku akımı bekliyor |

## Ölçümler

| Ölçüm | Değer | Nasıl |
| --- | --- | --- |
| Firmware boyutu (app) | 0.2.0+build.7: 1.520.096 B, OTA bölümünde %64 boş | build çıktısı |
| FPS, 40 MHz, kare hareketli | 52 | `lcd anim on` + `lcd fps` |
| FPS, 80 MHz, kare hareketli | | menuconfig'te 80, aynı test |
| IMU INT1 pini | GPIO4 | `imu probe` |
| IMU INT2 pini | GPIO3 | `imu probe` |
| Dahili RAM boş / en düşük | 110.899 B / ? | `heap` |
| PSRAM boş | 2.028.100 B | `heap` |
| Core 0 / Core 1 yükü | %1,4 / %3,4 (animasyon durumu kaydedilmedi) | `tasks` |
| Wi-Fi bağlanma süresi | 4,4 s; oturum toplam 7,6-8,8 s | `wifi test` |
| 50 oturum sonrası heap farkı | -844 B (50/50 bağlandı) | `wifi loop 50` |
| Aktif akım, ekran %80, animasyon kapalı | | ampermetre |
| Aktif akım, animasyon açık | | ampermetre |
| Light sleep akımı (ekran, Wi-Fi, IMU kapalı) | | `sleep 120` + ampermetre |
| Pil voltajı farkı (multimetre - cihaz) | | `bat` |
| Güç kesme testi | Tümü OK (kullanıcı raporu) | `fs stress` / `fs check` |

## Bulgular

- DMA yapabilen boş RAM 103.159 B.
- LittleFS 8000 KB, kullanılan 8 KB.
- IMU revision 0x7C.
- Wi-Fi: 20 dBm'de reason 2 (AUTH_EXPIRE); 8,5 dBm'de bağlanıyor. Router WPA/WPA2 karma modda, kanal 11. Fabrika MAC'i engelli değil.
