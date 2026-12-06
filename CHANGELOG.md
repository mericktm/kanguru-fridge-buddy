# Changelog

Sürüm biçimi: SemVer + build numarası (`1.2.0+build.15`).

## 1.0.1 — Saat kayması düzeltmesi

- **Saat ileri/geri kayıyordu (ör. birkaç günde ~20 dk).** Ekran kapalıyken çip hafif uykuda ve saat dahili RTC osilatörüyle ilerliyor; bu osilatör sıcaklığa göre kayar. İnternetten saat eşitleme 12 saatte bir planlanmıştı ama bekleme FreeRTOS tik'iyle sayılıyordu ve tik'ler hafif uykuda durduğu için eşitleme günlerce gecikebiliyordu.
  - Zaman servisi artık `esp_timer` ile planlanıyor (uykuda da doğru sayar) ve 3 saatte bir eşitliyor; ekran uzun bir aradan sonra açılınca 10 saniye içinde eşitler.
  - Veri güncellemeleri (hava durumu, haberler…) için zaten internete bağlanılmışsa ve son eşitleme 1 saatten eskiyse saat de o sırada düzeltilir.
- CI: ESP-IDF 5.5.6; host testleri `bash` ile çalıştırılıyor.
- Kasa dosyaları: `hardware/case/`.

## 1.0.0 — İlk kararlı sürüm

İlk herkese açık sürüm. 0.12.2'ye göre yeni özellik yok; yayın hazırlığı:

- **İmzalı güncellemeler (resmî sürümler):** `firmware/sdkconfig.release` ile derlenen yazılım, panelden yalnızca aynı anahtarla imzalanmış yazılımı kabul eder (ESP-IDF "signed apps without hardware secure boot", RSA-3072; eFuse'a dokunmaz, USB ile yükleme her zaman çalışır). İmzasız dosyada panel "not signed with this device's key" der. Düz `idf.py build` eskisi gibi imzasızdır. Panel › Cihaz bilgisi: "İmzalı güncelleme: açık/kapalı". Anahtar depoda yok (`.gitignore`: `*.pem`).
- Panel: "Panel kapanmasına" yerine "Kullanılmazsa kapanır" (sayaç kullanılmadan geçen süreyi sayar).
- Belgeler: `docs/install.md` (hazır dosyayla ya da kaynaktan kurulum, ilk açılış, güncelleme), `docs/release.md` (anahtar, imzalı derleme, tek parça dosya, yayın), `docs/limitations.md`; README yenilendi; yeni ekranlar `docs/images/v1_new_screens.png`.
- CI: ESP-IDF v5.5.
- Aşama 10 test özeti: `tests/hardware/phase10.md`.

## 0.12.2+build.33 — Dolu pil %100

- Yüzde eğrisi dinlenen pil içindi; cihaz kendi yükü altında daha düşük okuyor: tam dolu pil, kablo çıkınca %85–87 görünüyordu (2026-12-01).
- Dolu şarjdan çıkarıldıktan 10 dk sonra eğrinin verdiği yüzde öğreniliyor (`kfb_cfg/pct_top`, 75–99) ve bundan sonra %100 sayılıyor; aradaki değerler orantılı (`kfb_pct_scale`, 0 yine 0). Bir sonraki dolu şarjda yeniden öğrenilir.
- Host testleri: ölçeklendirme.

## 0.12.1+build.32 — Doluyken çıkarılan USB

- 2026-12-01: kalibrasyon kendiliğinden yapıldı (4,12 V, "calibrated"), ✓ göründü; ama doluyken çıkarılan kablo 2 dk sonra hâlâ "USB var" gösteriyordu. Şarj entegresi boştayken çıkarmak voltajda adım yaratmıyor.
- Yeni kural: "dolu" durumdayken yumuşatılmış voltaj dolu anındaki tepenin 60 mV altında 30 sn kalırsa pilde sayılır (USB'de dolu pil tepede kalır, pilde yük altında hemen düşer). Bir şarj cihazı dolu pili takılıyken o kadar düşürürse bir sonraki takviye şarjın adımı USB'yi geri getirir; arada güvenli taraf (koruma açık).
- Doluyken ve USB takılıyken yüzde 100 gösterilir.
- Host testleri: doluyken boşta çıkarma (2 dk'da −80 mV) 3 dk içinde bulunuyor; doluyken takılı ve sabit: USB kalıyor.

## 0.12.0+build.31 — Pil kalibrasyonu, "dolu" algılaması

- Ölçüm (2026-11-30 14:15–15:55): USB takılıyken okuma 4097 mV'ta tepe yapıp takılıyken 4005 mV'a indi; şarj entegresi (4,2 V) durmuştu. Bu kartın ADC'si ~100 mV düşük okuyor: %100 ve ✓ hiç görünmüyordu.
- Yeni "dolu" kuralı: USB takılıyken, 4,0 V üstünde 20 dk yeni tepe yoksa (şarj bitti ya da 4,2 V'ta duruyor) dolu.
- Kalibrasyon: ilk "dolu"da tepe değeri 4,2 V kabul edilir, fark (−60…+150 mV) NVS'ye yazılır (`kfb_cfg/bat_cal`) ve tüm okumalara eklenir: yüzde, koruma eşikleri, koruma uykusundan dönüş. Sonraki dolumlarda ≥ 15 mV farkta ortalaması alınır.
- Konsol `power cal` (göster), `power cal <mV>` (multimetreyle ölçülen voltajla elle), `power cal reset`. Panel sağlığında "calibrated / not calibrated yet".
- Panel: geçersiz haber kaynağı artık sessizce yok sayılmıyor; hangi satırın neden kaydedilmediği gösteriliyor.
- Host testleri: 2026-11-30 ölçümüyle plato, yavaş şarjda yanlış "dolu" olmaması, düşükte takılı kalma, kalibrasyon sınırları.

## 0.11.0+build.30 — Ezan vakitleri, ekran süresi

- Yeni uygulama **Ezan Vakitleri** (menüde Takvim'den sonra): hava durumu konumu için günün altı vakti, sıradaki vakit ve kalan süre, hicri tarih. Kaynak AlAdhan yöntem 13 (Diyanet), iki aylık önbellek. `kfb_prayer` bileşeni, host testi `test_prayer`.
- **Ekran süresi** ayarı (cihaz Ayarlar'ı ve panel): 15 sn – 10 dk ya da Hiç; "Hiç" yalnızca USB'de, pilde 5 dk. Yedeğe dahil (`kfb_cfg/scr_off`). Host testleri.
- cJSON düğümleri artık PSRAM'de (`cJSON_InitHooks`): büyük JSON'lar (aylık takvim, hava tahmini) iç RAM'i yemiyor.
- Belge: `docs/stocks-and-run.md` (ezan ve ekran süresi bölümleri, testler 8–11).

## 0.10.0+build.29 — Borsa ve Kanguru Koşusu

- Yeni uygulama **Borsa** (menüde Döviz'den sonra): yönetim panelinden seçilen en fazla 3 Borsa İstanbul hissesi; son fiyat, günlük değişim ve günün 15 dakikalık çizgisi. Fiyatlar gecikmeli. Kaynak varsayılan olarak anahtarsız Yahoo Finance (resmî değil); oanor.com anahtarı panelden girilirse o kullanılır. Seans saatine göre yenileme, çevrimdışı önbellek. `kfb_stocks` bileşeni, host testi `test_stocks`.
- Yeni uygulama **Kanguru Koşusu** (menüde Karar'dan sonra): dokununca zıplayan, basılı tutunca uzun zıplayan Kanguru; kaya ve çalılar, artan hız, en iyi puan. Oyun mantığı host testli (`test_run`: zıplama yükseklikleri, çarpışma, basit bir oyuncunun 3 dk hayatta kalması).
- Panel › Ayarlar'a "Borsa hisseleri" kartı; API anahtarlarına isteğe bağlı "Borsa" yuvası. Yedeğe hisse listesi ve oyun rekoru eklendi (anahtar değil).
- Konsol: `stocks`, `stocks set ...`, `stocks now`.
- `kfb_http_get_hdr`: tek ek başlıkla GET (API anahtarı başlığı; loglanmaz).
- Önizleme: `stocks`, `stocks_none`, `run_*` ekranları.
- Belge: `docs/stocks-and-run.md`.

## 0.9.11+build.28 — uzun süreli kayıt uykuda da yazıyor

- 2026-11-30 gece testinde (açılış 17, 11,5 saat kesintisiz) 01:32 ile 12:20 arasında kayıt satırı yok. Sebep: kayıt görevi 10 dakikayı FreeRTOS tik'iyle bekliyordu; ekran kapalı ve tasarruf uykusundayken tik sayacı duruyor, cihaz 15 dakikada bir yalnızca ~1,5 sn uyanıyor. 10 dakikalık bekleme saatlerce sürüyordu.
- Kayıt artık gerçek zamana (esp_timer) bakıyor ve her kısa uyanışta kontrol ediyor; yazarken cihazı birkaç saniye uyanık tutuyor, ekranı açmadan (`kfb_power_stay_awake_for`).
- Kayda üç sütun eklendi: `bat_mv` (yumuşatılmış pil voltajı), `bat_pct` (gösterilen %), `usb` (tahmin). Panelde uzun süreli kayıt kartında pil yüzdesi grafiği (turkuaz pilde, turuncu USB); pil ömrü ölçümü için.

## 0.9.10+build.27 — veri hatalarını ayırt etmek için

- Konsol `feeds`: her veri kaynağı için art arda hata sayısı, son hata, son başarılı güncelleme ve son deneme ne kadar önce; açılıştan beri toplamlar ve Wi-Fi / saat yüzünden hiç başlayamayan tur sayısı (`kfb_feed_no_session`).
- Uzun süreli kayıt (2026-11-29, açılış 14) bir akşamda 25 veri hatası gösterdi; bunların Wi-Fi'dan mı, bir kaynaktan mı geldiği bu komutla görülecek.

## 0.9.9+build.26 — USB / şarj, pil voltajından

- Pil bağlıyken CH343P'nin RX hattı USB çıkarılsa da yüksek kalıyor (ölçüldü): cihaz kendini sürekli "USB'de, şarj oluyor" sanıyor, pil koruması ve tasarruf uykusu çalışmıyordu. Kartta VBUS veya şarj durumu hattı yok.
- USB artık pil voltajındaki ani adımdan anlaşılıyor (1200 mAh ile ölçüm: takınca ~+130 mV, çıkarınca −80…−130 mV; Wi-Fi ve ekran < 30 mV). Hızlı (~3 sn) ve yavaş (~60 sn) ortalama farkı 3 sn boyunca ≥ 55 mV ise takıldı / çıkarıldı. Şarj entegresi boştayken (dolu) çıkarılırsa adım olmaz: voltaj, takıldığından beri en yüksek değerin 200 mV altına inince "pilde" sayılır. RX hattı düşükse kesin USB yok.
- Açılışta pil varsa "pilde" kabul edilir (koruma açık); USB takılı açılırsa şimşek bir sonraki adımda (takıp çıkarınca) görünür.
- Ekran kapalı ve uykudayken takılırsa en geç bir sonraki uyanışta (≤ 15 dk) ya da ekrana dokununca algılanır.
- Koruma uykusundan dönüş yalnızca voltaja bakar (≥ 3,45 V).
- Host testleri ölçülen verilerle: takma/çıkarma, Wi-Fi düşüşü, boşta şarj entegresiyle çıkarma, dolu döngüsü.

## 0.9.8+build.25 — Pil yüzdesi sabit, "dolu" kalıcı

- Ana ekran ve hızlı panel pil yüzdesini her saniyenin tek ölçümünden hesaplıyordu; Wi-Fi ve ekran yükü voltajı oynattığı için sayı zıplıyordu. Artık hepsi `kfb_power`'ın yumuşatılmış değerini kullanıyor (`kfb_status.bat_pct`).
- Gösterilen yüzde yalnızca beklenen yönde ilerler: pilde aşağı, şarjda yukarı. Ters yöne gitmesi için 4 puanlık fark gerekir (`kfb_pct_shown`). Fiş takılıp çıkarıldıktan sonraki 60 sn serbest (voltaj oturuyor).
- Ana ekranda şarj olurken pil simgesinin önünde şimşek.
- "Dolu" tahmini, USB takılı kaldıkça kalıcı: şarj entegresi durup pil 4,05–4,1 V'a inince yeniden doldurur; bu döngü artık "şarj oluyor ↔ dolu" diye gidip gelmiyor. Yalnızca gerçek bir düşüşte (3,9 V altı) kalkar.
- Konsol `power watch [sn]`: saniyede bir ham ölçüm, yumuşatılmış voltaj, ham / gösterilen yüzde, USB algılama ve durum.
- Host testleri: gösterilen yüzde ve dolu-kilidi senaryoları.

## 0.9.7+build.24 — LVGL belleği PSRAM'e

- Aşama 10 stres testinde bulundu: `stress nav 500` panel açıkken iç RAM en düşük 3,9 KB'a, DMA'ya uygun kısmı 12 bayta indi (panel kapalıyken 23 KB). Sebep: LVGL C kütüphanesinin malloc'unu kullanıyordu ve 512 bayttan küçük nesneler (neredeyse hepsi) iç RAM'e gidiyordu; bir uygulama açılırken ~40 KB.
- LVGL artık kendi ayırıcısıyla (`kfb_display/kfb_lv_mem.c`, `CONFIG_LV_USE_CUSTOM_MALLOC=y`) PSRAM kullanıyor; PSRAM doluysa iç RAM'e düşer. Ekranın DMA çizim tamponları iç RAM'de kalıyor (esp_lvgl_port ayırıyor).
- `sdkconfig` eski ayarla kalmışsa derleme açık bir mesajla durur: `sdkconfig` dosyasını silip yeniden derle.
- Panelde sürüm metni tamponu 160 bayta çıktı (0.9.6'daki derleme hatası).

## 0.9.6+build.23 — Aşama 10: uzun süreli test araçları

- Sağlık kaydı (`/data/health.csv`): 10 dakikada bir ve her açılışta (sebebiyle) bir satır; iç RAM boş / en düşük / en büyük blok, PSRAM, depolama, veri güncellemeleri başarılı / hatalı, anormal açılış sayısı. ~1 hafta. Panelde grafik (yeniden başlamalar kırmızı çizgi) ve CSV; konsol `health`.
- Çökme raporu: açılışta yeni bir core dump varsa görev, PC, sebep, geri izleme ve derleme kimliği `/data/crashes.csv`'ye yazılır (son 10, aynı dump bir kez). Panel › Cihaz'da tablo ve her rapor için hazır `addr2line` komutu; Sistem sağlığında "Çökmeler" satırı; konsol `crash`. Core dump `coredump-info` için yerinde kalır.
- Stres komutları: `stress nav N` (her uygulama, araya Altın ↔ Döviz ve ana ekran; ekran açık tutulur), `stress wifi N` (oturum aç/kapat); başta ve sonda iç RAM ve PSRAM farkı loglanır.
- Sistem sağlığı: güncellemeden sonraki ilk 60 saniye artık "Uyarı" değil, bilgi olarak "yeni yazılım deneniyor (ilk 60 sn, sonra onaylanır)".
- Veri akışına toplam başarılı / hatalı sayaçları (`kfb_feed_totals`).
- `docs/long-run-tests.md`: araçlar ve 8 test senaryosu; `tests/hardware/phase10.md` kayıt tablosu.

## 0.9.5+build.22 — Aşama 9 sonu: Karar uygulaması, Wi-Fi analiz sadeleşti

Plan değişikliği (23.11.2026): Karar uygulamasında yalnızca evet/hayır çarkı olacak; yazı tura, zar, ek animasyonlar ve cihazı sallayarak atış yok. Wi-Fi analizdeki "yakındaki ağlar" sayfası kaldırıldı.

- Karar: yarısı EVET (turkuaz) yarısı HAYIR (turuncu) çark, üstte sabit işaretçi. Dokununca sonuç önce donanım rastgele sayı üretecinden seçilir, çark yaklaşık 1 sn döner ve kazanan yarı işaretçinin altında durur; kaybeden yarı soluklaşır, ortada sonuç yazar. Altta bu açılıştaki sayım (Evet n · Hayır n). Ses yok. Çark iki yay olarak çiziliyor (nesne döndürme yok, ek ekran belleği gerekmiyor).
- Menü simgesi zardan çarka çevrildi.
- Wi-Fi analiz tek sayfa: bağlantı durumu, sinyal, kanal, IP, ağ geçidi, MAC. Aşağı kaydırma yeniden ölçer. Tarama kodu bu uygulamadan çıktı (kurulum ve yönetim panelindeki ağ seçimi aynen duruyor).
- Uygulama yer tutucuları (`kfb_app_stubs`) tamamen kalktı: plandaki her uygulama gerçek.
- 0.9.4'ün çökme düzeltmesi ve güncelleme dosyası ön kontrolü bu sürümde de var.

## 0.9.4+build.21 — çökme düzeltmesi

- Çökme (panic, `taskLVGL`, `app_market.c` `set_text` içinde `strcmp`): Altın ve Döviz uygulamaları aynı dosyayı ve aynı durum değişkenlerini paylaşıyor. Navigasyon yeni uygulamanın `create()`'ini eskisinin `destroy()`'undan ÖNCE çağırıyordu; Altın → Döviz geçişinde (favori halkasında yan yana) eski yenileme zamanlayıcısı silinmeden kalıyor, Döviz kapandıktan sonra silinmiş etiketlere yazmaya çalışıp cihazı yeniden başlatıyordu. Artık önce eski uygulama kapanıyor, sonra yenisi kuruluyor (eski ekran animasyon boyunca görünmeye devam eder). Ayrıca piyasa ekranı açılırken eski bir zamanlayıcı kalmışsa siliniyor. Aynı dosyayı paylaşan başka uygulama yok.
- Güncelleme: seçilen dosya cihaz onay istemeden önce tarayıcıda kontrol ediliyor (boyut, ESP32 imajı, proje adı, sürüm gösterilir). `bootloader.bin` gibi yanlış dosyalar artık onay ekranı açılmadan, anlaşılır bir mesajla reddediliyor. Cihaz tarafındaki kontroller de duruyor; "file size does not fit" mesajı "çok küçük" / "çok büyük" olarak ayrıldı.

## 0.9.3+build.20 — iç RAM düzeltmesi

- Panel açıkken iç RAM 34 KB'ye, en düşük 10 KB'ye iniyordu (sağlık kartında "Hata"). PSRAM'in ise neredeyse hiç kullanılmadığı görüldü (2048 KB'nin 1967 KB'si boş): 4 KB'den küçük her malloc iç RAM'e gidiyordu (LVGL nesneleri, JSON, HTTP tamponları). Artık 512 bayt ve üstü PSRAM'e gidiyor (`heap_caps_malloc_extmem_enable(512)`); sürücülerin ve FreeRTOS'un iç/DMA bellek istekleri etkilenmez.
- Panel sunucusunun yığını 8 KB → 7 KB.
- Sağlık kartı: en büyük boş blok da gösteriliyor. "Hata" artık yalnızca şu anki değer düşükse (boş < 20 KB veya en büyük blok < 8 KB); açılıştan beri görülen en düşük değer tek başına "Uyarı".

## 0.9.2+build.19 — Aşama 9, bölüm 3: yönetim paneli, yedekleme, OTA

- Yönetim paneli (spesifikasyon 14): Ayarlar › Yönetim paneli › Aç; `http://fridgebuddy.local` (mDNS) veya IP, ekranda iki aşamalı QR. Yalnızca yerel ağ, parola yok, 15 dk işlem olmazsa kapanır (güncelleme/geri yükleme sürerken kapanmaz). Açıkken Wi-Fi bağlı kalır, veri güncellemeleri aynı bağlantıyı kullanır.
- Panel: koyu/açık tema (sistemden + elle), TR/EN, telefon/tablet/masaüstü. Bölümler: Durum (cihaz bilgisi, pil, bileşen bazında sağlık, canlı CPU/RAM/PSRAM/depolama, görevler; gizlenebilir kartlar), Ayarlar (dil, parlaklık, tasarruf, şarjda ekran, saat dilimi, hava konumu, 4 haber kaynağı, altın/döviz kaynağı, favoriler ve sıraları, Kanguru değerleri), Wi-Fi, API anahtarları, Yedekleme, Güncelleme, Cihaz, Bildirimler, Geçmiş.
- Cihazda onay: güncelleme, geri yükleme ve fabrika ayarları ekranda 2 sn basılı tutma ister, 30 sn içinde; onay tek kullanımlık. Ekran onay için uyanır.
- Wi-Fi değişikliği panelden: yeni ağ denenir; çalışmazsa eski ağa dönülür, yalnızca çalışan ağ kaydedilir.
- API anahtarları yalnızca panelden; maskeli (son 4 karakter), NVS'de; yedeklere, loglara, geçmişe girmez. Şimdilik tek yuva: Open-Meteo ücretli API anahtarı ve adresi.
- Yedekleme (13.1–13.2): sürümlü JSON + CRC32, izin listesindeki ayarlar (dil, parlaklık, tasarruf, şarjda ekran, saat dilimi, favoriler, hava konumu ve API adresi, haber kaynakları, altın/döviz kaynağı, Kanguru değerleri, zamanlayıcı varsayılanları). Wi-Fi, API anahtarı, seri no ve donanım kalibrasyonu asla yedeğe girmez. Geri yüklemeden önce kontrol (biçim, sürüm, CRC, başka cihaz, atlanan kayıtlar), mevcut veriler `/data/backup_prev.json`'a, sonra yazma ve yeniden başlatma. Bilinmeyen anahtarlar atlanır ve sayısı gösterilir.
- OTA (16): panelden `.bin` yükleme; pil ≥%50 veya USB; yazmadan önce imaj, proje adı ve çip kontrolü; `esp_ota_end` SHA-256 doğrulaması; cihazda Kanguru, ilerleme çubuğu, yüzde ve aşama; başarısızlıkta açıklama. Geri dönüş mevcut rollback ile (60 sn kararlılık). İmza doğrulaması anahtar kurulumuyla açılacak: `docs/admin-panel.md`.
- Firmware metadata'da git commit (`KFB_GIT_COMMIT`, git yoksa "unknown").
- Ekran görüntüsü (240×240 BMP, `CONFIG_LV_USE_SNAPSHOT` gerekir), yeniden başlatma, panelden fabrika ayarları.
- Bildirim geçmişi (son 20, RAM) ve tarayıcı bildirimleri (izinle, uyarı/kritik). Yönetim geçmişi `/data/adminlog.csv`: 30 gün, 48 KB, CSV/JSON dışa aktarma, gizli bilgi yok.
- Konsol: `admin [on|off]`.
- Donanımsız test: yedek biçimi (CRC, gizli bilgilerin dışarıda kalması, elle değiştirilmiş dosya, yeni sürüm, başka firmware'den kayıtlar). Panel sayfası Chrome'da sahte API ile denendi.

## 0.9.1+build.18 — Aşama 9, bölüm 2: kurulum sihirbazı, telefonla Wi-Fi kurulumu

- Kurulum sihirbazı (spesifikasyon 10): dil → Wi-Fi → saat dilimi → saat ve tarih (yalnızca internet saati alınamadıysa) → "Hazırız!". Her adım atlanabilir; bitirilmeden ya da atlanmadan kapatılırsa bir sonraki açılışta yeniden gelir. İlk açılışta ve fabrika ayarlarından sonra kendiliğinden açılır. Bu cihazda da bir sonraki açılışta bir kez görünecek.
- Wi-Fi telefonla kuruluyor (ekran tuşlarla şifre yazmak için çok küçük): cihaz WPA2 korumalı "Kanguru-XXXX" kurulum ağını açar (8 haneli rastgele şifre). Ekranda önce ağa katılma QR kodu, telefon bağlanınca sayfa adresinin QR kodu çıkar. Çoğu telefonda sayfa kendiliğinden açılır (captive portal: tüm alan adları cihaza yönlenir).
- Telefondaki sayfa: cihazın gördüğü ağlar (sinyal gücü ve kilit işaretiyle, aynı adlı erişim noktaları tek satır), gizli ağ için ad alanı, şifre (göster seçeneği). Cihaz ağı dener; sonuç hem telefonda hem cihazda görünür. Başarılı olursa bilgiler NVS'ye yazılır ve saat hemen internetten alınır.
- Ev ağının şifresi loglanmaz, sayfada geri gösterilmez, istekten sonra bellekten silinir. Kurulum ağı 10 dakika sonra (başarılı bağlantıdan 1 dakika sonra) kendiliğinden kapanır.
- Kurulum ağı, en güçlü ağın kanalında açılır: ev ağına geçerken telefonun bağlantısı büyük olasılıkla kopmaz.
- Ayarlar: "Wi-Fi" satırı (kayıtlı ağın adı; dokununca yalnızca Wi-Fi adımı) ve "Kurulum sihirbazı" satırı.
- QR kodları Nayuki QR Code generator (MIT, LVGL 9.2'den alınıp LVGL bağımlılığı çıkarıldı) ile çiziliyor; sdkconfig'de LVGL QR seçeneği gerekmiyor.
- Konsol: `setup [start|wifi|stop]`.

## 0.9.0+build.17 — Aşama 9, bölüm 1: güç yönetimi, şarj ekranı, Ayarlar

- Ekran uykusu (spesifikasyon 9.1): 25. sn'de kısılır, 30. sn'de kapanır (kritik pilde 10 sn). Kısıkken veya kapalıyken yapılan dokunuş yalnızca ekranı açar, alttaki düğmeye basılmış sayılmaz.
- Ekran kapalıyken Wi-Fi açılmaz (yarım kalan oturum biter), IMU kapanır, LVGL durur, Kanguru'nun ruh hali kaydedilir. Bekleyen veri güncellemeleri ekran açılınca yapılır.
- Pille çalışırken ekran kapanınca light sleep: dokunuş, çalışan geri sayım/pomodoro (bildirimi ekranı açmaz, açılınca görünür), seri konsol veya 15 dakikada bir bakım için uyanır. USB gücü varken uyumaz (konsol çalışsın diye), ekran yine kapanır.
- Su terazisi açıkken ekran kapanmaz (en çok 10 dk dokunuşsuz). Uygulamalar `KFB_APP_KEEP_AWAKE` bayrağıyla isteyebilir.
- Pil seviyeleri (9.2): %30–16 tasarruf önerisi, %15–6 otomatik pil tasarrufu (kullanıcının kendi ayarı değişmez), %5 ve altı kritik: kırmızı bildirim, parlaklık en çok %20, veri güncellemeleri durur. Yükselişte %3 gecikme. Yüzde eğrisi hâlâ geçici (deşarj kaydı bekliyor).
- Kritik koruma: USB yokken pil voltajı 2 dakika boyunca 3,35 V'un altında kalırsa cihaz derin uykuya geçer; dokunuşla veya 30 dakikada bir uyanıp kontrol eder, 3,45 V'a çıkana ya da USB takılana kadar kısa bir "Pil bitti" mesajı gösterip yeniden uyur.
- Şarj ekranı (9.3): büyük pil, hareketli dolum bandı, tahmini yüzde, "Şarj ediliyor / Pil dolu", Kanguru. USB takılınca ve şarjdayken ekran açılınca gösterilir; dokunuş veya hareketlerle normal arayüze dönülür, kablo çıkınca ana ekrana dönülür. Sıcaklık gösterilmez (sensör yok).
- Şarj algılama **deneysel**: kartta şarj durum pini yok. USB gücü, USB-UART köprüsünün TX hattından (UART0 RX, GPIO44) okunuyor; "dolu" tahmini (voltaj 20 dk şarj sınırında). Çalışmazsa `power usb off` ile kapatılır.
- "Şarjda ekran açık" ayarı: şarj olurken ekran kapanmaz, dokunulmazsa %30 parlaklığa iner.
- Ayarlar uygulaması: parlaklık, pil tasarrufu, şarjda ekran açık, dil (TR/EN), saat dilimi (5 şehir), saat ve tarih, Hakkında (sürüm, seri no, MAC, pil, USB, IP, bellek, çalışma süresi), fabrika ayarları (iki onay, yedek hatırlatması; seri no ve pil kalibrasyonu korunur).
- Cihaz saat dilimi seçilebilir (`kfb_zone`): POSIX kuralı tablodan üretiliyor; 2026–2030 için libc ile karşılaştırmalı test.
- Konsol: `power [off|wake|stay <s>|sleep on|off|usb on|off]`.
- Donanımsız testler: ekran zamanlaması, pil seviyeleri ve histerezis, şarj algılama (titreşim, dolu, çıkarma, pilsiz USB), boş pil koruması, saat dilimi kuralları.

## 0.8.1+build.16 — düzeltme

- Günün şarkısı gelmiyordu: Apple listeleri `rss.marketingtools.apple.com` adresine taşınmış, eski adres yönlendirme yapıyor; HTTP okuma kodumuz (open + read) yönlendirmeyi izlemiyordu. Yeni adres birincil, eski adres yedek; `kfb_http_get_ex` artık en çok 3 yönlendirmeyi izliyor (tüm veri kaynakları için).

## 0.8.0+build.15 — Aşama 8: Kanguru karakteri ve günlük içerik

- Dokunma bölgeleri: kafa (gözler kapanır, kulaklar geriye yatar), burun (şaşırır), yanaklar (kızarır, gözlerini kısar), gövde (zıplar). 2 sn içinde art arda 4 dokunuşta kıkırdayıp zıplar, 8'de kısa bir "pöf" yapar; hiçbir şey kaybedilmez. Uzun basma özel tepki olarak kalıyor.
- Yeni animasyonlar: esneme (ağız açılır, gözler kapanır, kulaklar düşer; uykuluyken 25–70 sn'de bir), uyuklarken başın düşmesi, uykuluyken daha yavaş nefes, "sana bir şey getirdim" tepkisi.
- Ruh hali değerleri (`kfb_pet`): mutluluk, enerji, ilgi (0–100), NVS'de; cihaz kapalı kaldığı süre saat ayarlanınca ekleniyor (en çok 7 gün). Gece veya enerji düşükken uykulu, yeni içerik varken meraklı, uzun süre ilgilenilmezse biraz üzgün; tek dokunuş geri getirir. Ceza, XP, seviye yok.
- Günün bilgisi: Vikipedi "Tarihte bugün" (seçilmiş olaylar, arayüz diline göre tr/en); kısa olanlardan, tarihe göre sabit seçim. İnternet hiç olmadıysa yerleşik kanguru bilgileri.
- Günün şarkısı: Apple Music Türkiye en çok dinlenenler (anahtarsız RSS); son 14 günde gösterilenler atlanır. Yalnızca ad, sanatçı, yıl, listedeki sıra ve Kanguru'nun kısa sözü; ses ve şarkı sözü yok.
- Günlük içerik yerel takvim gününe bir kez iner (`kfb_feed`'e "due" kontrolü eklendi), dil değişince yeniden; `/data/daily.bin`'de saklanır, çevrimdışıyken son içerik kalır.
- Ana ekranda Kanguru'nun kulağının yanında konuşma balonu: yeni içerikte turkuaz, nabız gibi atan "!", açıldıktan sonra sakin "…". Dokununca gizli "Günün içeriği" uygulaması açılır (yukarı/aşağı iki sayfa).
- Konsol: `pet`, `daily`, `kanguru play yawn|present|head|nose|cheek|body`.
- Düzeltme (aynı sürüm): `kfb_daily` ve `kfb_app_daily` bileşenlerinde `idf_component.yml` (LVGL bağımlılığı) eksikti, derleme `lvgl.h` bulunamadı diye duruyordu.
- Donanımsız testler: Vikipedi ayrıştırıcısı (iç içe "text" anahtarları, kesik belge, MÖ yılları), Apple listesi, seçim kuralları, ruh hali hesabı.

## Plan değişikliği (21.11.2026)

- Kanguru oyun ve gelişim sistemi V1'den çıkarıldı: XP, seviyeler, günlük görevler, şans oyunları, kozmetik/ödüller. Aşama 8 artık Kanguru karakteri (dokunma bölgeleri, eksik animasyonlar) ve günlük içerik (günün bilgisi, günün şarkısı).
- "Günün alıntısı" yerine "Günün şarkısı": her gün Apple Music Türkiye en çok dinlenenler listesinden (anahtarsız RSS), son günlerde gösterilmemiş bir şarkı; ad, sanatçı, yıl ve Kanguru'nun kısa yorumu. Ses ve şarkı sözü yok.
- Mutluluk, enerji ve ilgi değerleri ruh hali olarak kalıyor (XP/seviye olmadan): uzun süre ilgilenilmezse Kanguru uykulu davranır, dokunulunca neşelenir; değerler yeniden başlatmada korunur. Karar uygulaması kalıyor, Aşama 9 ile yapılacak.

## 0.7.2+build.14 — düzeltme

- Hava durumu 5 günlük tahmin: yağış ihtimali %100 olunca "%10 / 0" diye iki satıra kayıyordu (sabit 32 px genişlik). Etiketler artık içerik genişliğinde ve sağdan hizalı; satırlar dairesel ekranın daha geniş kısmına alındı, "Bugün" ikonla çakışmıyor. Bilgisayardaki önizleme en kötü durumla (%100, şimşek ikonu, -12°) çiziliyor.

## 0.7.1+build.13 — düzeltmeler

- HTTP isteği gönderilemiyordu ("HTTP_HEADER: Buffer length is small to fit all the headers"): hava durumu adresi (~470 bayt) ve 0.7.0'da uzatılan kullanıcı ajanı, isteğin 512 baytlık varsayılan gönderme tamponuna sığmıyordu. Gönderme tamponu 2048 bayt, kullanıcı ajanı kısaltıldı.
- Hava durumunda konum seçince cihaz yeniden başlıyordu: seçici penceresi, kendi düğmesinin olayı işlenirken siliniyordu (serbest bırakılmış belleğe erişim). Pencere artık olay bittikten sonra siliniyor (`lv_obj_delete_async`).

## 0.7.0+build.12 — Aşama 6–7: altın, döviz, haberler, Wi-Fi analiz, su terazisi

- Altın uygulaması: gram, çeyrek, yarım, Cumhuriyet; alış, satış, günlük değişim, kaynağın güncelleme saati.
- Döviz uygulaması (ayrı): USD/TRY, EUR/TRY, GBP/TRY alış/satış.
- Kaynak Truncgil Finans (anahtarsız), iki adres yedekli; NVS'den başka adres verilebilir. Ayrıştırıcı üç farklı JSON düzenini ve Türkçe sayı biçimini ("6.125,34") okuyor. Son fiyatlar LittleFS'de (`/data/mk.bin`).
- Haberler: AA ve BBC Türkçe RSS; en yeni 30 başlık, kaynak ve yayın saati; kaydırılabilir liste; listenin başında aşağı çekme yeniler. Yalnızca başlık saklanır. Başlıklardaki HTML, CDATA, varlıklar ve fontta olmayan karakterler temizleniyor. Önbellek `/data/news.bin`.
- Wi-Fi analiz: bağlantı durumu, SSID, RSSI (her saniye), sinyal çubukları, kanal/802.11 modu/güvenlik, IP, ağ geçidi, MAC; yakındaki ağlar en güçlüden zayıfa, kendi ağ vurgulu. Uygulama açıkken kendi oturumunu açar, kapanınca veya 3 dk sonra kapatır. Hız testi yok; ekranda da belirtiliyor.
- Su terazisi: dikey (buzdolabı kapısı) ve yatay kip, otomatik geçiş; dönen ufuk çizgisi + tüp, ya da halkalı kabarcık; üstel yumuşatma, titreşimde değer dondurma, kipe göre kalıcı sıfırlama (basılı tut). IMU eksenlerinin ekrana eşlenmesi `board_pins.h` içinde.
- Ortak veri zamanlayıcısı `kfb_feed`: hava, altın/döviz ve haberler tek Wi-Fi oturumunda güncelleniyor; arka plan / uygulama açılışı / elle yenileme, geri çekilme, 3 hatada tek uyarı. Hava durumu servisi buna taşındı (davranış aynı).
- Yükleme göstergesi: dönen halka yerine zıplayan, göz kırpan Kanguru başı (`kfb_kanguru_loader_create`), spesifikasyon 4.6'ya uygun. Hava durumunda da değiştirildi.
- `kfb_http_get_ex`: uzun RSS akışlarında yalnızca baştaki kısmı alma; tarayıcı benzeri kullanıcı ajanı.
- Konsol: `market`, `news`, `level`.
- Donanımsız testler AddressSanitizer + UBSan ile çalışıyor; yeni testler: Truncgil (3 düzen), RSS/Atom, tarih biçimleri, metin temizleme, su terazisi hesabı.

## 0.5.0+build.11 — Aşama 5: hava durumu

- Düzeltme: `kfb_weather.c` konum adını okurken GCC `-Wformat-truncation` hatası veriyordu (derleme durdu). Bilgisayardaki kontrol derlemeleri artık firmware ile aynı `-O2` seviyesinde; bu tür uyarılar önceden yakalanıyor.
- Hava durumu uygulaması, üç sayfa (yukarı/aşağı kaydırma): anlık (sıcaklık, durum, hissedilen, en yüksek/düşük, nem, rüzgar ve yönü, yağış ihtimali), 5 günlük tahmin (ikon, en yüksek/düşük, yağış ihtimali), ayrıntılar (rüzgar hamlesi, basınç, UV, gün doğumu/batımı, konum, kaynak).
- Kaynak Open-Meteo: anahtarsız, tek istekte anlık + saatlik yağış + 5 gün (~2 KB). API adresi ve (ücretli API için) anahtar NVS'de; anahtar kaynak kodunda ve loglarda yok.
- Çevrimdışı önce: son başarılı veri LittleFS'de (`/data/wx.bin`, sürüm + CRC, atomik yazma), açılışta hemen gösterilir. Yalnızca başarılı güncellemede yazılır.
- Güncelleme kendiliğinden: arka planda 60 dk, uygulama açılınca 20 dk'dan eskiyse; ilk sayfada aşağı kaydırma elle yeniler. Her güncelleme kısa bir Wi-Fi oturumu açıp kapatır; Wi-Fi ve HTTP için ayrı zaman aşımları, bir yeniden deneme, 5/15/30/60 dk geri çekilme. İlk hatada bildirim yok, 3 hatada tek küçük uyarı.
- Konum: varsayılan Hatay/Erzin; 81 il listesi (cihazda çevirmeli seçici); istek üzerine yaklaşık IP konumu (ipapi.co, yedek freeipapi.com); konsoldan koordinat. NVS'de saklanır. GPS yok.
- Renkli hava ikonları (güneş, ay, bulut, yağmur, çisenti, kar, sis, şimşek) LVGL şekilleriyle.
- Bildirim seviyeleri: normal / önemli / kritik. Kritik kırmızı çerçeveli, kuyruğun önüne geçer, dokunulana kadar kalır; "sessiz" bildirimler 2,5 sn, Kanguru tepkisi yok ("Veriler güncellendi").
- Büyük saat fontuna `°` eklendi.
- Ortak arayüz yardımcıları (`tui`) `kfb_ui`'ye taşındı.
- Konsol: `weather`.
- Donanımsız testler: Open-Meteo ve IP konum ayrıştırıcıları, WMO metinleri, pusula, il listesi.

## 0.4.0+build.10 — Aşama 4: zaman uygulamaları

- Saat: büyük 24 saat, kenarda saniye halkası, tarih ve ISO hafta numarası.
- Dünya saati: İstanbul, Londra, New York, Tokyo, Dubai. IANA kuralları POSIX biçiminde kodda (`kfb_tz`); yaz saati geçişleri Python zoneinfo ile 2026–2031 arası karşılaştırıldı. Türkiye'ye göre fark ve gün (Dün/Bugün/Yarın).
- Takvim: Pazartesi ile başlayan ay görünümü, bugün vurgulu; resmî tatiller amber, arife ve 28 Ekim yarım gün, dini ve önemli günlerde nokta. Yukarı/aşağı kaydırma ay değiştirir, başlığa dokunma bugüne döner, güne dokunma adını gösterir. İnternet gerekmez.
- Özel günler (`kfb_days`): sabit tarihli resmî tatiller ve önemli günler (Anneler/Babalar Günü dahil) kuralla; Ramazan/Kurban Bayramı, kandiller, Kadir Gecesi, Hicri yılbaşı ve Aşure Diyanet'in 2026–2030 listelerinden 58 kayıtlık tabloda (232 bayt). Tablonun dışındaki yıllarda dini günler tahmin edilmez.
- Zaman araçları: kronometre (20 tura kadar), geri sayım (−/+ ve hazır süreler, en fazla 99 dk), pomodoro (çalışma 5–90, mola 1–30 dk, döngü). Sayfalar yukarı/aşağı kaydırmayla; sağ/sol favorilerde kalır.
- Zamanlayıcılar ekran kapalıyken ve uykuda çalışmaya devam eder (mutlak zaman damgaları). Bitince görsel bildirim kuyruğa girer, cihazı uyandırmaz; ekran açılınca kart iner, ana ekrandaki Kanguru tepki verir. Ses ve ayrı alarm yok.
- Bildirim sistemi (`kfb_notify`): her görevden gönderilebilir, 4 kayıtlık kuyruk, 8 sn sonra veya dokununca kapanır.
- Düğmeler basınca hafif büyüyüp parlıyor.
- Konsol: `timer`, `notify`, `cal`, `world`.
- Donanımsız birim testleri (`tests/host/run.sh`, CI'da da çalışır) ve bilgisayarda LVGL ile ekran görüntüleri (`tools/preview/screens`, `docs/images/phase4_screens.png`).

## 0.3.0+build.9 — Aşama 3: navigasyon

- Hareket tanıma (yazılımda): dokunma, çift dokunma, uzun basma, dört yönde kaydırma ve kaydırmanın hangi kenardan başladığı. Eşikler `kfb_gesture.h` içinde.
- Uygulama menüsü: üç ikon görünür, ortadaki büyük ve seçili; sonsuz döngü. Kaydırma veya yan ikona dokunma döndürür, ortaya dokunma açar (ikon büyüyerek), ortaya uzun basma favoriye ekler/çıkarır.
- Favoriler: ana ekrandan sağa/sola kaydırma favoriler arasında gezer (ana ekran + favoriler halka). NVS'de sıralı liste; varsayılan Saat, Hava durumu, Zaman araçları.
- Sistem hareketleri: sol kenardan sağa = geri, alt kenardan yukarı = ana ekran, üst kenardan aşağı = hızlı ayarlar. Ana ekranda yukarı kaydırma = menü.
- Hızlı ayarlar: Wi-Fi aç/kapat (tüm ağ özellikleri), güç tasarrufu (12 FPS, parlaklık en fazla %40), parlaklık kaydırıcısı, saat ve pil. Yukarı kaydırma veya kart dışına dokunma kapatır. Ayarlar NVS'de.
- Çizgi ikon seti (12 uygulama), LVGL temel şekillerinden; önizleme `docs/images/menu_preview.png`.
- 12 V1 uygulaması için "Yakında" yer tutucu ekranları; gerçek uygulamalar sonraki aşamalarda bunların yerini alacak.
- Dokunma hassasiyeti testi: gizli `touchcal` uygulaması, 5 hedef, ortalama ve en kötü hata.
- Kanguru: üzerinde biten kaydırma artık dokunma tepkisi tetiklemiyor.
- Konsol: `nav`, `fav`, `bright`, `saver`, `wifi on|off`.

## 0.2.1+build.8 — Kanguru v2 tasarımı

- Kulaklar cihazda kesiliyordu: kulaklar baş grubunun kutusunun dışına taşıyordu ve LVGL nefes animasyonunda yalnızca kutunun içini yeniden çiziyor. Artık kulaklar ve yüz 120 × 80'lik bir grubun içinde; hiçbir parça ebeveyninin dışına taşmıyor.
- Görünüm köpek/ayıya benziyordu. Kanguruyu tanıtan özellikler eklendi: V şeklinde uzun kulaklar, uzun dar burun, göğüste tutulan küçük ön patiler, kese çizgisi, büyük arka ayaklar, yere uzanan kalın kuyruk (ucu sallanıyor).
- Renk: kızıl-kahverengi gövde (#9C5A2E), açık ten rengi burun, pembe iç kulak.
- Önizleme: `docs/images/kanguru_moods.png` ve büyütülmüş `kanguru_moods_zoom.png`.

## 0.2.0+build.7 — Aşama 2: ana ekran ve Kanguru

- Ana ekran: Wi-Fi durumu, pil yüzdesi, büyük 24 saat dijital saat, Türkçe/İngilizce tarih, ortada Kanguru. Açılışta yükleniyor; Aşama 1 test ekranı `ui test` ile duruyor.
- Kanguru: kodla çizilen 2D karakter (120 × 124). Altı duygu: mutlu, uykulu, şaşkın, üzgün, kızgın, meraklı. Göz kırpma, etrafa bakma, nefes, kuyruk sallama, kulak seğirmesi, zıplama.
- Dokunma: Kanguru'ya kısa dokunma mutlu zıplama ve yanak kızarması; uzun basma şaşırma ve iki zıplama. Etkileşim sayacı (Aşama 8 XP için).
- Otomatik duygu: 23:00-07:00 uykulu, diğer saatler mutlu.
- Animasyon motoru (`kfb_animations`): tek kare saati, 24 FPS; güç profilleri için 12 FPS / durdurma desteği.
- Fontlar: Inter (14, 18 px) ve JetBrains Mono Bold (52 px saat), Türkçe karakterli. `tools/fontgen` ile üretiliyor, OFL 1.1.
- Dil: Türkçe ve İngilizce tablo dosyaları, eksik çeviride İngilizce. Türkçede yüzde `%87` biçiminde.
- Saat servisi: Wi-Fi bilgisi varsa açılıştan 3 sn sonra ve 12 saatte bir NTP (hatada 30 dk'da bir). Wi-Fi oturumları artık kilitli; konsol ve servis çakışmıyor.
- Pil yüzdesi: genel LiPo eğrisi, GEÇİCİ; boşalma kaydıyla kalibre edilecek.
- Konsol: `ui`, `kanguru`, `time`, `lang`.
- Masaüstü önizleme: `tools/preview/kanguru_preview.py` (docs/images/kanguru_moods.png).

## 0.1.0+build.6 — light sleep pin durumları

- Light sleep'te ESP-IDF GPIO'ları varsayılan olarak yalıtılmış (boşta) duruma alıyor. Arka ışık pini boşta kalınca ekran gri yanıyordu; LCD RST/CS boşta kalınca panel durumunu kaybedebiliyordu.
- `gpio_sleep_sel_dis()` ile ekran (BL, RST, CS, DC, SCLK, MOSI), dokunmatik (INT, RST) ve I2C (SDA, SCL) pinleri uykuda da aktif durumlarını koruyor.
- Bu pinler uykuda biraz akım çekebilir; uyku akımı ölçümünde görülecek.

## 0.1.0+build.5 — Wi-Fi gönderim gücü kart varsayılanı

- Kök neden bulundu: bu kartta 20 dBm (sürücü varsayılanı) gönderimde router kimlik doğrulamayı yanıtlamıyor (reason 2). 8,5 dBm'de router yanında ve buzdolabı kapağında (RSSI -63/-70) bağlantı sorunsuz.
- `KFB_WIFI_TX_QDBM` (board_pins.h) = 8,5 dBm kart varsayılanı; her Wi-Fi oturumunda uygulanıyor. `wifi txpower <dBm>` yalnızca istisna için, `wifi txpower default` kart değerine döner.
- 8,5 ile 20 dBm arası değerler test edilmedi.

## 0.1.0+build.4 — Wi-Fi radyo teşhisi

- `wifi txpower <dBm>|default`: en yüksek gönderim gücünü sınırlar (NVS'de saklanır). Bazı küçük ESP32 kartlarında anten uyumsuzluğu, tam güçte kimlik doğrulamayı bozabiliyor.
- `wifi mac test|default`: bu açılış için rastgele bir MAC ile bağlanır. Router fabrika MAC'ini engelliyor mu, onu ayırt eder.
- `wifi show` MAC ve TX gücünü de gösteriyor; reason 2 (AUTH_EXPIRE) için ipucu düzeltildi.

## 0.1.0+build.3 — derleme düzeltmesi

- `esp_lvgl_port` tam olarak 2.4.0'a sabitlendi. 2.9.0, LVGL 9.2'de olmayan `LV_COLOR_FORMAT_RGB565_SWAPPED` sabitini kullandığı için ESP-IDF 5.5.6'da derleme kırılıyordu.
- Bilinen uyarı: `esp_lcd_touch_get_coordinates` deprecated. Çalışıyor; `esp_lcd_touch_get_data`'ya geçiş, yeni API derlenip dokunmatik testi tekrarlanınca yapılacak.

## 0.1.0+build.2 — Aşama 1 düzeltmeleri

- Wi-Fi: bağlantı kopma nedeni (reason kodu) loglanıyor ve konsolda açıklamasıyla gösteriliyor.
- Wi-Fi: WPA3-SAE için iki PWE yöntemi de açık (`WPA3_SAE_PWE_BOTH`); kimlik doğrulama başarısız olursa WPA2-only ile otomatik bir deneme daha; işe yarayan mod ağ başına hatırlanıyor.
- Wi-Fi: ülke kodu TR (kanal 1-13), tüm kanallarda tarama, en güçlü AP'ye bağlanma.
- Wi-Fi: yeni komutlar `wifi scan`, `wifi show`, `wifi mode auto|wpa2`; şifre 8-64 karakter kontrolü.
- IMU: `imu edges` sonucu yorumlanıyor. GPIO3'teki ~110 darbe/s, INT2'nin veri hazır sinyalidir; hata değildir.
- GPIO kesme servisi tek yerden kuruluyor (`kfb_hw_gpio_isr_init`); "already installed" uyarısı kalktı.
- Uyku: dokunmatik pin, uyandırma kaynağı yapılmadan önce kesmesi kapatılıyor (seviye kesmesi fırtınası riski giderildi).
- Uyku: arka ışık LEDC durdurularak ve pin kilitlenerek kapatılıyor (gri ekran giderildi).
- Uyku: aşama izleri NVS'de; kart takılırsa sonraki açılışta nerede kaldığı yazılıyor. `sleep <s> timer` ile yalnızca zamanlayıcıyla test.

## 0.1.0+build.1 — Aşama 1: donanım doğrulama

- ESP-IDF projesi, 16 MB partition tablosu (2 × 4 MB OTA, coredump, LittleFS).
- GC9A01 ekran + LVGL 9, PWM arka ışık, ekran uykusu.
- CST816S dokunmatik: INT ile kapılı ham koordinat okuma.
- QMI8658 IMU: ivme, jiroskop, roll/pitch; kesme pini doğrulama testi.
- Batarya: kalibreli ADC okuma, kullanıcı düzeltmesi, dakikalık voltaj logu.
- NVS + LittleFS, atomik dosya yazma, güç kesme testi, seri numarası.
- Wi-Fi oturum modeli (aç-al-kapat), NTP, HTTPS GET (Mozilla CA paketi).
- Seri konsol: CPU yükü, heap, envanter ve tüm kabul testleri.
