# Yönetim paneli

Cihazın ayarlarını, yedeğini ve yazılım güncellemesini bilgisayardan veya telefondan yönetmek için yerel ağ paneli (ürün spesifikasyonu bölüm 14).

![Yönetim paneli](images/admin_panel.png)

## Açma

1. Cihazda **Ayarlar › Yönetim paneli › Aç**.
2. Aynı ev ağındaki bir tarayıcıda `http://fridgebuddy.local` (mDNS) veya ekranda yazan IP adresi. Android'de `.local` adresleri çoğu zaman çalışmaz: ekrandaki **QR kodu** IP adresini açar.
3. 15 dakika istek gelmezse panel kendiliğinden kapanır (güncelleme veya geri yükleme sürerken kapanmaz). Cihazda **Kapat** ile hemen kapanır.

Konsoldan: `admin on`, `admin off`, `admin`.

## Güvenlik

- Yalnızca yerel ağ: port yönlendirme, bulut, uzaktan erişim yok. Parola yok (spesifikasyon 14.2); bunun yerine panel elle açılır ve 15 dakikada kapanır.
- Yazılım güncellemesi, yedek geri yükleme ve fabrika ayarları **cihaz ekranında onay** ister: 2 saniye basılı tutma, 30 saniye içinde. Onay tek kullanımlıktır ve 60 saniye geçerlidir.
- API anahtarları yalnızca panelden girilir, cihazda (NVS) saklanır, panelde yalnızca son 4 karakteri görünür. Yedeklere, loglara ve yönetim geçmişine girmez.
- Wi-Fi şifresi yedeğe girmez, panelde gösterilmez, loglanmaz.
- Yönetim geçmişi (`/data/adminlog.csv`): zaman, istemci IP'si, işlem, sonuç; 30 gün, en çok 48 KB. Şifre ve anahtar içermez.

## Bölümler

| Bölüm | İçerik |
| --- | --- |
| Durum | Cihaz bilgisi (sürüm, commit, derleme zamanı, seri no, MAC, ağ, sinyal, çalışma süresi), pil, bileşen bazında sağlık (Sağlıklı / Uyarı / Hata, tek bir puan yok), canlı CPU / RAM / PSRAM / depolama, görevler. Kartlar gizlenebilir (tarayıcıda saklanır). |
| Ayarlar | Dil, parlaklık, pil tasarrufu, şarjda ekran, saat dilimi, hava durumu konumu (şehir listesi veya IP), haber kaynakları (4 adet), altın/döviz kaynağı, favoriler ve sıraları, Kanguru'nun ruh hali değerleri. |
| Wi-Fi | Tarama, ağ seçimi, şifre, deneme. Yeni ağ çalışmazsa eski ağa geri dönülür; yalnızca başarılı ağ kaydedilir. |
| API anahtarları | Hava durumu için Open-Meteo ücretli API anahtarı ve adresi (anahtarsız kullanım varsayılan). |
| Yedekleme | JSON yedek indirme; geri yüklemeden önce kontrol (CRC, biçim, sürüm, başka cihaz uyarısı, atlanacak kayıtlar), cihazda onay, mevcut verinin `/data/backup_prev.json` olarak saklanması, yeniden başlatma. |
| Güncelleme | `.bin` yükleme (aşağıda). |
| Cihaz | Ekran görüntüsü (240×240 BMP), yeniden başlatma, fabrika ayarları. |
| Bildirimler | Son 20 bildirim, arama ve seviye filtresi; izin verilirse uyarı ve kritik bildirimler tarayıcı bildirimi olarak gelir. |
| Geçmiş | Yönetim işlemleri, arama, CSV / JSON dışa aktarma. |

Tema: tarayıcının açık/koyu tercihine uyar, sağ üstteki düğmeyle değiştirilir. Dil: TR/EN düğmesi.

## Yazılım güncellemesi (OTA)

1. `idf.py build` → `firmware/build/kanguru_fridge_buddy.bin`.
2. Panel › Güncelleme › dosyayı seç › **Yükle** › cihazda 2 sn basılı tut.
3. Cihazda Kanguru, ilerleme çubuğu, yüzde ve aşama görünür. Bitince cihaz yeniden başlar.

Kontroller:

- Pil en az %50 veya USB gücü (spesifikasyon 16.6; yüzde voltajdan tahmin edildiği için kalibrasyon bekliyor).
- Dosya bir ESP32 imajı mı, proje adı `kanguru_fridge_buddy` mı, çip ESP32-S3 mü: yazmaya başlamadan önce.
- `esp_ota_end()` imajın SHA-256 özetini doğrular; bozuk dosya kurulmaz.
- Geri dönüş: yeni yazılım açıldıktan sonra 60 saniye sorunsuz çalışmazsa (yeniden başlama, çökme) bootloader önceki bölüme döner (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`).

### İmza doğrulaması (yapılacak)

Spesifikasyon 16.5 imzalı güncelleme istiyor. ESP-IDF bunu secure boot olmadan da yapabiliyor, ama bir imza anahtarı gerekiyor ve anahtar **asla** depoya girmemeli. Önerilen kurulum (V1 yayınından önce):

```
espsecure.py generate_signing_key --version 2 secure_boot_signing_key.pem   # depo dışında sakla
idf.py menuconfig
  Security features
    [*] Require signed app images
    Signing: RSA (version 2)
    [*] Sign binaries during build  -> anahtar dosyasının yolu
```

Bu açıldıktan sonra imzasız veya başka anahtarla imzalanmış `.bin` dosyaları `esp_ota_set_boot_partition()` aşamasında reddedilir. `.gitignore` anahtar dosyalarını zaten dışarıda bırakıyor. Anahtar kaybolursa yeni yazılım ancak USB ile yüklenebilir; yedeğini güvenli bir yerde tut.

## sdkconfig notu

`sdkconfig.defaults` iki yeni değer içeriyor; mevcut bir `sdkconfig` bunları kendiliğinden almaz:

```
CONFIG_LV_USE_SNAPSHOT=y          # ekran görüntüsü için
CONFIG_HTTPD_MAX_REQ_HDR_LEN=1024 # tarayıcıların uzun başlıkları için
```

`idf.py menuconfig` ile (Component config › LVGL › Others › Snapshot; Component config › HTTP Server › Max HTTP Request Header Length) açılabilir. Snapshot kapalıyken panel ekran görüntüsü için bunu söyleyen bir hata döner, geri kalan her şey çalışır.

## API

Tümü JSON. Panel bu uçları kullanır; başka bir araçtan da çağrılabilir.

| Uç | Açıklama |
| --- | --- |
| `GET /api/info`, `/api/health`, `/api/perf` | Durum |
| `GET/POST /api/settings` | Ayarlar (POST kısmi: yalnızca gönderilen alanlar) |
| `GET/POST /api/keys` | `{"id":"weather","key":"...","base":"https://..."}`; `"key":""` siler |
| `GET /api/wifi/scan`, `GET /api/wifi/status`, `POST /api/wifi` | Wi-Fi |
| `POST /api/confirm {"action":"ota|restore|factory"}` → `{"id":N}`; `GET /api/confirm?id=N` | Cihaz onayı |
| `GET /api/backup`, `POST /api/restore/check`, `POST /api/restore?token=N` | Yedek |
| `POST /api/ota?token=N` (gövde: .bin) | Güncelleme |
| `POST /api/factory?token=N`, `POST /api/restart` | Cihaz |
| `GET /api/screenshot.bmp`, `/api/notifications`, `/api/history?format=json|csv` | Diğer |
