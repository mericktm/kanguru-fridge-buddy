# Bilinen sınırlamalar (v1.0.0)

- **USB ve şarj algılama:** Kartta USB'nin takılı olduğunu ya da şarj durumunu bildiren bir hat yok. Cihaz bunu pil voltajındaki ani değişimden anlar:
  - Pil takılıyken USB'ye bağlı açılırsa, kablo bir kez çıkarılıp takılana kadar kendini pilde sayar (pil koruması açık kalır; güvenli taraf).
  - Doluyken çıkarılan kablo, pil yük altında ~60 mV düşünce (genelde 1–3 dk) fark edilir.
- **Pil yüzdesi:** Voltajdan tahmin edilir. İlk dolu şarjda ölçüm kalibre edilir ve dolu pilin cihaz yükü altındaki okuması %100 kabul edilir; yine de birkaç puan sapabilir.
- **Pil ömrü:** İlk ölçüm (1200 mAh, çoğunlukla ekran kapalı, Wi-Fi verileri 15 dk'da bir): günde yaklaşık %5. Ekranı sık açmak süreyi kısaltır. Tam boşaltma testi sürüyor.
- **Borsa:** Anahtarsız kaynak (Yahoo Finance) resmî bir API değildir; değişebilir ya da kapanabilir. Panelden oanor.com anahtarı girilirse o kullanılır (gün içi çizgi olmadan). Fiyatlar ~15 dk gecikmelidir; resmî tatiller bilinmez.
- **Ezan vakitleri:** AlAdhan, Diyanet yöntemiyle hesaplar; resmî Diyanet takviminden birkaç dakikalık fark olabilir (Erzin'de fark görülmedi).
- **Hava durumu:** Open-Meteo'nun ücretsiz API'si ticari olmayan kullanım içindir.
- **Ses yok:** Cihazda hoparlör yok; zamanlayıcı ve bildirimler yalnızca ekranda.
- **Yalnızca 2,4 GHz Wi-Fi.** 5 GHz ağlar görünmez.
- **Yönetim paneli şifresizdir** ve yalnızca ev ağından açılır; 15 dk kullanılmazsa kapanır. Riskli işlemler (güncelleme, geri yükleme, fabrika ayarları) cihazda 2 sn basılı tutarak onay ister.
- **Panelden güncelleme pil %50'nin altındayken yapılmaz** (kesintiyi önlemek için); USB'ye takınca yapılır.
