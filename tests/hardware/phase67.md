# Aşama 6–7 test kaydı

Firmware: 0.7.2+build.14  Tarih: 21.11.2026

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| Derleme | Geçti | Kullanıcı testi |
| Donanımsız testler (`tests/host/run.sh`) | Geçti | Geliştirme ortamında, ASan ile |
| Altın: 4 tür, alış/satış, güncelleme saati (bir kuyumcu sitesiyle karşılaştır) | Geçti | Kullanıcı testi |
| Döviz: 3 kur | | |
| `market` çıktısı | | |
| Haberler: başlıklar, kaynak, saat; kaydırma | Geçti | Kullanıcı testi |
| Haberlerde bozuk karakter var mı? (varsa başlığı yaz) | Geçti | Kullanıcı testi |
| Aşağı çekerek yenileme (altın, döviz, haberler) | | |
| İlk açılışta zıplayan Kanguru | | |
| Wi-Fi analiz: RSSI, kanal, IP, MAC | | |
| Ağ taraması, kendi ağ turkuaz | | |
| 3 dk sonra oturum kapanıyor / "Yeniden ölç" | | |
| Su terazisi dikey: yön doğru mu (sağ kenar aşağı → +, kabarcık sola) | Geçti | Kullanıcı testi |
| Su terazisi yatay: kabarcık yüksek tarafa gidiyor mu | Geçti | Kullanıcı testi |
| Sıfırlama (basılı tut), yeniden başlatınca korunuyor | | |
| Hava durumu yine çalışıyor (ortak zamanlayıcıya taşındı) | Geçti | Kullanıcı testi |
| Uygulamalar açıkken `heap` | | |
| CPU (`tasks`) | Geçti | Ana ekran: çekirdek 1 %12,2, çekirdek 0 %2,2; uygulamada %2 civarı |
