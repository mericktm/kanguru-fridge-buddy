# Borsa ve Kanguru Koşusu (0.10.0)

## Borsa

- Borsa İstanbul'dan en fazla 3 hisse. Seçim: yönetim paneli › Ayarlar › Borsa hisseleri (ör. `THYAO`, `ASELS`). Konsoldan: `stocks set THYAO ASELS BIMAS`.
- Her satır: kod, günlük değişim (önceki kapanışa göre), son fiyat ve günün 15 dakikalık çizgisi.
- Fiyatlar **gecikmelidir** (yaklaşık 15 dk). Seans açıkken üst satırda fiyat saati ve "gecikmeli", kapalıyken "Kapanış gg.aa" yazar.
- Yenileme: seans saatlerinde (hafta içi 10:00–18:00, kenarlarda 20 dk pay) 30 dakikada bir, uygulama açılınca 5 dakikadan eskiyse; seans dışında 6 saatte bir. Resmî tatiller bilinmiyor. Aşağı kaydırma: hemen yenile.
- Kaynak:
  - Varsayılan, anahtarsız: Yahoo Finance grafik verisi (`<KOD>.IS`). **Resmî bir API değil**; değişebilir ya da kapanabilir.
  - İsteğe bağlı: oanor.com Borsa İstanbul API'si. Yönetim paneli › API anahtarları › Borsa. Anahtar girilince bu kaynak kullanılır (günlük kapanış ve değişim; gün içi çizgi yok). Anahtar yalnızca panelden girilir, kodda ve yedekte yer almaz.
- Konsol: `stocks` (değerler, kaynak, son hata), `stocks now` (hemen yenile).
- Önbellek: `/data/st.bin`; internet yokken son değerler görünür.

## Kanguru Koşusu

- Dokun: zıpla. Basılı tut: daha uzun ve yüksek zıpla (geniş çift kaya için).
- Engeller: küçük kaya, büyük kaya, çalı; 1500 px'ten sonra çift kaya. Hız 150'den 330 px/sn'ye çıkar.
- Puan: koşulan mesafe. En iyi puan NVS'de (`kfb_run/best`, yedeğe dahil).
- Oynarken ekran kapanmaz. Ses yok.
- Oyun mantığı `apps/kfb_app_run/run_math.c`; host testinde basit bir oyuncu 20 tohumun hepsinde 3 dakika hayatta kalıyor (oynanabilirlik kontrolü).

## Cihaz testi

| # | Test | Beklenen |
| --- | --- | --- |
| 1 | Panelde 3 hisse kaydet, Borsa'yı aç | Birkaç saniyede fiyatlar ve çizgi; `stocks` çıktısı "source: yahoo", fails 0 |
| 2 | Geçersiz kod (`THY AO`) kaydet | Panel hatası, eski liste değişmez |
| 3 | Seans dışında aç | "Kapanış gg.aa" |
| 4 | Wi-Fi kapalı aç | Son değerler, "Wi-Fi kapalı" |
| 5 | Kanguru Koşusu: dokun, basılı tut | Kısa / uzun zıplama; çarpınca "Oyun bitti", 0,6 sn sonra dokununca yeniden |
| 6 | 2-3 dk oyna | Ekran kapanmıyor, akıcı (takılma varsa not et) |
| 7 | Rekor, sonra cihazı yeniden başlat | "En iyi" korunuyor |

## Ezan Vakitleri (0.11.0)

- Menüde Takvim'den sonra. Hava durumu için seçili konumun (Ayarlar › Hava durumu konumu) vakitleri: İmsak, Güneş, Öğle, İkindi, Akşam, Yatsı. Sıradaki vakit turkuaz, kalan süre üstte; geçmiş vakitler gri. Üstte yer adı ve hicri tarih.
- Kaynak: AlAdhan, yöntem 13 (Diyanet İşleri Başkanlığı), anahtarsız. AlAdhan Diyanet'in parametreleriyle **hesaplar**; resmî Diyanet takviminden birkaç dakikalık farklar olabilir. İmsak = Fajr (Diyanet'in imsakı).
- Bu ay ve gelecek ay birlikte alınır (`/data/pr.bin`), internet olmadan da çalışır. Konum değişince, yarın eksikse ya da haftada bir yenilenir. Aşağı kaydırma: hemen yenile.
- Sessiz: bildirim ya da ses yok (istenirse ileride bildirim eklenebilir).

## Ekran süresi (0.11.0)

- Ayarlar › Ekran süresi: 15 sn, 30 sn (varsayılan), 1, 2, 5, 10 dk ya da Hiç. Panelde de Ayarlar kartında.
- "Hiç" yalnızca USB'deyken geçerli; pilde ekran 5 dk sonra kapanır. Kapanmadan 5 sn önce kararır. Pil kritikken her zaman kısa süre.

| # | Test | Beklenen |
| --- | --- | --- |
| 8 | Ezan Vakitleri'ni aç | Birkaç saniyede 6 vakit; Diyanet'in sitesindeki o günkü vakitlerle karşılaştır (fark kaç dk?) |
| 9 | Hava durumu konumunu değiştir, Ezan'ı aç | Yeni yerin vakitleri |
| 10 | Ekran süresi 1 dk | 55 sn'de kararır, 60 sn'de kapanır |
| 11 | "Hiç", USB'de 10 dk bekle | Kapanmaz; USB'yi çıkar: 5 dk sonra kapanır |
