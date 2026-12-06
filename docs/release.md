# Sürüm çıkarma (bakımcı için)

Resmî sürümler imzalıdır: resmî bir sürüm yüklü cihaz, yönetim panelinden yalnızca **aynı anahtarla imzalanmış** yazılımı kabul eder. Başkası ağ üzerinden cihaza kendi yazılımını yükleyemez. USB ile yükleme her zaman çalışır.

Evde kendi derlediğin yazılım (düz `idf.py build`) imzasızdır ve imza denetimi yapmaz; bu belge yalnızca resmî sürüm içindir.

## 1. İmzalama anahtarı (bir kez)

ESP-IDF PowerShell'inde, `firmware/` klasöründe:

```
espsecure.py generate_signing_key --version 2 --scheme rsa3072 kfb_signing_key.pem
```

- `kfb_signing_key.pem` **gizli anahtardır**. `.gitignore` onu ve tüm `*.pem` dosyalarını dışarıda tutar; yine de `git status` ile kontrol et.
- Hemen **iki ayrı yere yedekle** (ör. bir USB bellek ve bir şifre yöneticisi). Kaybedersen yeni sürümler panelden yüklenemez; her cihaza USB ile yeni anahtarlı bir sürüm yüklemek gerekir.
- Anahtar sızarsa: yeni anahtar üret, yeni sürümü USB ile yükle; eski anahtarla imzalanmış dosyalar yeni sürümlere geçemez.

## 2. Sürüm numarası

- `firmware/CMakeLists.txt` → `PROJECT_VER` (ör. `"1.0.0"`).
- `CHANGELOG.md` başına sürüm notları.

## 3. İmzalı derleme

**Kısa yol (Windows):** 3. ve 4. adımları tek komutta yapan betik. Anahtarı derleme süresince `firmware/` içine kopyalar, bitince (hata olsa bile) siler ve iki dosyayı sürüm adıyla `firmware/dist/v<sürüm>/` klasörüne SHA-256 kodlarıyla birlikte koyar:

```
powershell -ExecutionPolicy Bypass -File tools\release\build-release.ps1 -Key C:\anahtar\kfb_signing_key.pem
eleaseuild-release.ps1 -Key C:nahtar\kfb_signing_key.pem
```

`-OutDir` ile çıktı klasörü, `-Clean` ile sıfırdan derleme seçilir. Elle yapmak istersen:

`firmware/` klasöründe, ayrı bir derleme klasörüyle (normal `build/` etkilenmez):

```
idf.py -B build-release -D SDKCONFIG=build-release/sdkconfig -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.release" build
```

Derleme sonunda imzalama satırı görünür ("Signed … bytes of data …"). Anahtar bulunamazsa derleme durur.

## 4. Tek parça dosya (USB ile ilk kurulum için)

```
idf.py -B build-release merge-bin -o kanguru-fridge-buddy-full.bin
```

Dosya `build-release/` içinde oluşur; bootloader, bölüm tablosu ve yazılımı tek dosyada toplar (adres `0x0`).

## 5. Cihazda dene

1. USB ile temiz kurulum: `idf.py -B build-release -p COMx erase-flash flash`
2. Kurulum sihirbazı (QR) ile Wi-Fi'a bağla.
3. Panel › Durum › Cihaz bilgisi: **İmzalı güncelleme: açık**.
4. Panel › Güncelleme: düz `idf.py build` ile derlenmiş (imzasız) bir `.bin` yükle → **reddedilmeli** ("not signed with this device's key").
5. Panel › Güncelleme: `build-release/kanguru_fridge_buddy.bin` yükle → kabul edilmeli, 60 sn sonra "Sağlıklı".

## 6. GitHub sürümü

Sürüm etiketi `v1.0.0`, dosyalar:

| Dosya | Kaynağı | Ne için |
| --- | --- | --- |
| `kanguru-fridge-buddy-1.0.0-full.bin` | `build-release/kanguru-fridge-buddy-full.bin` | USB ile ilk kurulum (adres 0x0) |
| `kanguru-fridge-buddy-1.0.0-ota.bin` | `build-release/kanguru_fridge_buddy.bin` | Yönetim panelinden güncelleme |

Her dosyanın SHA-256 özetini sürüm notuna yaz:

```
certutil -hashfile kanguru-fridge-buddy-1.0.0-ota.bin SHA256
```
