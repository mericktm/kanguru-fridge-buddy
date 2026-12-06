# Kanguru Fridge Buddy

Buzdolabı kapağına mıknatısla tutturulan, yuvarlak dokunmatik ekranlı, açık kaynaklı küçük bir ev cihazı. Ekranında yaşayan **Kanguru** karakteri saat, hava durumu, haberler, altın ve döviz, borsa, ezan vakitleri, zamanlayıcılar ve küçük eğlenceleri sunar. Hesap, bulut ya da telefon uygulaması gerekmez.

Donanım: [Waveshare ESP32-S3-Touch-LCD-1.28](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28) (240 × 240 yuvarlak ekran, dokunmatik, IMU, LiPo şarj) · Yazılım: ESP-IDF 5.5 + LVGL 9.2 · Kasa: Kanguru 3D, 3D baskı

**Sürüm 1.0.0** · [Kurulum](docs/install.md) · [Bilinen sınırlamalar](docs/limitations.md) · [Değişiklikler](CHANGELOG.md)

![Kanguru duyguları](docs/images/kanguru_moods.png)

![Borsa, Ezan Vakitleri, Kanguru Koşusu, Ayarlar](docs/images/v1_new_screens.png)

## Özellikler

- **Ana ekran:** büyük saat, tarih ve dokunuşlara tepki veren, ruh hali değişen Kanguru. Günde bir kez "Günün bilgisi" ve "Günün şarkısı".
- **15 uygulama:** Saat, Dünya saati, Hava durumu, Altın, Döviz, Borsa (panelden seçilen 3 BIST hissesi), Takvim (tatil ve dini günler), Ezan Vakitleri, Haberler (4 RSS kaynağı), Wi-Fi ölçümü, Su terazisi, Zamanlayıcılar (kronometre, geri sayım, Pomodoro), Karar çarkı, Kanguru Koşusu, Ayarlar.
- **Telefonla kurulum:** QR kod ile Wi-Fi; Wi-Fi şifresi yalnızca cihazda tutulur.
- **Yönetim paneli** (ev ağından, tarayıcıda): ayarlar, API anahtarları, yedekleme, kablosuz güncelleme, sistem sağlığı, uzun süreli kayıt, çökme raporları. Riskli işlemler cihazda elle onay ister.
- **Güvenli güncelleme:** iki yazılım yuvası, 60 sn deneme ve otomatik geri dönüş; resmî sürümler imzalı.
- **Güç:** USB-C ya da 1200 mAh pil; ayarlanabilir ekran süresi, hafif uyku, pil koruması, kendiliğinden pil kalibrasyonu.
- **Türkçe ve İngilizce** arayüz. Ses yok.

## Belgeler

| Belge | İçerik |
| --- | --- |
| [docs/install.md](docs/install.md) | Hazır dosyayla ya da kaynaktan kurulum, ilk açılış, güncelleme |
| [docs/admin-panel.md](docs/admin-panel.md) | Yönetim paneli |
| [docs/stocks-and-run.md](docs/stocks-and-run.md) | Borsa, Kanguru Koşusu, Ezan Vakitleri, ekran süresi |
| [docs/long-run-tests.md](docs/long-run-tests.md) | Uzun süreli test araçları (sağlık kaydı, çökme raporu, stres) |
| [docs/limitations.md](docs/limitations.md) | Bilinen sınırlamalar |
| [docs/release.md](docs/release.md) | İmzalı sürüm çıkarma (bakımcı) |
| [firmware/README.md](firmware/README.md) | Aşama aşama cihaz test tabloları ve konsol komutları |

## Depo yapısı

| Klasör | İçerik |
| --- | --- |
| `firmware/` | ESP-IDF projesi (`components/` her işlev için ayrı bileşen, `main/` açılış ve konsol) |
| `docs/` | Belgeler ve ekran görüntüleri |
| `tests/host/` | Donanımsız birim testleri (`tests/host/run.sh`) |
| `tests/hardware/` | Cihaz test kayıtları |
| `tools/` | Font üretici, Kanguru ve ekran önizlemeleri (bilgisayarda LVGL), veri üreticiler |
| `hardware/case/` | 3D baskı kasa: STL dosyaları, baskı ve montaj notları (kendi README ve LICENSE dosyasıyla) |
| `config/examples/` | Örnek yapılandırma; gerçek sırlar depoya girmez |

## Geliştirme

On aşamada geliştirildi: donanım, ana ekran ve Kanguru, gezinme, zaman uygulamaları, hava durumu, piyasa ve haberler, Kanguru'nun kişiliği, güç ve yönetim, uzun süreli testler. Ayrıntılar [CHANGELOG.md](CHANGELOG.md) içinde.

## Lisans

Kod [MIT lisansı](LICENSE) ile dağıtılır.
Kasa dosyaları (`hardware/case/`) kendi lisans dosyasındaki koşullarla dağıtılır.
Gömülü fontlar (Inter, JetBrains Mono) SIL Open Font License 1.1 altındadır: `firmware/components/kfb_ui/fonts/LICENSE-fonts.txt`.
"Kanguru" adı, logosu ve karakter tasarımı marka kimliğidir; MIT lisansının kapsamında değildir.

## Veri kaynakları

- Hava durumu: [Open-Meteo](https://open-meteo.com) (veriler CC BY 4.0). Ücretsiz API ticari olmayan kullanım içindir ve anahtar gerektirmez. Cihaz satışa çıkacaksa Open-Meteo'nun ücretli API'si gerekir; anahtarı yönetim panelinden girilir (kaynak koduna yazılmaz).
- Yaklaşık IP konumu (yalnızca kullanıcı isteyince): ipapi.co, yedek olarak freeipapi.com.
- Altın ve döviz: [Truncgil Finans](https://finans.truncgil.com) (ücretsiz, anahtarsız; serbest piyasa alış/satış). Kaynak adresi NVS'den değiştirilebilir (`market url`).
- Haberler: varsayılan Anadolu Ajansı ve BBC Türkçe RSS akışları; yalnızca başlık, kaynak ve saat gösterilir (haber metni alınmaz). Kaynaklar panelden değiştirilir.
- Borsa: Yahoo Finance grafik verisi (anahtarsız, resmî olmayan; ~15 dk gecikmeli) ya da panelden anahtar girilirse oanor.com.
- Ezan vakitleri: [AlAdhan](https://aladhan.com) API, yöntem 13 (Diyanet İşleri Başkanlığı).
- Günün şarkısı: Apple Music Türkiye listesi. Günün bilgisi: Vikipedi "Tarihte bugün".
- Dini günler: Diyanet İşleri Başkanlığı "Dini Günler" listeleri (2026–2030).
- İl merkezi koordinatları: [turkiye-cities-and-districts](https://github.com/efefurkankarakaya/turkiye-cities-and-districts), Hatay ve Trabzon elle düzeltildi (`tools/data/gen_cities.py`).
