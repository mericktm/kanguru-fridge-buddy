# Aşama 9 bölüm 1 test kaydı

Firmware: 0.9.0+build.17  Tarih: 22.11.2026

Pil henüz takılı değil (kasa tasarımında alınacak): pil gerektiren satırlar o zamana ertelendi.

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| Derleme | Geçti | Kullanıcı testi |
| Donanımsız testler (`tests/host/run.sh`) | Geçti | Geliştirme ortamında, ASan ile |
| Dokunmadan 25 sn: ekran kısılıyor; 30 sn: kapanıyor | | |
| Kısıkken dokunuş: parlaklık dönüyor, dokunulan düğme çalışmıyor | | |
| Kapalıyken dokunuş: ekran açılıyor, dokunuş işlem yapmıyor | Geçti | Kullanıcı testi (USB ile) |
| Su terazisi açıkken ekran kapanmıyor | | |
| **USB algılama:** kablo takılıyken Ayarlar › Hakkında "USB: var" | | |
| **USB algılama:** kablo çıkınca (pille) "USB: yok" | Ertelendi | Pil yok |
| Pille çalışırken kablo takılınca şarj ekranı açılıyor | Ertelendi | Pil yok |
| Şarj ekranında dokunuş → ana ekran; kablo çıkınca ana ekran | | |
| Pille, ekran kapalıyken dokunuşla uyanma (light sleep) | Ertelendi | Pil yok |
| Pille, ekran kapalıyken geri sayım bitince bildirim ekran açılınca görünüyor | Ertelendi | Pil yok |
| USB'deyken `power`: "light sleep ... 0 times", ekran yine kapanıyor | | |
| Ekran açılınca veri güncellemesi (haberler/hava) çalışıyor | | |
| Ayarlar: parlaklık, pil tasarrufu, dil değişimi | | |
| Ayarlar: saat dilimi Londra → ana ekran saati 3 saat geri (sonra İstanbul'a dön) | | |
| Ayarlar: saat ve tarih elle ayarlama | | |
| Ayarlar: Hakkında bilgileri doğru | | |
| Fabrika ayarları (isteğe bağlı; Wi-Fi bilgisi silinir, konsoldan `wifi set` gerekir) | | |
| Pil akımı / süre (ampermetre varsa): ekran açık / kapalı-light sleep | Ertelendi | Pil yok |
