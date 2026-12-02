# Firmware

## Aşama 6–7: Altın, döviz, haberler, Wi-Fi analiz, su terazisi

Bütün internet verileri (hava, altın/döviz, haberler) artık tek bir zamanlayıcıda (`kfb_feed`): güncellenmesi gerekenler aynı kısa Wi-Fi oturumunda birlikte alınır. Yüklenirken dönen halka yerine zıplayan Kanguru başı görünür (spesifikasyon 4.6). Ekran görüntüleri: `docs/images/phase67_screens.png`.

| Kontrol | Nasıl | Beklenen |
| --- | --- | --- |
| Altın | Menü → Altın; konsolda `market` | Gram, çeyrek, yarım, Cumhuriyet: alış (gri) ve satış (beyaz), günlük değişim; üstte kaynağın güncelleme saati |
| Döviz | Menü → Döviz | USD/TRY, EUR/TRY, GBP/TRY alış/satış (4 basamak) |
| Yenileme | Altın/Döviz/Haberler'de aşağı kaydır | "Güncelleniyor…", sonra kısa "Veriler güncellendi" |
| İlk açılış (önbellek yokken) | Uygulamayı ilk kez aç | Ortada zıplayan Kanguru ve "Fiyatlar alınıyor…" |
| Haberler | Menü → Haberler; `news` | En yeni üstte; başlık, kaynak (AA / BBC Türkçe) ve saat; parmakla kaydırılır; listenin en üstündeyken aşağı çekmek yeniler |
| Wi-Fi analiz | Menü → Wi-Fi analiz | "Bağlanıyor…" → "Bağlı"; SSID, büyük RSSI (dBm), çubuklar ve İyi/Orta/Zayıf; kanal, IP, ağ geçidi, MAC. RSSI her saniye güncellenir |
| Ağ taraması | Wi-Fi analizde yukarı kaydır | "Taranıyor…", sonra en güçlüden zayıfa ağlar; kendi ağın turkuaz; aşağı kaydırma yeniden tarar |
| Wi-Fi kendiliğinden kapanır | Wi-Fi analizi kapat veya 3 dk bekle | Oturum kapanır ("Ölçüm durdu", "Yeniden ölç" düğmesi) |
| Su terazisi (dikey) | Cihaz buzdolabında / dik dururken aç | Ortada açı, ekranın kenar işaretlerine göre dönen çizgi, altta tüp ve kabarcık; 0,3°'den azsa turkuaz |
| Su terazisi (yatay) | Masaya sırtüstü koy | Halkalar içinde kabarcık, X ve Y açısı |
| Yön kontrolü | Dik dururken sağ kenarı hafifçe aşağı bastır | Açı artı (+) olmalı, tüpteki kabarcık sola (yüksek tarafa) gitmeli. Ters ise `level raw` çıktısını gönder |
| Sıfırlama | "Sıfırla"ya basılı tut | "Sıfırlandı"; o konum 0,0° olur. `level reset` kalibrasyonu siler |
| Titreşim | Cihazı salla | "Titreşim: bekleyin", değer donar |

Konsol: `market [update|url <https://...>|url default]`, `news [update|src <0-3> <ad> <https://...>|src <0-3> off]`, `level [raw|reset]`.

## Aşama 5: Hava durumu

Kaynak Open-Meteo (anahtarsız, ticari olmayan kullanım). Varsayılan konum Hatay / Erzin. Ekran görüntüleri: `docs/images/phase5_screens.png`.

