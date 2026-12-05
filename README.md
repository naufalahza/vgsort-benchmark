# `sortbench` — Video Game Sales Sorting & Benchmarking

Aplikasi analisis dan pembandingan algoritma **Insertion Sort (iteratif)** vs **Merge Sort (rekursif)** pada dataset Kaggle *Video Game Sales* (`data/vgsales.csv`, 16.598 game) untuk mengurutkan game secara **descending** dan **stabil** berdasarkan `Global_Sales`.

- **Engine C++23 (`sortbench`)** — memuat CSV (RFC 4180), membentuk skenario uji, menjalankan algoritma melalui **Strategy Pattern** (`SortStrategy` + `StrategyRegistry`), mengukur waktu eksekusi (`std::chrono::steady_clock`), menghitung operasi (`OpCounter`), serta membaca **hardware counter PMU Linux** (`perf_event_open` RAII dengan *graceful fallback*).
- **Dasbor & Analisis Python (`uv` + Streamlit)** — memanggil binary `sortbench` lewat `subprocess`, melakukan analisis statistik & *curve fitting* (`Polars`, `NumPy`, `SciPy`), serta menampilkan visualisasi interaktif (`Plotly`) di `http://localhost:8501`.

> **Catatan Tahap Pengembangan:** Tahap 0–5 (Setup, Data, Core Engine, Profiler + PMU, CLI + Kontrak JSON, dan Dasbor) telah selesai. Hasil eksperimen penuh (`results/`), ekspor grafik PNG (`screenshots/`), serta laporan akhir 10 poin & `docs/ADR-001-insertion-vs-merge.md` akan dilengkapi pada Tahap 6–7.

---

## Prasyarat

- **OS**: Linux (native atau WSL2; fitur PMU Linux otomatis *graceful fallback* bila tidak tersedia)
- **Kompiler C++23**: GCC ≥ 14 (teruji di GCC 15.2) atau Clang ≥ 18 + libc++ 18
- **Build tools**: CMake ≥ 3.28, Ninja, vcpkg (`VCPKG_ROOT` mengarah ke direktori vcpkg)
- **Python**: `uv` (mengelola Python ≥ 3.12 dan `.venv` secara otomatis)

---

## Panduan Uji Manual per Proses

Ikuti panduan berikut dari direktori root repositori untuk menguji setiap komponen dan alur kerja secara manual.

### Proses 0 — Setup & Build Environment (C++23 + Python)

**Langkah:**
```bash
export VCPKG_ROOT="${VCPKG_ROOT:-$HOME/vcpkg}"

# 1. Build Engine C++23 (preset debug dan release)
cmake --preset debug
cmake --build --preset debug

cmake --preset release
cmake --build --preset release

# 2. Sinkronisasi environment Python
uv sync
```

**Ekspektasi hasil:**
- Konfigurasi vcpkg memasang `cli11`, `nlohmann-json`, dan `gtest` tanpa error.
- Build `debug` dan `release` selesai dengan **0 compiler warning** dan menghasilkan binary `build/debug/sortbench` serta `build/release/sortbench`.
- `uv sync` selesai tanpa error dan membuat `.venv/`.

---

### Proses 1 — Verifikasi Dataset (`data/vgsales.csv`)

**Langkah:**
```bash
ls -lh data/vgsales.csv
wc -l data/vgsales.csv
head -n 5 data/vgsales.csv
```

**Ekspektasi hasil:**
- File `data/vgsales.csv` ada (≈1,3 MB) dengan total **16.599 baris** (1 baris header + 16.598 baris data game).
- Header memuat 11 kolom: `Rank,Name,Platform,Year,Genre,Publisher,NA_Sales,EU_Sales,JP_Sales,Other_Sales,Global_Sales`.
- Detail edge case (`Year=N/A`, `Publisher=N/A`, 123 baris bertanda kutip/koma, dan 98,50% baris dengan `Global_Sales` kembar) terdokumentasi di [`data/NOTES.md`](data/NOTES.md).

---

### Proses 2 — Uji Core Engine, Algoritma Sort, & Unit Test C++23

Menguji kebenaran pengurutan descending, **stabilitas** pada nilai `Global_Sales` kembar, paritas elemen-per-elemen antara `InsertionSort` dan `MergeSort`, akurasi `OpCounter`, parser CSV RFC 4180, `ScenarioGenerator`, `BenchmarkHarness`, `PerfCounterGroup`, dan serializer JSON/CSV.

**Langkah:**
```bash
ctest --test-dir build/debug --output-on-failure
ctest --test-dir build/release --output-on-failure
```

