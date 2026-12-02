# Mimari

Teknik mimari, bellek/flash düzeni, güç stratejisi ve aşama planı "Kanguru Fridge Buddy — Teknik Mimari ve Aşama 1 Planı" belgesindedir. Belge Markdown olarak dışa aktarılıp bu klasöre eklenebilir.

Kısa özet:

- Dört katman: Uygulamalar → Çerçeve (Core 1) → Servisler (Core 0) → Donanım sürücüleri.
- Katmanlar yalnızca alttakini çağırır; yatay iletişim `kfb_bus` olay veri yolu üzerinden.
- LVGL'ye yalnızca UI görevi dokunur.
- Wi-Fi hiçbir zaman açık bırakılmaz: aç, al, kapat.
- Tüm GPIO'lar yalnızca `firmware/components/kfb_hardware/include/board_pins.h` içinde tanımlıdır.
