# Aşama 2 test kaydı

Firmware: 0.2.0+build.7  Tarih: 19.11.2026

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| Derleme (ESP-IDF 5.5.6) | Geçti | İlk denemede; yalnızca bilinen `esp_lcd_touch_get_coordinates` deprecated uyarısı. App 1.520.096 B (0x1735E0), 4 MB OTA bölümünün %36'sı |
| Türkçe karakterler (tarih) | Geçti | Kullanıcı: hepsi çalışıyor |
| NTP ile saat ve Wi-Fi simgesi | Geçti | Açılışta Wi-Fi bağlandı, saat geldi |
| `time set` ile saat | | |
| 6 duygu görünümü | Geçti | |
| Göz kırpma / bakma / kuyruk / kulak | Geçti | |
| Kısa dokunma tepkisi | Geçti | |
| Uzun basma tepkisi | Geçti | |
| `lang en` / `lang tr` | | |
| `tasks`: core 0 / core 1 yükü | %2,2 / %14,5 | Ana ekran, uykulu duygu (23:47), taskLVGL %14,4 |
| `kanguru`: FPS | 24 | 2692 kare, 5 dokunma etkileşimi |
| `heap`: dahili / PSRAM boş | | |
| `ui test` / `ui home` | | |

## Görünüm notları

- build.7 fotoğrafı: Kanguru köpeğe benziyordu, kulaklar neredeyse görünmüyordu (kesilme hatası). build.8'de tasarım v2 ve kulak düzeltmesi.