**Ekspektasi hasil:**
- Seluruh **38/38** test GoogleTest berstatus `Passed` pada kedua preset (`debug` dan `release`), termasuk:
  - `SortStrategyTypedTest.*` untuk `InsertionSort` dan `MergeSort` (`n = 0, 1, 2`, nilai sama, duplikat berselang, `n = 500`).
  - `SortParityTest.InsertionAndMergeProduceIdenticalStableOutput`.
  - `OpCounterAccuracyTest.*` (best case Insertion = `n - 1` perbandingan; worst case Insertion = `n*(n-1)/2`; Merge Sort `allocations == 1` dan `max_recursion_depth == ceil(log2(n)) + 1`).
  - `CsvLoaderTest.LoadsRealVgsalesDataset` (memuat 16.598 baris dari `data/vgsales.csv` dengan `skipped_rows == 0`).

---

### Proses 3 — Uji Profiler & Hardware Counter PMU Linux

Menguji deteksi PMU (`perf_event_open`) serta ketiga mode `--pmu`: `auto`, `off`, dan `on`.

**Langkah:**
```bash
# Cek level paranoid kernel saat ini (informasional, TIDAK wajib diubah)
cat /proc/sys/kernel/perf_event_paranoid

# 1. Cek info lingkungan & status PMU (teks & JSON)
./build/release/sortbench info
./build/release/sortbench info --json

# 2. Mode --pmu off (paksa tanpa PMU; metrics.pmu wajib null)
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 \
    --scenario average --top 5 --pmu off --json

# 3. Mode --pmu auto (aktif otomatis jika diizinkan, fallback anggun jika tidak)
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 \
    --scenario average --top 5 --pmu auto --json

# 4. Mode --pmu on (berhasil jika PMU tersedia; exit non-zero + pesan di stderr jika tidak)
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 \
    --scenario average --top 5 --pmu on --json
```

**Ekspektasi hasil:**
- `info --json` mengembalikan JSON valid dengan key `cpu`, `compiler`, `flags`, `pmu_available`, `pmu_reason`, dan `algorithms` (`insertion` + `merge`).
- Pada `--pmu off`, `meta.pmu_enabled` bernilai `false` dan `metrics.pmu` bernilai `null`.
- Pada `--pmu auto`, perintah **selalu exit 0** dan `stdout` hanya berisi JSON valid (bila PMU tidak tersedia, catatan fallback hanya muncul di `stderr`).
- Pada `--pmu on`, jika `pmu_available == true` maka `metrics.pmu` terisi `cycles`, `instructions`, `ipc`, `llc_misses`, `branch_misses`; jika `pmu_available == false`, perintah keluar dengan exit code non-zero dan pesan error jelas di `stderr`.

---

### Proses 4 — Uji CLI `sort` dan `bench` (Kontrak JSON & CSV)

#### 4A. Uji `sortbench sort` lintas algoritma, skenario, dan filter
```bash
# Insertion Sort pada skenario best (terurut desc -> comparisons == n - 1 = 499)
./build/release/sortbench sort --data data/vgsales.csv --algo insertion --n 500 \
    --scenario best --top 5 --pmu off --json

# Insertion Sort pada skenario worst (terurut asc -> comparisons kuadratik)
./build/release/sortbench sort --data data/vgsales.csv --algo insertion --n 500 \
    --scenario worst --top 5 --pmu off --json

# Merge Sort dengan filter Genre + Publisher
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 \
    --scenario average --genre Action --publisher Nintendo --top 10 --pmu auto --json

# Skenario incremental (sisip k=5 item baru ke array terurut desc)
./build/release/sortbench sort --data data/vgsales.csv --algo insertion --n 500 \
    --scenario incremental --incremental-k 5 --top 5 --pmu off --json
```

**Ekspektasi hasil:**
- `meta.validated_sorted` selalu `true`.
- Nilai `global_sales` pada array `top_games` terurut menurun (descending).
- Untuk `insertion` skenario `best` (`n = 500`), `metrics.comparisons == 499`, `allocations == 0`, `max_depth == 0`.
- Untuk `merge`, `allocations == 1` dan `max_depth == 10` (pada `n = 500`).
- Seluruh hasil filter mematuhi `genre == "Action"` dan `publisher == "Nintendo"`.

#### 4B. Uji `sortbench bench` (smoke run ke direktori sementara atau `results/`)
```bash
# Uji cepat (reps=7) ke direktori sementara agar tidak menimpa results/
./build/release/sortbench bench \
    --data data/vgsales.csv \
    --sizes 100,200,400,600,800,1000 \
    --scenarios best,average,worst,incremental \
    --reps 7 --seed 42 --pmu auto \
    --out /tmp/sortbench_manual_test

# Periksa output
ls -lh /tmp/sortbench_manual_test/
wc -l /tmp/sortbench_manual_test/bench_raw.csv
head -n 5 /tmp/sortbench_manual_test/bench_raw.csv
uv run python -m json.tool /tmp/sortbench_manual_test/bench_summary.json | head -n 35

# Bersihkan direktori uji sementara
rm -rf /tmp/sortbench_manual_test
```

