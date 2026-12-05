# Catatan Dataset & Pembersihan (`data/vgsales.csv`)

Dokumentasi hasil eksplorasi dan aturan pembersihan dataset Kaggle *Video Game Sales* pada **Tahap 1**.

---

## 1. Lokasi & Pembersihan Awal

- **Sumber**: Kaggle *Video Game Sales* (`vgsales.csv`, 1.355.781 byte).
- **Penataan berkas**: Dipindahkan dari root repositori ke `data/vgsales.csv`; artefak Windows `vgsales.csv:Zone.Identifier` dihapus.
- **Format berkas**: UTF-8 tanpa BOM, line ending LF (`\n`), 16.599 baris (1 header + 16.598 baris data). Parser C++ tetap menangani CRLF (`\r\n`) dan LF (`\n`) untuk portabilitas lintas OS.
- **Kolom CSV (11 kolom)**: `Rank, Name, Platform, Year, Genre, Publisher, NA_Sales, EU_Sales, JP_Sales, Other_Sales, Global_Sales`.
  - Kolom yang dimodelkan ke `sortbench::Game`: `Rank`, `Name`, `Platform`, `Year`, `Genre`, `Publisher`, `Global_Sales`.

---

## 2. Temuan Edge Case & Aturan Parsing

| Edge Case | Temuan di `data/vgsales.csv` | Aturan Penanganan Engine (`csv_loader.cpp`) |
|---|---|---|
| **Quoted fields (RFC 4180)** | **123 baris** mengandung tanda kutip ganda dengan koma di dalam field (`Name` dan **14 baris** `Publisher`, mis. `"Hey You, Pikachu!"`, `"mixi, Inc"`, `"Destination Software, Inc"`). Split koma naif merusak jumlah kolom menjadi `!= 11`. Escaped quotes `""` = 0 baris pada dataset asli, tetapi tetap didukung parser. | Implementasi parser RFC 4180 berbasis state machine (mendukung kutip pembuka/penutup, koma di dalam kutip, dan `""` → `"`). |
| **Line ending CRLF/LF** | Dataset saat ini berformat LF (`\n`). | Strip `\r` di akhir baris agar input CRLF (`\r\n`) maupun LF (`\n`) diparsing identik. |
| **`Year == "N/A"`** | **271 baris** (1,63%) memiliki `Year = N/A`. Rentang valid lainnya: `1980..2020` (16.327 baris). | Petakan `"N/A"` atau string kosong menjadi `std::nullopt` pada `std::optional<int> year` (baris tetap valid). |
| **`Publisher == "N/A"`** | **58 baris** (0,35%) memiliki `Publisher = N/A` (22 baris di antaranya juga `Year = N/A`). | Pertahankan secara konsisten sebagai `"N/A"` agar tetap dapat difilter dan ditampilkan di UI. |
| **Baris rusak / tidak valid** | 0 baris memiliki field kosong, `Global_Sales` non-numerik, atau `Global_Sales <= 0` di dataset asli. | Jika ada baris uji/eksternal dengan jumlah kolom `!= 11` atau `Global_Sales` gagal parse / `NaN` / negatif, lewati baris dan catat jumlahnya di metadata/peringatan `stderr` tanpa crash. |
| **Karakter non-ASCII** | **41 baris** mengandung karakter non-ASCII pada metadata teks. | Baca & serialisasikan UTF-8 secara langsung tanpa konversi lossy. |
| **Nomor `Rank` tidak kontinu** | Rentang `1..16600` dengan 16.598 nilai unik (nomor `654` dan `14200` tidak ada di sumber Kaggle). | Semua `Rank` tetap unik per baris sehingga aman digunakan sebagai ID unik untuk verifikasi **stabilitas** sort. |

---

## 3. Distribusi `Global_Sales` & Nilai Kembar (*Ties*)

- **Statistik `Global_Sales` ($n = 16.598$, satuan juta kopi)**:
  - `min = 0.01`, `p25 = 0.06`, `median = 0.17`, `p75 = 0.47`, `p95 = 2.04`, `max = 82.74`, `mean = 0.5374` (*right-skewed* tajam).
- **Nilai kembar (*ties*)**:
  - Hanya ada **623 nilai unik** `Global_Sales` dari 16.598 game.
  - **374 nilai** muncul lebih dari 1 kali, mencakup **16.349 baris (98,50%)** yang berbagi nilai `Global_Sales` yang sama persis dengan minimal satu game lain.
  - Nilai paling sering muncul: `0.02` (1.071×), `0.03` (811×), `0.04` (645×), `0.05` (632×), `0.01` (618×).
  - **Implikasi**: Syarat stabilitas (`<` pada Insertion Sort, `>=` pada Merge Sort) berpengaruh langsung pada hampir seluruh dataset.
- **Urutan bawaan berkas**:
  - Jumlah inversi *descending* antarbaris berdekatan pada `data/vgsales.csv` adalah **0** (file asli sudah terurut *descending* berdasarkan `Global_Sales`).
  - **Implikasi**: Generator skenario (`best` / nearly sorted, `average` / acak, `worst` / *ascending*, serta `incremental`) mutlak digunakan agar benchmark menguji seluruh rezim kompleksitas secara sahih.

---

## 4. Dimensi Filter (`Genre`, `Publisher`, `Platform`)

- **Genre**: 12 kategori unik — terbanyak `Action` (3.316), `Sports` (2.346), `Misc` (1.739); paling sedikit `Puzzle` (582).
- **Publisher**: 579 nilai unik (termasuk `"N/A"`) — terbanyak `Electronic Arts` (1.351), `Activision` (975), `Namco Bandai Games` (932), `Ubisoft` (921), `Konami Digital Entertainment` (832).
- **Platform**: 31 platform unik.