| Kontrol | Nasıl | Beklenen |
| --- | --- | --- |
| İlk veri | Açılıştan ~15 sn sonra `weather` | "data: Erzin, 0 min old", anlık değerler ve 5 gün |
| Uygulama | Menü → Hava durumu | Üstte "Erzin · x dk önce"; ikon, sıcaklık, durum, hissedilen, en yüksek/düşük, nem, rüzgar, yağış |
| Sayfalar | Yukarı kaydır (iki kez) | 5 günlük tahmin (bugün turkuaz), sonra ayrıntılar (hamle, basınç, UV, gün doğumu/batımı) |
| Elle yenileme | İlk sayfada aşağı kaydır | İkonun yerinde zıplayan Kanguru, "Güncelleniyor…"; bitince kısa "Veriler güncellendi" kartı (ana ekrandaki Kanguru tepki vermez) |
| Konum listesi | Ayrıntılar → "Erzin ›" → çevir → ✓ | Seçilen il için veri gelir; yeniden başlatınca konum korunur |
| IP konumu | Ayrıntılar → "Erzin ›" → "IP ile" | "Konum aranıyor…", sonra şehir adı "(IP)" ile; bulunamazsa altta amber uyarı |
| Konsol | `weather cities`, `weather loc 51`, `weather loc set 36.95 36.20 Erzin`, `weather loc 0` | Konum değişir, veri yenilenir |
| Çevrimdışı | Hızlı ayarlardan Wi-Fi kapat, uygulamayı aç | Son veriler görünür; üstte amber "Wi-Fi kapalı · x dk önce" |
| Yeniden başlatma (internetsiz) | Wi-Fi kapalıyken `reboot` | Önbellekteki veri hemen görünür (LittleFS `/data/wx.bin`) |
| Hata davranışı | Modemi kapat, `weather update` 3 kez (her biri 30 sn arayla) | İlk hatada bildirim yok, uygulamada amber "güncellenemedi"; 3. hatada tek bir küçük kart; sonra tekrar etmez |

Arka planda veri 60 dakikadan eskiyse kendiliğinden yenilenir; uygulama açılınca 20 dakikadan eskiyse. Kullanıcıya güncelleme aralığı ayarı yok (spesifikasyon).

## Aşama 4: Zaman uygulamaları

Menüdeki Saat, Dünya saati, Takvim ve Zaman araçları artık gerçek uygulamalar. Ekran görüntüleri: `docs/images/phase4_screens.png` (bilgisayarda LVGL ile çizildi, `tools/preview/screens`).

| Kontrol | Nasıl | Beklenen |
| --- | --- | --- |
| Saat | Menü → Saat | Büyük saat, saniye halkası kenarda dolar, tarih ve hafta numarası |
| Dünya saati | Menü → Dünya saati; konsolda `world` | İstanbul, Londra, New York, Tokyo, Dubai; fark ve gün (Dün/Bugün/Yarın) doğru. Yaz saatinde " · yaz" |
| Takvim | Menü → Takvim | Bu ay, bugün turkuaz daire; resmî tatiller amber, arife soluk amber, dini/önemli günlerde köşede nokta |
| Ay değiştirme | Takvimde yukarı / aşağı kaydır, başlığa dokun | Sonraki / önceki ay; başlık bugüne döner. Sola/sağa kaydırma favorilerde gezmeye devam eder |
| Gün bilgisi | Bir güne dokun | Alt satırda o günün adı ("27 May · Kurban Bayramı 1. gün"); tekrar dokununca sıradaki özel gün |
| Özel günler listesi | `cal 2026`, `cal 2027 3` | Yıl/ay için tüm özel günler; Diyanet listesiyle karşılaştır |
| Kronometre | Zaman araçları; ▶, Tur, ⏸, ↻ | Süre akar, turlar kaydedilir (en fazla 20), son tur altta. `timer` hepsini listeler |
| Geri sayım | Yukarı kaydır; −/+ (basılı tutunca hızlı) veya 1/5/10/25 dk; ▶ | Halka azalır; ⏸ duraklatır, ✕ iptal eder |
| Pomodoro | Bir daha yukarı kaydır; süreleri −/+ ile ayarla; ▶ | Çalışma (turkuaz) ve mola (amber) sırayla, tur sayısı; süreler yeniden başlatınca korunur |
| Bildirim | `timer cd 10`, ekranı açık bırak | 10 sn sonra üstten "Süre doldu" kartı iner, 8 sn sonra kalkar veya dokununca kapanır; ana ekrandaki Kanguru şaşırıp zıplar |
| Ekran kapalıyken | `timer cd 10`, hemen `lcd sleep`, 20 sn bekle, `timer`, sonra `lcd wake` | `timer`: "DONE, 1 queued, screen OFF" (ekran açılmadı); `lcd wake` sonrası kart görünür |
| Uykuda çalışma | `timer cd 20`, hemen `sleep 40 timer` | Cihaz 20. saniyede uyanmaz, 40 sn uyur; uyanınca `timer` "DONE", bildirim kartı görünür |
| Sayaç doğruluğu | `timer sw start`, 10 dk sonra `timer` | Telefon kronometresiyle fark < 1 sn |