**Ekspektasi hasil:**
- Terbentuk `bench_summary.json` dan `bench_raw.csv`.
- Jumlah baris `bench_raw.csv` = `1 + (2 algo × 4 skenario × 6 ukuran × 7 reps)` = **337 baris**.
- Pada `bench_summary.json`, setiap entri memenuhi `time_ns.p25 <= time_ns.median <= time_ns.p75`.

---

### Proses 5 — Uji Python Analysis & Dasbor Web Streamlit (`localhost:8501`)

#### 5A. Uji otomatis Python (unit test, linter, formatter)
```bash
uv run pytest -v
uv run ruff check src/dashboard
uv run ruff format --check src/dashboard
```

**Ekspektasi hasil:**
- `pytest` meluluskan seluruh test (11/11 passed, 0 warnings) mencakup kontrak JSON, `has_pmu_data`, curve fit SciPy ($R^2 > 0.999$), deteksi crossover point, dan integrasi `engine_runner`.
- `ruff check` dan `ruff format --check` melaporkan 0 pelanggaran.

#### 5B. Uji manual antarmuka web Streamlit
Jalankan server dasbor lokal:
```bash
uv run streamlit run src/dashboard/app.py
```
Buka **`http://localhost:8501`** di browser, lalu verifikasi tiap halaman:

1. **Halaman Utama (`app.py`)**
   - Pastikan 4 kartu status tampil: `Engine C++23 = Siap`, `Hardware PMU Linux` sesuai mesin lokal, `Dataset vgsales.csv = Tersedia`, dan status `Data Benchmark`.
   - Buka expander *Detail Lingkungan Engine* dan pastikan CPU, compiler, flags, serta algoritma `insertion` & `merge` terbaca dari `sortbench info`.
2. **Halaman 1 — `Sort Explorer`**
   - Pilih `Merge Sort (Rekursif)`, `n = 500`, skenario `Average`, klik **Jalankan Sort**:
     - Pastikan 6 kartu metrik muncul (`Waktu Eksekusi`, `Comparisons`, `Moves`, `Allocations = 1`, `Max Depth`, `Validasi Desc = ✓ Valid`).
     - Pastikan tabel Top-N game terurut menurun berdasarkan `Global_Sales (M)`.
   - Ubah filter `Genre = Action` dan `Publisher = Nintendo`, lalu klik **Bandingkan Insertion vs Merge**:
     - Pastikan tabel perbandingan kedua algoritma dan pesan pemenang speedup muncul tanpa error.
   - Ubah skenario ke `Best` dan `Worst`, perhatikan kontras `Comparisons` Insertion Sort (`n - 1` vs kuadratik).
3. **Halaman 2 — `Benchmark Report`**
   - Jika `results/bench_summary.json` belum ada, klik tombol **Jalankan Benchmark ke results/** di sidebar (atau tinjau tampilan sampel kontrak terlebih dahulu).
   - Verifikasi 3 grafik interaktif Plotly tampil jelas dan responsif:
     - *Waktu Eksekusi Median (+ Pita IQR p25–p75) vs n* (uji juga centang toggle skala logaritmik).
     - *Jumlah Perbandingan Kunci vs n*.
     - *Skala Log-Log & Curve Fit Teoretis* beserta tabel nilai $R^2$.
   - Buka expander tabel ringkasan dan sampel mentah `bench_raw.csv`.
4. **Halaman 3 — `Hardware Profile`**
   - **Skenario PMU aktif**: pastikan 3 subplot (`IPC`, `LLC / Cache Misses`, `Branch Misses`) dan kartu snapshot pada `n` terbesar tampil normal.
   - **Skenario PMU nonaktif (uji graceful degradation)**: jalankan benchmark dari sidebar Halaman 2 dengan memilih `Mode PMU = off`, lalu buka kembali Halaman 3 → pastikan tampil kotak info ramah *(Graceful Degradation)* tanpa error/traceback!
5. **Halaman 4 — `ADR Insight`**
   - Pastikan kartu deteksi *Crossover Point* ($n^*$) muncul untuk setiap skenario.
   - Pastikan grafik rasio $t_{\text{Insertion}} / t_{\text{Merge}}$ dengan garis batas impas (`y = 1.0`), tabel kesimpulan crossover, dan matriks keputusan ADR tampil lengkap.

---

### Proses 6 — Audit Kepatuhan Spesifikasi (Larangan Built-in Sort)

Pastikan tidak ada pemanggilan fungsi sort bawaan bahasa di jalur engine C++ maupun pengurutan game Python:

```bash
# Harus menghasilkan 0 baris (exit code 1 dari grep = tidak ada kecocokan)
grep -rnE "std::(ranges::)?(stable_|partial_)?sort|std::(ranges::)?is_sorted|\bqsort\b" src/engine/

# Harus menghasilkan 0 baris
grep -rnE "\bsorted\(|\.sort\(|np\.sort\(" src/dashboard/
```

**Ekspektasi hasil:** Kedua perintah `grep` tidak mencetak satu baris pun.
