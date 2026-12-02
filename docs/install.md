# Kurulum

Gerekenler: Waveshare **ESP32-S3-Touch-LCD-1.28**, veri taşıyan bir USB-C kablosu, 2,4 GHz Wi-Fi. İsteğe bağlı: 3,7 V LiPo pil (MX1.25 fiş, 1000–1200 mAh; kutupları kartın +/− işaretiyle karşılaştır) ve 3D baskı kasa.

## A. Hazır dosyayla (derleme yok)

1. [Sürümler](../../releases) sayfasından `kanguru-fridge-buddy-<sürüm>-full.bin` dosyasını indir.
2. Kartı USB-C ile bilgisayara bağla.
3. Chrome ya da Edge ile Espressif'in tarayıcı yükleyicisini aç: <https://espressif.github.io/esptool-js/>
4. **Connect** → kartın portunu seç.
5. Önceden başka bir yazılım varsa **Erase Flash** ile temizle (Wi-Fi ve ayarlar silinir).
6. Adres `0x0`, dosya `…-full.bin` → **Program**.
7. Bitince kartı USB'den çıkarıp tak.

Kart bağlanmıyorsa: BOOT tuşunu basılı tutarken RESET'e bas, sonra BOOT'u bırak ve yeniden dene.

Komut satırından aynısı:

```
esptool.py --chip esp32s3 -p COMx erase_flash
esptool.py --chip esp32s3 -p COMx write_flash 0x0 kanguru-fridge-buddy-<sürüm>-full.bin
```

## B. Kaynaktan derleyerek

ESP-IDF 5.5 kurulu olmalı.

```
cd firmware
idf.py set-target esp32s3     (yalnızca ilk kez)
idf.py build
idf.py -p COMx flash monitor
```

Böyle derlenen yazılım imzasızdır: panel her yazılımı kabul eder. Resmî imzalı sürümle ilgili ayrıntı: [release.md](release.md).

## İlk açılış

1. Ekranda kurulum QR kodu çıkar. Telefonla okut; telefon cihazın kurulum ağına bağlanır ve bir sayfa açılır.
2. Ev Wi-Fi ağını seç, şifreyi gir. Cihaz bağlanır ve saati internetten alır.
3. Ayarlar › Yönetim paneli: ekranda yazan adresi (`http://fridgebuddy.local` ya da IP) aynı ağdaki bir tarayıcıda aç. Hava durumu konumu, haber kaynakları, borsa hisseleri ve favoriler oradan ayarlanır.

Pil takılıysa: ilk tam şarjda cihaz pil ölçümünü kendiliğinden kalibre eder (panelde "calibrated" ve ✓). Bundan sonra yüzde doğru gösterilir.

## Güncelleme

Panel › Güncelleme: sürüm sayfasındaki `…-ota.bin` dosyasını seç ve cihazda 2 saniye basılı tutarak onayla. Cihaz yeniden başlar; ilk 60 saniye deneme sürümü olarak çalışır, sorun çıkarsa eski sürüme döner.

Resmî bir sürüm yüklüyse panel yalnızca resmî (imzalı) sürümleri kabul eder. Kendi derlediğin yazılıma geçmek için USB ile yükle.