Zamanlayıcılar RAM'de tutulur: yeniden başlatma onları sıfırlar (yalnızca geri sayım süresi ve pomodoro ayarları kalır). Ayrı alarm ve ses yok.

Donanımsız birim testleri (saat dilimleri, bayram tablosu, zamanlayıcı mantığı, hava/altın/döviz/haber ayrıştırıcıları, su terazisi hesabı; AddressSanitizer ile): `tests/host/run.sh`.

## Aşama 3: Navigasyon

| Kontrol | Nasıl | Beklenen |
| --- | --- | --- |
| Menü | Ana ekranda yukarı kaydır | Uygulama menüsü alttan gelir; ortada büyük ikon, yanlarda küçükler |
| Menüde gezinme | Sola/sağa kaydır, yan ikona dokun | Menü döner, sonda başa sarar (12 uygulama) |
| Uygulama açma | Ortadaki ikona dokun | İkon büyür, uygulama (ya da "Yakında" ekranı) açılır |
| Geri | Sol kenardan sağa kaydır | Menüye döner |
| Ana ekran | Alt kenardan yukarı kaydır / menüde aşağı kaydır | Ana ekran |
| Favoriler | Ana ekranda sola kaydır | Saat → Hava durumu → Zaman araçları → ana ekran (halka) |
| Favori ekle/çıkar | Menüde ortadaki ikona uzun bas | "✓ Favori" yazısı görünür/kaybolur |
| Hızlı ayarlar | Üst kenardan aşağı kaydır | Kart iner; Wi-Fi, Tasarruf, parlaklık çalışır; yukarı kaydırınca kapanır |
| Dokunma hassasiyeti | `nav open touchcal`, 5 hedefe dokun | Ekranda ve logda ortalama / en kötü hata (hedef: ±5 px) |
| Hareket kaydı | `nav log on` | Her hareketin adı, başladığı kenar ve koordinatları konsola yazılır |

Bir hareket yanlış algılanıyorsa `nav log on` çıktısını gönder: eşikler (`kfb_gesture.h`) buna göre ayarlanır.

## Aşama 2: Ana ekran ve Kanguru

Açılışta ana ekran gelir: üstte Wi-Fi ve pil, büyük saat, tarih, ortada Kanguru.

| Kontrol | Nasıl | Beklenen |
| --- | --- | --- |
| Türkçe karakterler | Ekrandaki tarih | "19 Kasım Perşembe" gibi; ç ğ ı İ ö ş ü düzgün |
| Saat | Wi-Fi bilgisi kayıtlıysa açılıştan birkaç saniye sonra | Saat ve tarih geliyor; Wi-Fi simgesi turkuaz |
| Saat (internetsiz) | `time set 2026-11-19 14:30` | Saat hemen değişiyor |
| Duygular | `kanguru mood happy` … `curious`, sonra `kanguru mood auto` | Altısı da `docs/images/kanguru_moods.png` ile benzer |
| Canlılık | Ekranı 30 sn izle | Göz kırpma, sağa sola bakma, kuyruk sallama, kulak seğirmesi |
| Dokunma | Kanguru'ya kısa dokun / basılı tut | Zıplama + yanak kızarması / şaşırma + iki zıplama |
| Dil | `lang en`, `lang tr` | Tarih ve yüzde biçimi değişiyor (`87%` / `%87`) |
| Performans | `tasks` (ana ekranda) | Core 1 yükü makul; `kanguru` komutu animasyon FPS'ini gösterir |
| Test ekranı | `ui test`, `ui home` | Aşama 1 ekranı hâlâ çalışıyor |

