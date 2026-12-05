# Rule 01 — Academic & Specification Compliance

Aturan keras yang berasal langsung dari `app-spec.md`. Pelanggaran salah satu aturan di bawah ini dianggap **gagal spesifikasi**.

---

## 1. Larangan Mutlak Built-in Sort

- **C++ (`src/engine/`)**: DILARANG memanggil:
  - `std::sort`, `std::stable_sort`, `std::partial_sort`, `std::partial_sort_copy`, `std::nth_element`
  - `std::ranges::sort`, `std::ranges::stable_sort`, `std::ranges::partial_sort`
  - `std::is_sorted`, `std::ranges::is_sorted` (tulis validator `is_sorted_desc()` sendiri!)
  - `qsort`, `std::qsort`
- **Python (`src/dashboard/`)**: DILARANG menggunakan `sorted()`, `.sort()`, `pl.DataFrame.sort()`, atau `np.sort()` untuk mengurutkan daftar `Game` di fitur Sort Explorer. Seluruh pengurutan game **wajib** berasal dari output binary `sortbench`.
  - Jika perlu mengurutkan tabel agregasi benchmark berdasarkan `n` untuk keperluan plot garis di `analysis.py`, pisahkan secara eksplisit dari data game dan pastikan komentar jelas agar tidak membingungkan audit otomatis; lebih baik engine mengeluarkan `results` yang sudah terurut berdasarkan `(algorithm, scenario, n)`.

### Verifikasi Grep Wajib

```bash
grep -rnE "std::(ranges::)?(stable_|partial_)?sort|std::(ranges::)?is_sorted|\bqsort\b" src/engine/
```

Perintah di atas **harus menghasilkan 0 baris** (kecuali bila muncul murni sebagai teks komentar dokumentasi — idealnya tetap hindari menulis token tersebut di komentar agar grep benar-benar bersih).

---

## 2. Kontrak Algoritma

- **Dua algoritma wajib**:
  1. `InsertionSort` — **iteratif** (`AlgoKind::Iterative`), kompleksitas waktu best $O(n)$, average/worst $O(n^2)$, ruang tambahan $O(1)$.
  2. `MergeSort` — **rekursif** (`AlgoKind::Recursive`), kompleksitas waktu best/average/worst $O(n \log n)$, ruang tambahan $O(n)$.
- **Satu kontrak tunggal**: Keduanya mengimplementasikan interface `SortStrategy` dan dipanggil melalui `StrategyRegistry` tanpa cabang `if (algo == ...)` di `BenchmarkHarness` maupun handler CLI.
- **Arah pengurutan**: **Descending** berdasarkan `Game::global_sales` (penjualan global terbesar di indeks `0`).
- **Stabilitas (WAJIB)**: Kedua algoritma harus **stabil** — dua game dengan `global_sales` sama persis harus mempertahankan urutan relatif aslinya.
  - `InsertionSort`: geser elemen selama `data[j].global_sales < key.global_sales` (ketat `<`, **bukan** `<=`).
  - `MergeSort`: saat merge, pilih elemen dari paruh kiri jika `left.global_sales >= right.global_sales` (**bukan** `>`).
- **Metrik wajib setiap sort**: Waktu eksekusi (`elapsed_ns`) dan jumlah perbandingan (`comparisons`) harus selalu dihitung dan ditampilkan pada setiap operasi sort.

---

## 3. Dataset, Kolom, dan Skenario Wajib

- **Dataset asli**: Kaggle *Video Game Sales* di `data/vgsales.csv` (±16.600 baris). Jangan mengganti dengan data dummy/sintetis murni untuk eksperimen utama.
- **Kolom wajib digunakan**: `Rank`, `Name`, `Platform`, `Year`, `Genre`, `Publisher`, `Global_Sales` — pastikan fitur UI/CLI memanfaatkan `Global_Sales` (kunci sort) serta filter `Genre` dan `Publisher`.
- **Skenario wajib (berbasis arah descending)**:
  - `best` (nearly sorted): data terurut descending + $k\%$ item baru di akhir (atau terurut descending penuh bila $k=0$).
  - `average` (random): urutan acak dengan seed tetap.
  - `worst` (reversed): data terurut **ascending** (kebalikan dari descending — memicu $O(n^2)$ penuh pada Insertion Sort).
  - `incremental` (ekstra untuk ADR): menyisipkan $1..m$ item baru ke array yang sudah terurut descending.
- **Matriks ukuran wajib**: Minimal 6 titik ukuran `100, 200, 400, 600, 800, 1000` × 3 skenario × 2 algoritma, ditambah ukuran ekstra (mis. `2000, 4000, 8000, 16000`) untuk memperlihatkan *crossover point* dan memperkuat ADR.

---

## 4. Deliverables Wajib

- `src/` berisi kode engine C++23 dan dasbor Python.
- `results/` berisi hasil benchmark final (`bench_raw.csv`, `bench_summary.json`) yang di-commit.
- `screenshots/` berisi gambar grafik PNG (waktu vs $n$, perbandingan vs $n$, profil hardware jika ada) dan screenshot UI dasbor (bukan sekadar deskripsi teks).
- `docs/ADR-001-insertion-vs-merge.md` menjawab kapan Insertion Sort lebih menguntungkan dibanding Merge Sort berbasis bukti empiris.
- `README.md` memuat 10 poin wajib laporan, tabel kompleksitas, analisis empiris vs teori, gambar dari `screenshots/`, dan instruksi jalan dari clean clone.
