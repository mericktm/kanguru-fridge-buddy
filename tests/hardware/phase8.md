# Aşama 8 test kaydı

Firmware: 0.8.1+build.16  Tarih: 22.11.2026

| Kontrol | Sonuç | Not |
| --- | --- | --- |
| Derleme | Geçti | Kullanıcı testi |
| Donanımsız testler (`tests/host/run.sh`) | Geçti | Geliştirme ortamında, ASan ile |
| Kafaya dokun: gözler kapanır, kulaklar geriye | Geçti | Kullanıcı testi |
| Burna dokun: şaşırır | Geçti | Kullanıcı testi |
| Yanağa dokun: kızarır | Geçti | Kullanıcı testi |
| Gövdeye dokun: zıplar | Geçti | Kullanıcı testi |
| Hızlı 4 dokunuş: kıkırdama; 8: kısa kızgınlık, sonra normal | Geçti | Kullanıcı testi |
| Bölgeler doğru yerde mi? (yanlışsa hangi bölge) | Geçti | Kullanıcı testi |
| `kanguru mood sleepy` + `kanguru play yawn`: esneme, baş düşmesi | | |
| `pet` değerleri; `pet set 40 60 0` → üzgün; bir dokunuş → mutlu | | |
| Yeniden başlatınca `pet` değerleri korunuyor | | |
| İlk Wi-Fi oturumundan sonra `daily`: bilgi + şarkı | Geçti | 0.8.0'da şarkı gelmiyordu (Apple adres değişikliği), 0.8.1'de düzeldi |
| Ana ekranda turkuaz "!" balonu, Kanguru meraklı | Geçti | Kullanıcı testi |
| Balona dokun → Günün bilgisi; yukarı kaydır → Günün şarkısı | Geçti | Kullanıcı testi |
| Geri dönünce balon "…", Kanguru mutlu | Geçti | Kullanıcı testi |
| Türkçe karakterler (bilgi, şarkı adı) düzgün mü | | |
| `lang en`: ertesi oturumda bilgi İngilizce | | |
| Wi-Fi kapalıyken uygulama son içeriği gösteriyor | | |
| Ana ekranda CPU (`tasks`) | Geçti | Çekirdek 1 %13,6 (LVGL %13,4), çekirdek 0 %2,2; balon nabzı ~1,3 puan ekliyor |
| `heap` (balona birkaç kez girip çık) | | |