Wi-Fi simgesinin rengi: turkuaz = son saat eşitlemesi başarılı, amber = başarısız, gri = henüz denenmedi, soluk = Wi-Fi bilgisi yok.
Pil yüzdesi genel bir LiPo eğrisinden hesaplanır ve geçicidir; pil takılı değilken anlamsız bir değer gösterebilir.

# Aşama 1: Donanım doğrulama

Bu firmware henüz ürün değildir. Kartın her parçasının çalıştığını kanıtlamak ve gerçek ölçümleri almak için yazılmış bir test firmware'idir. Ekranda canlı bir test ekranı gösterir; testler seri konsoldaki komutlarla yapılır.

## Gerekenler

- ESP-IDF 5.4 (5.3 ve üstü çalışır), VS Code + ESP-IDF eklentisi
- Waveshare ESP32-S3-Touch-LCD-1.28, USB-C kablo
- 3,7 V LiPo pil (batarya testleri için)
- Multimetre: pil voltajı ve uyku akımı için (akım ölçümünde pile seri bağlanır)

## Derleme ve yükleme

```bash
cd firmware
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

İlk derlemede bileşenler (LVGL, ekran ve dokunmatik sürücüleri, LittleFS) internetten indirilir ve `dependencies.lock` oluşur. Bu dosya depoya eklenmelidir; böylece herkes aynı sürümlerle derler.

`esp_lvgl_port` bilerek 2.4.0 sürümüne sabitlidir: daha yeni sürümler LVGL 9.3+ ister. Bu sabitlemeyi yalnızca LVGL yükseltmesiyle birlikte değiştir.

Kart yükleme moduna girmezse: BOOT tuşunu basılı tut, RESET'e bir kez bas, BOOT'u bırak.

Port: Windows'ta `COMx`, Linux'ta `/dev/ttyUSB0` veya `/dev/ttyACM0`, macOS'ta `/dev/cu.usbserial-*`. Konsol hızı 115200.

## Ekranda ne görmelisin

- Kenarda turkuaz bir halka. Halka ekranın kenarına eşit uzaklıktaysa panel ortalanmıştır.
- Üstte soldan sağa **kırmızı, yeşil, mavi** üç nokta.
- Ortada seri numarası, pil voltajı, IMU açıları, dokunma koordinatı, Wi-Fi ve saat.
- Ekrana dokununca parmağın altında beyaz bir nokta.
- Altta FPS değeri.

Ekran yanlışsa `idf.py menuconfig` → **KFB Display** menüsünü aç:

| Belirti | Ayar |
| --- | --- |
| Kırmızı ve mavi yer değiştirmiş | `Panel colour order is BGR` |
| Siyah zemin beyaz görünüyor | `Invert panel colours` |
| Görüntü aynalanmış | `Mirror X` / `Mirror Y` |
| Görüntüde parazit (80 MHz'te) | `LCD SPI clock` değerini düşür |

Dokunma noktası parmağın altında değilse: **KFB Touch** menüsündeki swap/mirror ayarları.

## Kabul testleri

Her görev için konsolda ilgili komutu çalıştır, sonucu `tests/hardware/phase1.md` dosyasına yaz. Komutların tam listesi için konsolda `help` yaz.

| # | Görev | Komut | Kabul ölçütü |
| --- | --- | --- | --- |
| 1 | Proje iskeleti | `idf.py build`, `idf.py size` | Temiz derleme; boyut raporu kaydedildi |
| 2 | Pinler ve veri yolları | `i2c` (tararken ekrana dokun) | 0x15 ve 0x6B (veya 0x6A) görünür |
| 3 | Ekran ve LVGL | `lcd anim on`, sonra `lcd fps` | 120×120 kare hareket ederken en az 24 FPS; renk sırası doğru |
| 4 | Dokunmatik | `touch 20` | Dört kenarda ve merkezde ±5 piksel; uzun beklemeden sonraki ilk dokunuş kaybolmuyor |
| 5 | IMU | `imu probe`, `imu`, `imu edges` | INT1/INT2 pinleri kesinleşti; düz zeminde roll ve pitch yaklaşık 0 |
| 6 | Batarya | `bat`, `bat cal <mV>`, `bat log on` | Multimetreyle fark ±30 mV; tam doludan kapanmaya kadar bir log |
| 7 | Depolama ve kimlik | `id`, `fs stress 500` + güç kesme, `fs check` | Seri numarası yeniden başlatmada aynı; 20 güç kesmesinde dosya hep sağlam |
| 8 | Wi-Fi ve saat | `wifi scan`, `wifi set "<ağ>" "<şifre>"`, `wifi show`, `wifi test`, `wifi loop 50` | Bağlan-al-kapat çalışıyor; 50 döngüde dahili heap sabit |
| 9 | Teşhis | `tasks`, `heap`, `id` | Çekirdek başına CPU yükü görünüyor |
| 10 | Uyku ve ölçüm raporu | `sleep 20 timer`, `sleep 20`, `sleep boot 120` + ampermetre | Zamanlayıcıyla ve dokunarak uyanıyor; uyku ve aktif akım, heap, FPS, boyut rapora yazıldı |

### Test notları

- **Wi-Fi bağlanmıyorsa:** Önce `wifi scan` ile ağın listede, 2.4 GHz kanalda ve hangi güvenlikle (WPA2, WPA2/WPA3) göründüğüne bak. `wifi show` kayıtlı şifrenin karakter sayısını gösterir; gerçek şifreyle karşılaştır. `wifi test` başarısız olursa reason kodunu ve açıklamasını yazar. 15 veya 204 neredeyse her zaman yanlış şifredir. 2 veya 202, WPA3 uyumsuzluğudur; firmware bu durumda kendiliğinden WPA2-only dener. Şifrede boşluk, `"` veya `\` varsa konsol bunları bozabilir: şifreyi çift tırnak içinde yaz, `\` yerine `\\` kullan.
- **Reason 2 (AUTH_EXPIRE):** Router ilk kimlik doğrulama çerçevesine hiç yanıt vermiyor; şifre aşamasına gelinmemiş demektir. Bu kartta neden yüksek gönderim gücüydü; firmware bu yüzden 8,5 dBm kullanır (`KFB_WIFI_TX_QDBM`). Yine olursa `wifi show` ile TX gücünü kontrol et, sonra `wifi mac test` + `wifi test` ile MAC engelini ele.
- **IMU kesmeleri:** `imu edges` sonucunda GPIO3'te saniyede ~110-125 darbe normaldir: QMI8658 her yeni ölçümde INT2'ye (GPIO3) "veri hazır" darbesi gönderir, cihaz hareketsizken de. INT1'e (GPIO4) henüz olay atanmadı, 0 beklenir. Hareketle uyandırma INT1'e sonraki aşamada atanacak.
- **IMU pinleri:** Şema INT1 = GPIO4, INT2 = GPIO3 diyor; ürün promptu tersini söylüyordu. `imu probe` her kesme çıkışını tek tek açıp hangi pini sürdüğünü ölçer. Sonuç `board_pins.h` ile uyuşmazsa yalnızca o dosyadaki iki satır değişir.
- **CST816S uykusu:** Dokunmatik çip boşta kendi uykusuna girer ve I2C'ye yanıt vermez. Bu bir hata değildir; `i2c` taraması sırasında ekrana dokunmak gerekir.
- **Pil kalibrasyonu:** Multimetreyle pil konnektöründeki voltajı ölç, `bat cal 3987` gibi gir. Düzeltme NVS'ye kaydedilir.
- **Güç kesme testi:** `fs stress 500` çalışırken USB'yi ve pili çek, tekrar tak. Açılış logunda `stress file intact` görmelisin. 20 kez tekrarla.
- **Uyku testi sırası:** Önce `sleep 20 timer` (yalnızca zamanlayıcı), sonra `sleep 20` (zamanlayıcı veya dokunma). Her test 4 adım yazar; `[4/4]` görünmeli. Kart takılırsa RESET'e bas: açılışta `previous sleep test ...` satırı hangi adımda kaldığını söyler. O satırı bana gönder.
- **Uyku akımı:** Konsol USB üzerinden çalışır ve USB'yi çıkarmak kartı yeniden başlatabilir. Bu yüzden test bir sonraki açılışa kurulur: USB takılıyken `sleep boot 120` yaz. Sonra USB'yi çıkar, pili multimetre (mA kademesi) üzerinden bağla. Kart açılır, 15 saniye normal çalışır (aktif akımı oku), ardından 120 saniye light sleep'e girer (uyku akımını oku). Ekrana dokunmak uykuyu erken bitirir.
- **Şarj tahmini:** Durum satırında `(rising)` görünmesi deneme amaçlıdır; şarj bilgisi kartta bir GPIO'ya bağlı değildir.

