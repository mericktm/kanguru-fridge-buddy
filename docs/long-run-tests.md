# Aşama 10: uzun süreli testler

Amaç: saatler ve günler süren kullanımda bellek kaçağı, çökme, takılma veya yeniden başlama olmadığını görmek.

## Araçlar (0.9.6)

| Araç | Ne yapar | Nerede |
| --- | --- | --- |
| Sağlık kaydı | 10 dakikada bir ve her açılışta bir satır: zaman, çalışma süresi, açılış no, iç RAM (boş / en düşük / en büyük blok), PSRAM, depolama, veri güncellemeleri (başarılı / hatalı), art arda anormal açılış, olay. Yaklaşık bir hafta saklanır. | Panel › Durum › Uzun süreli kayıt (grafik + CSV); konsol `health [satır]`, `health now`, `health clear` |
| Çökme raporu | Açılışta flash'ta raporlanmamış bir core dump varsa özetler: görev, PC, sebep, geri izleme adresleri, aynı derleme mi. Son 10 rapor. Core dump `idf.py coredump-info` için flash'ta kalır. | Panel › Cihaz › Çökme raporları; Durum › Sistem sağlığı › Çökmeler; konsol `crash`, `crash clear` |
| Stres: uygulama geçişi | Menüdeki her uygulamayı sırayla açar, araya Altın ↔ Döviz ↔ Altın ve ana ekran girer; adım 400 ms. Ekranı açık tutar. Başta ve sonda iç RAM ve PSRAM'i loglar. | `stress nav 500` (≈ 3,5 dk), `stress`, `stress stop` |
| Stres: Wi-Fi | Wi-Fi oturumu aç (bağlan + IP al) / kapat. | `stress wifi 50` (≈ 4 dk) |

Çökme raporundaki adresleri fonksiyon adına çevirmek için, raporda "bu derleme" yazıyorsa çalışan yazılımın `.elf` dosyası yeter:

```
xtensa-esp32s3-elf-addr2line -pfiaC -e build/kanguru_fridge_buddy.elf 0x4005544b 0x4201aec8 ...
```

Panel bu komutu her rapor için hazır yazar. "Başka derleme" yazıyorsa çöken sürümün `.elf` dosyası gerekir; o yüzden test sırasında her sürümün `build` klasörünü sakla (en azından `kanguru_fridge_buddy.elf`).

## Senaryolar

| # | Senaryo | Süre | Bakılacaklar |
| --- | --- | --- | --- |
| 1 | Stres: `stress nav 500` | 4 dk | Sonda "internal X -> Y": fark birkaç KB içinde mi (ilk açılan uygulamaların önbellekleri normal). Çökme yok. |
| 2 | Stres: `stress nav 2000` | 15 dk | 1'deki fark büyümüyor mu (büyüyorsa kaçak). |
| 3 | Stres: `stress wifi 50` | 4 dk | Hata sayısı 0 ya da çok az; iç RAM sonra eski yerine dönüyor. |
| 4 | Dokunmadan bekleme | 24 sa | Grafikte turkuaz çizgi yatay; yeniden başlama yok; veri hataları birkaç taneyi geçmiyor. |
| 5 | Normal kullanım | 2–3 gün | Aynı + bildirimler, saat, günlük içerik her gün yenileniyor. |
| 6 | Modem kapat / aç | 30 dk kapalı | Veriler önbellekten, uyarı bildirimi; modem açılınca kendiliğinden güncelleme. |
| 7 | Art arda OTA | 3 güncelleme | Her biri ota_0 / ota_1 sırasıyla, 60 sn sonra onay. |
| 8 | Elektrik kesintisi | 5 kez, rastgele anda kabloyu çek | Açılış normal, ayarlar ve Kanguru değerleri yerinde, LittleFS bozulmadı (`health` çalışıyor). |

Her senaryodan sonra `health` çıktısı (veya panelden CSV) ve varsa `crash` çıktısı yeterli.
