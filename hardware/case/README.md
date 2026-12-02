# Kanguru Fridge Buddy — Kasa

Waveshare **ESP32-S3-Touch-LCD-1.28** için 3D baskı kasa. Buzdolabı kapağına mıknatısla tutturulur. [Kanguru Fridge Buddy](https://github.com/mericktm/kanguru-fridge-buddy) projesinin bir parçasıdır.

| | Düz kapak | 10° eğimli kapak |
|---|---|---|
| Gövde | Ø57 mm, kulaklarla birlikte 66 mm yükseklik | aynı |
| Kalınlık | 25,75 mm | üstte 25,75 mm, altta yaklaşık 35 mm |
| Ne zaman? | Göz hizasına takılacaksa | Göğüs hizası veya daha aşağıya takılacaksa |

## Özellikler

- **Kartın gerçek şekline göre yuva.** Yuva şunları kapsıyor: cam dairesi, PCB'nin alttaki çenesi, ekran modülünün USB yanlarından taşan kısmı ve USB-C. Kart arkadan düz şekilde girer ve sıkı oturur.
- **Alt USB-C cebi.** USB-C fişinin gövdesi sokete kadar girebilir (spesifikasyondaki en büyük fiş 12,35 × 6,5 mm). Cebin önünde 1,5 mm'lik bir köprü kalır, bu yüzden önden bakınca halka kesintisiz görünür.
- **Ara plaka.** Pil ile kart arasında durur. 4 ayağıyla PCB'nin kenarına basar ve pili bileşenlerden ayırır.
- **Wi-Fi anteni düşünülerek yerleşim.** Kartın seramik anteni önden bakınca sağ altta. Pil, mıknatıslar ve vidalar bu bölgeden uzakta. Pil cebinin kenarı antenden 4,2 mm yanda ve yaklaşık 6 mm arkada kalır.
- **BOOT / RESET.** Tuşlar kapağın içinde kalır; 3 vidayı söküp kapağı açarak ulaşılır. Bu, yanlışlıkla resetlenmeyi önler. Yazılım yüklemek için kapağı açmak gerekmez, USB yeterlidir.
- **Kulaklar.** Hem görünüş için var hem de cihazı buzdolabından çekip almak için tutma yeri işi görür.

## Parçalar

| Dosya | Bambu Studio'da görünmesi gereken boyut (mm) | Baskı yönü |
|---|---|---|
| `kfb_on_kabuk.stl` | 57,0 × 66,4 × 22,75 | ön yüz tablada (STL bu yönde) |
| `kfb_ara_plaka.stl` | 38,0 × 38,4 × 5,7 | düz yüz tablada, ayaklar yukarı |
| `kfb_arka_kapak_duz.stl` | 57,0 × 57,0 × 3,0 | buzdolabına bakan yüz tablada |
| `kfb_arka_kapak_egimli_10derece.stl` | 57,0 × 58,2 × 12,8 | buzdolabına bakan yüz tablada |
| `kfb_kasa_tum_parcalar.3mf` | — | ön kabuk, plaka ve iki kapak tek dosyada |

Arka kapaklardan yalnızca birini basman yeterli: düz ya da eğimli. Dilimlemeden önce içe aktardığın her dosyanın boyutunu bu tabloyla karşılaştır.

**Baskı ayarları**
- Malzeme: PLA+ veya PETG
- Katman 0,2 mm, 3 duvar, %15–20 dolgu
- Destek gerekmez
- Ara plaka: %100 dolgu ve 0,12 mm katman

Test ortamı: Bambu Lab A1, 0,4 mm nozul, eSun PLA+.

## Malzeme listesi

| Adet | Parça |
|---|---|
| 1 | Waveshare ESP32-S3-Touch-LCD-1.28 |
| 1 | LiPo pil **103040** (10 × 30 × 40 mm, ~1200 mAh), **koruma devreli (PCM)** |
| 1 | MX1.25 2 pinli, kablolu konnektör (pil kablosu çıplak geliyorsa) |
| 4 | Ø10 × 2 mm neodim disk mıknatıs (N35 veya daha güçlü) |
| 3 | M2 × 8 plastik/sac vida |
| — | 1 mm köpük bant (pilin arkasına) |
| — | Kapton veya izole bant (pilin karta bakan yüzüne) |
| — | İsteğe bağlı: arka yüze 0,5 mm silikon veya keçe ped (kaymayı azaltır, buzdolabının boyasını korur) |

> ⚠️ Koruma devresi olmayan RC/drone pillerini kullanma. Pil kablosunu karta bağlamadan önce kırmızı ve siyah kabloyu karttaki **+ / −** işaretleriyle mutlaka karşılaştır. Hazır kablolu pillerde renk sırası satıcıya göre ters olabiliyor.

## Montaj

1. Mıknatısları arka kapaktaki ceplere CA (japon yapıştırıcısı) veya epoksiyle yapıştır. Yüzeyle aynı hizada olsunlar.
2. Kartı ön kabuğa arkadan yerleştir: cam öne, USB-C alta, kulaklar yukarı bakacak.
3. Ara plakayı ayakları karta bakacak şekilde koy. Plakadaki çentik BAT konnektörüne gelmeli; önden bakınca bu taraf soldur.
4. Pil fişini kartın BAT girişine tak. Kabloyu kablo cebinden geçir ve pili çapraz cebe yerleştir.
5. Pilin arkasına köpük bant yapıştır. Arka kapak kapanınca bu bant pil, plaka ve kartı hafifçe birbirine bastırır.
6. Arka kapağı 3 adet M2 × 8 vidayla kapat.

## Kart ölçüleri

| Ölçü | Değer |
|---|---|
| Cam çapı | 38,5 mm (Waveshare: 38,51) |
| PCB çapı | 37,65 mm |
| Üst kenar → USB-C ucu | 41,85 mm |
| USB yanındaki PCB köşeleri | ±8,5 / −19,7 mm (merkezden) |
| Ekran modülünün USB yanındaki taşması | ±6,9 mm, USB ucuna kadar |
| Cam önü → PCB arkası | 4,85 mm |
| Cam önü → USB-C üstü | 7,75 mm |
| Cam önü → en yüksek bileşen (BAT konnektörü) | 8,75 mm |
| Seramik anten | önden bakınca ~320°, merkezden 17 mm |

Ölçüler kumpas, kontur izi ve uyum testi baskılarıyla doğrulandı.

## Sürümler

- **v3.2:** Pil cebi 103040 (30 × 40 × 10) için yeniden yerleştirildi. Ara plaka ve arka kapaklar v3.1 ile aynı.
- **v3.1:** USB-C yanında taşan ekran modülü yuvaya eklendi; USB cebi ön dudağa kadar açıldı.
- **v3:** Kart ölçüleri düzeltildi; ara plaka eklendi; yerleşim anten konumuna göre yapıldı.

## Lisans

MIT. Ayrıntılar için `LICENSE` dosyasına bak.