## Yapı

```text
firmware/
├── main/                  app_main, test ekranı, konsol komutları
└── components/
    ├── kfb_core/          olay yolu (kfb_bus), paylaşılan durum, açılış sağlığı
    ├── kfb_hardware/      board_pins.h, I2C ve SPI veri yolları
    ├── kfb_display/       GC9A01 + LVGL portu, arka ışık, ekran uykusu
    ├── kfb_touch/         CST816S, INT ile kapılı okuma, LVGL girişi, hareket tanıma
    ├── kfb_sensors/       QMI8658 IMU, batarya ADC
    ├── kfb_storage/       NVS, LittleFS, atomik yazma, seri numarası
    ├── kfb_network/       Wi-Fi oturumu (kilitli), NTP, saat servisi, HTTPS GET
    ├── kfb_diagnostics/   seri konsol, CPU ve heap ölçümü
    ├── kfb_ui/            tema renkleri, fontlar (Türkçe), TR/EN dil dosyaları
    ├── kfb_animations/    kare saati: tüm animasyonlar tek hızda, güç profiline göre
    ├── kfb_kanguru/       Kanguru karakteri, duygular, tepkiler
    ├── kfb_navigation/    uygulama kaydı, favoriler, ikonlar, menü, hızlı ayarlar, geçişler, bildirimler
    ├── kfb_time/          dünya saati dilimleri, resmî/dini/önemli günler (çevrimdışı)
    ├── kfb_timers/        kronometre, geri sayım, pomodoro servisi (uykuda da sayar)
    ├── kfb_feed/          internet verileri için ortak zamanlayıcı (tek Wi-Fi oturumu, geri çekilme, uyarılar)
    ├── kfb_weather/       hava durumu servisi, Open-Meteo ayrıştırıcı, önbellek, konum, il listesi
    ├── kfb_market/        altın ve döviz (Truncgil), önbellek
    ├── kfb_news/          RSS/Atom ayrıştırıcı, haber önbelleği
    └── apps/
        ├── kfb_app_home/      ana ekran
        ├── kfb_app_time/      Saat, Dünya saati, Takvim, Zaman araçları
        ├── kfb_app_weather/   Hava durumu
        ├── kfb_app_market/    Altın, Döviz
        ├── kfb_app_news/      Haberler
        ├── kfb_app_tools/     Wi-Fi analiz, Su terazisi
        ├── kfb_app_stubs/     menü sırası + henüz yazılmamış uygulamaların "Yakında" ekranları
        └── kfb_app_touchcal/  dokunma hassasiyeti testi (gizli)
```

Wi-Fi şifresi ve API anahtarları kaynak kodda bulunmaz; çalışma zamanında NVS'ye girilir.
