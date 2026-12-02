# Aşama 9 bölüm 2 test kaydı

Firmware: 0.9.1+build.18  Tarih: 22.11.2026

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| Derleme | Geçti | Kullanıcı testi |
| Donanımsız testler (`tests/host/run.sh`) | Geçti | Geliştirme ortamında |
| Önizleme: QR kodları OpenCV ile okundu (ağ + adres) | Geçti | Geliştirme ortamında |
| Açılışta sihirbaz geliyor (bu cihazda bir kez) | Geçti | Kullanıcı testi |
| Dil seçimi; "Atla · Skip" sihirbazı kapatıyor ve bir daha gelmiyor | Geçti | Kullanıcı testi |
| Wi-Fi › Değiştir: "Hazırlanıyor", sonra ağa katılma QR kodu | Geçti | Kullanıcı testi |
| Telefon kamerası ile QR'dan "Kanguru-XXXX" ağına katılma | Geçti | Kullanıcı testi |
| Telefon katılınca cihazda "2. Sayfayı aç" | Geçti | Kullanıcı testi |
| Sayfa kendiliğinden açıldı mı? Açılmazsa 192.168.4.1 | Geçti | Kullanıcı testi |
| Sayfada ev ağı listede, sinyal ve kilit işareti | Geçti | Kullanıcı testi |
| Yanlış şifre: iki ekranda "Bağlanamadı" + neden | Geçti | Kullanıcı testi |
| Doğru şifre: "Bağlandı!", "Saat ayarlandı", sonra saat dilimi | Geçti | Kullanıcı testi |
| Sihirbaz bitince haberler / hava güncelleniyor | Geçti | Kullanıcı testi |
| Logda şifre görünmüyor (`kfb_net` / `kfb_prov` satırları) | Geçti | Kullanıcı testi |
| Ayarlar › Wi-Fi: yalnızca Wi-Fi adımı, sonunda Ayarlar'a dönüş | Geçti | Kullanıcı testi |
| `setup` komutu durum gösteriyor | Geçti | Kullanıcı testi |
| Kurulum sonrası `heap` | Geçti | Kullanıcı testi |
