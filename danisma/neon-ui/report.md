# Intransitive Web UI — Çalışma Raporu (`neon-ui`)

## Durum Özeti
- **Tarih:** 2026-12-01
- **Sonuç:** Tüm teslimat dosyaları üretildi, JS kuralları Python referansına karşı doğrulandı ve headless motor testleri sıfır hatayla geçti.

## Teslim Edilen Dosyalar (`danisma/neon-ui`)
| Dosya | Boyut | Görev |
| --- | ---: | --- |
| `index.html` | 8.558 B | Sıfır dış kaynaklı, erişilebilir Türkçe arayüz iskeleti ve paylaşılan SVG gradyanları |
| `style.css` | 16.436 B | Modern koyu tema, sıcak nötr tahta, masaüstü + mobil duyarlı yerleşim |
| `app.js` | 44.118 B | Tam Intransitive kurallar motoru + şekil/renk ayrıştırılabilir SVG taşlar + UI denetleyicisi (tarayıcı ve Node uyumlu) |
| `engine-worker.js` | 7.144 B | `fetch('rps.wasm')` + WASI shim tabanlı Web Worker (Node'da headless test için ortak sarmalayıcı dışa aktarımı) |
| `rps.wasm` | 55.845 B | `../girdi/ui/rps.wasm` kopyası (aynı arayüzle daha güçlü sürümle doğrudan değiştirilebilir) |
| `validate_rules.js` | 7.379 B | `app.js` kurallarını `../girdi/ui/rules.py` ile çapraz doğrulayan Node betiği |
| `test_headless.js` | 7.815 B | 0.05 s/hamle motor-vs-motor oyunu, özel FEN devamı, çıktı ayrıştırıcı, DOM ve çevrimdışı denetim betiği |

## Kilometre Taşları
1. [x] Kurallar (`RULES.md`, `rules.py`, `board.cpp`, `rps.h`) ve motor arayüzü (`wasm_api.cpp`, `wasm_test.js`) analizi
2. [x] `rps.wasm` kopyalanması ve Node üzerinden WASM doğrulama
3. [x] JS kurallarının `app.js` içinde yazılması ve `rules.py` karşısında doğrulama
4. [x] Web Worker (`engine-worker.js`) ve arayüz (`index.html`, `style.css`, `app.js`) geliştirme
5. [x] Headless Node testleri (motor-vs-motor 0.05 s/hamle, özel FEN devamı, çıktı ayrıştırma, DOM ve çevrimdışı denetim)
6. [x] Son doğrulama ve raporun tamamlanması

## Doğrulama ve Test Sonuçları

### 1. Kurallar Çapraz Doğrulaması (`node validate_rules.js`)
- Referans: `../girdi/ui/rules.py` (Python 3.14.6) ↔ `app.js` (Node v26.13.1)
- **Kontrol edilen rastgele oyun:** 250 tam rastgele oyun
- **Kontrol edilen uç durum senaryosu:** 9 senaryo (`base` boş/yemeli ve `rule=199` önceliği, `no_pieces` `rule=199` önceliği, `no_legal_moves` `rule=199` önceliği, `stagnation` 200. yarım hamlede berabere, 199'da yemenin sayacı sıfırlaması, tekrarın berabere yapmaması, `R>S>P>R` ve aynı tip yeme yasağı)
- **Toplam doğrulanan konum:** **126.545 konum**
- **Rastgele oyun bitiş dağılımı:** `base: 106`, `no_pieces: 2`, `stagnation: 19` (diğerleri 600 yarım hamle rastgele sınırına ulaştı; `no_legal_moves` ayrıca uç durum senaryosunda doğrulandı)
- **Uyuşmazlık sayısı:** **0** (FEN metni, yasal hamle listesi/sırası ve oyun sonucu her adımda birebir eşit)

### 2. Headless Motor ve Bütünlük Testleri (`node test_headless.js`)
- **Motor-vs-motor tam oyun (50 ms/hamle, `"startpos moves ..."`):**
  - Son koşu: **81 yarım hamlede `blue (base)`** (`h8i9`, `mate 1`, `d=1`, `nodes=0`), ortalama derinlik `8.6`, ortalama düğüm `42.336`, tüm 81 hamle JS kurallarına göre yasal.
  - Önceki koşularda ayrıca 78 yarım hamlede `red (base)` ve 328 yarım hamlede `draw (stagnation)` bitişleri de sıfır yasa dışı hamleyle gözlemlendi.
  - Bu test sırasında motorun anlık 1 hamlede mat durumunda `nodes 0` döndürebildiği yakalandı; arayüz `0` değerini eksiksiz gösterir.
- **Özel FEN devamı (`"<fen> moves ..."`):** `9/9/3R5/2P1S4/3s1p3/4r1P2/9/6R2/9 b 10` konumundan 3 yarım hamlede zorunlu `blue (base)` (`g8h8` → `d5c4` → `h8i9`) doğrulandı.
- **Ayrıştırıcı & FEN doğrulama:** `cp`, `mate`, isteğe bağlı `pv`, `error badfen` ve hatalı FEN reddi geçti.
- **Çevrimdışı denetim:** 4 kaynak dosyada 0 dış URL / CDN / font / izleyici.
- **DOM & varlık denetimi:** `app.js` içindeki 35 DOM kimliği ve 2 SVG gradyanı `index.html` içinde doğrulandı; 5 teslimat dosyası ve `rps.wasm` başlığı (`\0asm`) doğrulandı.

## Bilinen Sınırlamalar ve Notlar
- **Yerel HTTP sunucusu gereksinimi:** Modern tarayıcılar güvenlik kısıtı nedeniyle `file://` üzerinden `new Worker('engine-worker.js')` ve `fetch('rps.wasm')` çağrılarını engelleyebilir. Sayfanın bulunduğu klasörde yerel bir sunucu (ör. `python -m http.server`) başlatıp `http://localhost:8000` adresinden açılması önerilir; aksi durumda arayüz Türkçe uyarı bandı gösterir.
- **En iyi hat (PV):** Mevcut `rps.wasm` yalnızca `bestmove`, `score`, `depth`, `nodes` alanlarını döndürdüğünden "En iyi hat" alanında en iyi hamle gösterilir. Gelecekteki daha güçlü bir derleme çıktıya `pv m1 m2 ...` eklerse `engine-worker.js` ayrıştırıcısı tam varyantı otomatik olarak gösterir.
- **Tarayıcı görsel testi:** Headless Node testleri tüm mantığı ve WASM motor entegrasyonunu kapsamlı biçimde doğruladı; gerçek bir tarayıcı penceresinde görsel/tıklama denemesi ortamda tarayıcı otomasyonu çalıştırılmadığı için yapılmadı (tüm DOM kimlikleri, SVG referansları ve CSS yerleşimi statik olarak doğrulandı).
