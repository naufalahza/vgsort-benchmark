# `sortbench` — Fitur Urutkan Game berdasarkan Penjualan Global: Insertion Sort (Iteratif) vs Merge Sort (Rekursif)

[![C++23](https://img.shields.io/badge/Engine-C%2B%2B23-00599C?logo=cplusplus)](src/engine/)
[![Python 3.12+](https://img.shields.io/badge/Dashboard-Python%20%2B%20Streamlit-FF4B4B?logo=streamlit)](src/dashboard/)
[![Strategy Pattern](https://img.shields.io/badge/Pattern-Strategy%20Pattern-2E8B57)](src/engine/include/sortbench/sort_strategy.hpp)
[![Linux PMU](https://img.shields.io/badge/Telemetry-Linux%20perf__event__open-FCC624?logo=linux)](src/engine/profiler/perf_counters.cpp)

Proyek analisis dan pembandingan algoritma **Insertion Sort (iteratif)** vs **Merge Sort (rekursif)** pada studi kasus **Fitur Urutkan Game berdasarkan Penjualan Global** (*dashboard internal publisher game*) dengan dataset Kaggle *Video Game Sales* ([`data/vgsales.csv`](data/vgsales.csv), 16.598 game).

---

## Daftar Isi

1. [Judul Proyek](#1-judul-proyek)
2. [Deskripsi Studi Kasus Permasalahan](#2-deskripsi-studi-kasus-permasalahan)
3. [Deskripsi Dua Algoritma yang Dipilih & Relevansinya](#3-deskripsi-dua-algoritma-yang-dipilih--relevansinya)
4. [Cara Menjalankan Aplikasi (Instalasi, Eksekusi & Panduan Uji Manual)](#4-cara-menjalankan-aplikasi)
5. [Screenshot Aplikasi yang Sedang Berjalan & Penjelasannya](#5-screenshot-aplikasi-yang-sedang-berjalan--penjelasannya)
6. [Grafik Perbandingan Running Time](#6-grafik-perbandingan-running-time)
7. [Tabel & Rangkuman Kelas Kompleksitas Algoritma](#7-tabel--rangkuman-kelas-kompleksitas-algoritma)
8. [Analisis Perbandingan Kedua Algoritma (Empiris vs Teori & Mini ADR)](#8-analisis-perbandingan-kedua-algoritma-empiris-vs-teori--mini-adr)
9. [Referensi](#9-referensi)

---

## 1. Judul Proyek

**Fitur Urutkan Game berdasarkan Penjualan Global (*Dashboard Internal Publisher Game*) — Analisis Perbandingan Algoritma Insertion Sort (Iteratif) vs Merge Sort (Rekursif)**

---

## 2. Deskripsi Studi Kasus Permasalahan

### 2.1 User Story & Konteks Bisnis

> **Sebagai** analis bisnis *publisher game*, **saya ingin** mengurutkan daftar game berdasarkan penjualan global (`Global_Sales`), **sehingga** saya dapat mengidentifikasi game dengan performa penjualan terbaik, menyaringnya berdasarkan `Genre` atau `Publisher`, serta mengevaluasi efisiensi algoritma pengurutan di berbagai skala data.

### 2.2 Dataset Asli (`data/vgsales.csv`)

- **Sumber**: Kaggle — [*Video Game Sales*](https://www.kaggle.com/datasets/gregorut/videogamesales) oleh Gregory Smith (`16.598` baris data valid, `11` kolom, 1,3 MB).
- **Kolom yang digunakan**: `Rank`, `Name`, `Platform`, `Year`, `Genre`, `Publisher`, dan **`Global_Sales`** (kunci pengurutan utama, dalam satuan juta kopi).
- **Temuan pembersihan & karakteristik dataset** (lengkap di [`data/NOTES.md`](data/NOTES.md)):
  - **123 baris** mengandung koma di dalam tanda kutip RFC 4180 (termasuk 14 `Publisher` seperti `"mixi, Inc"`), ditangani oleh parser CSV berbasis *state machine* di [`csv_loader.cpp`](src/engine/core/csv_loader.cpp).
  - **271 baris** memiliki `Year = N/A` (dimodelkan sebagai `std::optional<int>`) dan **58 baris** memiliki `Publisher = N/A`.
  - **98,50% baris (`16.349 / 16.598`) memiliki nilai `Global_Sales` kembar (*ties*)** karena hanya ada 623 nilai unik — menjadikan **stabilitas pengurutan** syarat mutlak agar urutan relatif game bernilai penjualan sama tidak teracak.
  - Berkas `vgsales.csv` aslinya sudah terurut *descending* (0 inversi), sehingga engine menyediakan [`ScenarioGenerator`](src/engine/core/scenario.cpp) deterministik (`seed` tetap) untuk membentuk 4 skenario uji sahih: `best` (terurut *descending*), `average` (acak), `worst` (terbalik / *ascending*), dan `incremental` (data terurut *descending* ditambah $k$ item baru).

### 2.3 Pemenuhan Requirement & Arsitektur Sistem

Aplikasi memisahkan **komputasi & pengukuran** dari **visualisasi** melalui kontrak JSON eksplisit agar overhead Python/UI tidak pernah mencemari waktu pengukuran:

```mermaid
flowchart LR
    subgraph PY["Python (uv) — Presentation & Analysis"]
        UI["Streamlit Web Dashboard (localhost:8501)"]
        AN["Analysis: Polars + NumPy + SciPy Curve Fit + Plotly"]
        RUN["engine_runner.py (subprocess wrapper)"]
    end

    subgraph CPP["C++23 — sortbench Engine"]
        CLI["CLI Layer (CLI11: info / sort / bench)"]
        DATA["CSV Loader (RFC 4180) + ScenarioGenerator"]
        STRAT["SortStrategy (Strategy Pattern + StrategyRegistry)"]
        PROF["Profiler: steady_clock + OpCounter + Linux PMU"]
        OUT["JSON / CSV Reporter"]
    end

    CSV[("data/vgsales.csv")]
    RES[("results/bench_summary.json & bench_raw.csv")]

    UI --> RUN -->|"spawn sortbench"| CLI
    CLI --> DATA --> STRAT
    PROF -.->|"membungkus hanya strategy.sort()"| STRAT
    STRAT --> OUT --> RES
    CSV --> DATA
    RES --> AN --> UI
```

- **Seluruh algoritma sort & validator ditulis manual** di C++23 tanpa `std::sort`, `std::stable_sort`, `std::ranges::sort`, `std::is_sorted`, `qsort`, maupun `sorted()`/`.sort()` Python pada data game.
- **Dasbor Web Server (`Streamlit`)** menyediakan menu interaktif *Sort Explorer*, *Benchmark Report* (laporan efisiensi + grafik interaktif), *Hardware Profile* (PMU Linux dengan *graceful degradation*), dan *ADR Insight*.

---

## 3. Deskripsi Dua Algoritma yang Dipilih & Relevansinya

Kedua algoritma mengimplementasikan satu antarmuka tunggal (**Strategy Pattern**) [`SortStrategy`](src/engine/include/sortbench/sort_strategy.hpp) dan didaftarkan di [`StrategyRegistry`](src/engine/include/sortbench/strategy_registry.hpp), sehingga kode pemanggil (`main.cpp` dan `BenchmarkHarness`) dapat menukar algoritma secara dinamis tanpa percabangan `if/else` tipe konkret:

```cpp
class SortStrategy {
public:
    virtual ~SortStrategy() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual AlgoKind kind() const noexcept = 0;
    virtual void sort(std::span<Game> data, OpCounter& ops) const = 0;
};
```

### 3.1 Insertion Sort (Iteratif) — [`insertion_sort.cpp`](src/engine/algorithms/insertion_sort.cpp)

- **Mekanisme kerja**: Mempertahankan prefix terurut `data[0..i-1]` dan pada setiap iterasi `i = 1..n-1` menyisipkan elemen `key = std::move(data[i])` ke posisi yang tepat dengan menggeser elemen sebelah kirinya ke kanan secara iteratif.
- **Arah & stabilitas**: Menggeser selama `data[j - 1].global_sales < key.global_sales` (operator `<` ketat, bukan `<=`). Ketika `Global_Sales` sama, pergeseran berhenti sehingga urutan relatif elemen kembar tetap terjaga (**stabil**).
- **Karakteristik**: *In-place* ($O(1)$ memori tambahan, `allocations = 0`, `max_depth = 0`), **adaptif** (berhenti cepat ketika data sudah/hampir terurut sehingga mencapai $O(n)$ dengan tepat $n - 1$ perbandingan pada *best case*), dan memiliki lokalitas cache L1 yang sangat baik.

### 3.2 Merge Sort (Rekursif) — [`merge_sort.cpp`](src/engine/algorithms/merge_sort.cpp)

- **Mekanisme kerja**: Menerapkan strategi *divide-and-conquer* secara rekursif — membagi rentang `[lo, hi)` menjadi dua paruh sama besar hingga berukuran $\le 1$, lalu menggabungkannya kembali dalam urutan *descending* melalui fungsi `merge()`.
- **Optimasi alokasi**: Menggunakan **satu buffer pra-alokasi** `std::vector<Game>(data.size())` di luar rekursi (`allocations = 1`) alih-alih mengalokasikan vektor baru di setiap panggilan rekursif. Kedalaman rekursi maksimum tercatat tepat $\lceil \log_2 n \rceil + 1$.
- **Arah & stabilitas**: Saat menggabungkan dua paruh terurut, elemen dari paruh kiri dipilih lebih dulu apabila `data[l].global_sales >= data[r].global_sales` (operator `>=`). Ini menjamin stabilitas penuh di seluruh level penggabungan.
- **Karakteristik**: *Non-adaptive* namun memiliki jaminan asimtotik ketat $\Theta(n \log n)$ pada *best*, *average*, maupun *worst case* dengan ruang tambahan $O(n)$.

### 3.3 Relevansi dengan Studi Kasus Publisher Game

1. **Stabilitas pada 98,50% data kembar**: Kedua algoritma secara alami stabil, sehingga game dengan `Global_Sales` identik (mis. 1.071 judul bernilai `0.02` juta kopi) mempertahankan urutan deterministiknya.
2. **Kontras rezim operasional katalog nyata**:
   - **Pengurutan katalog penuh/acak** (`n = 500..16.598`): Merepresentasikan kebutuhan *Merge Sort* agar performa tetap responsif di bawah ~12 ms tanpa lonjakan kuadratik.
   - **Filter sempit (`Genre` + `Publisher`) & *incremental update*** (menambahkan beberapa rilis game baru ke daftar yang sudah terurut): Merepresentasikan keunggulan nyata *Insertion Sort* yang adaptif dan bebas overhead alokasi heap.
3. **Nilai edukatif & arsitektural**: Membandingkan algoritma iteratif $O(n^2)$ adaptif melawan algoritma rekursif $O(n \log n)$ *divide-and-conquer* pada satu kontrak Strategy Pattern memungkinkan identifikasi *crossover point* ($n^*$) nyata serta mendasari desain hibrida di industri (seperti *Timsort*).

---

## 4. Cara Menjalankan Aplikasi

### 4.1 Prasyarat Sistem

- **OS**: **Linux** (native / WSL2) atau **Windows 10/11 (x64)**. Fitur hardware counter PMU Linux otomatis melakukan *graceful fallback* pada Windows/non-Linux tanpa error.
- **Kompiler C++23**:
  - **Linux**: GCC ≥ 14 (teruji di `g++ 15.2.0`) atau Clang ≥ 18 + libc++ 18.
  - **Windows**: Visual Studio 2022 ≥ 17.10 (MSVC C++23, workload *Desktop development with C++*) **atau** MSYS2 MinGW-w64 GCC ≥ 14.
- **Build Tools C++**: CMake ≥ 3.28, Ninja (opsional di Windows jika memakai preset Visual Studio `vs`), dan [vcpkg](https://github.com/microsoft/vcpkg) (disertakan sebagai *git submodule* di `vcpkg/`; tidak perlu `VCPKG_ROOT` eksternal).
- **Python**: [`uv`](https://docs.astral.sh/uv/) (mengelola Python ≥ 3.12 dan `.venv/` secara otomatis di Linux & Windows).

### 4.2 Quick Start (Clean Clone → Jalankan Lokal)

#### Linux / WSL2

```bash
# 1. Inisialisasi submodule vcpkg & build Engine C++23 (Release -O2)
git submodule update --init
cmake --preset release
cmake --build --preset release
ctest --test-dir build/release --output-on-failure

# 2. Sinkronisasi lingkungan Python (Streamlit, Polars, NumPy, SciPy, Plotly)
uv sync

# 3. (Opsional) Jalankan ulang benchmark penuh ke results/
#    Catatan: results/bench_summary.json & results/bench_raw.csv sudah di-commit siap pakai.
./build/release/sortbench bench --data data/vgsales.csv \
    --sizes 10,20,30,50,75,100,200,400,600,800,1000,2000,4000,8000 \
    --scenarios best,average,worst,incremental \
    --reps 31 --warmup 3 --seed 42 --incremental-k 5 --pmu auto --out results/

# 4. Jalankan Dasbor Web Server Streamlit
uv run streamlit run src/dashboard/app.py
```

#### Windows 10/11 (PowerShell)

```powershell
# 1. Inisialisasi submodule vcpkg
git submodule update --init

# 2a. Build Engine C++23 dengan Visual Studio 2022 (PowerShell biasa, tanpa perlu Ninja)
cmake --preset vs
cmake --build --preset vs-release
ctest --preset vs-release

# (Alternatif 2b: Jika memakai Developer PowerShell for VS 2022 atau MSYS2 MinGW + Ninja)
# cmake --preset release
# cmake --build --preset release
# ctest --preset release

# 3. Sinkronisasi lingkungan Python
uv sync

# 4. (Opsional) Uji CLI engine langsung
.\build\vs\Release\sortbench.exe info
.\build\vs\Release\sortbench.exe sort --data data\vgsales.csv --algo merge --n 500 --scenario average --top 10

# 5. Jalankan Dasbor Web Server Streamlit (otomatis mendeteksi sortbench.exe)
uv run streamlit run src/dashboard/app.py
```

Buka **`http://localhost:8501`** di browser untuk mengakses seluruh halaman dasbor (*Sort Explorer*, *Benchmark Report*, *Hardware Profile*, dan *ADR Insight*).

> **Catatan Hardware Counter PMU Linux (`perf_event_open`)**:
> Engine membaca counter user-space (`exclude_kernel=1`, `exclude_hv=1`) secara otomatis saat `--pmu auto`. Apabila kernel membatasi akses (mis. container terbatas atau non-Linux), engine **tetap berjalan normal** dengan timer + `OpCounter` (`metrics.pmu = null`) tanpa perlu `sudo` ataupun mengubah `/proc/sys/kernel/perf_event_paranoid`. Hasil eksperimen PMU yang sudah di-commit di `results/` tetap dapat dilihat penuh pada halaman *Hardware Profile*.

### 4.3 Panduan Uji Manual per Proses (Proses 0–6)

<details>
<summary><strong>Klik untuk membuka panduan verifikasi manual langkah demi langkah (Proses 0 s.d. Proses 6)</strong></summary>

#### Proses 0 — Setup & Build Environment (C++23 + Python)
```bash
git submodule update --init
cmake --preset debug && cmake --build --preset debug
cmake --preset release && cmake --build --preset release
uv sync
```
**Ekspektasi**: vcpkg memasang `cli11`, `nlohmann-json`, dan `gtest`; kedua preset selesai dengan **0 compiler warning** (`build/debug/sortbench` & `build/release/sortbench`); `uv sync` membentuk `.venv/`.

#### Proses 1 — Verifikasi Dataset (`data/vgsales.csv`)
```bash
ls -lh data/vgsales.csv
wc -l data/vgsales.csv
head -n 5 data/vgsales.csv
```
**Ekspektasi**: Ukuran ≈1,3 MB, total **16.599 baris** (1 header + 16.598 data game), 11 kolom termasuk `Global_Sales`, `Genre`, `Publisher`.

#### Proses 2 — Uji Core Engine, Algoritma Sort, & Unit Test C++23
```bash
ctest --test-dir build/debug --output-on-failure
ctest --test-dir build/release --output-on-failure
```
**Ekspektasi**: **38/38** unit test GoogleTest `Passed` pada kedua preset (mencakup *descending*, **stabilitas** pada nilai kembar, paritas Insertion vs Merge, `n = 0/1`, akurasi `OpCounter`, RFC 4180 CSV loader, `ScenarioGenerator`, `BenchmarkHarness`, dan JSON/CSV reporter).

#### Proses 3 — Uji Profiler & Hardware Counter PMU Linux
```bash
./build/release/sortbench info --json
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --top 5 --pmu off --json
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --top 5 --pmu auto --json
```
**Ekspektasi**: `info --json` valid; `--pmu off` menghasilkan `metrics.pmu: null`; `--pmu auto` selalu exit `0` dan mengeluarkan JSON bersih di `stdout`.

#### Proses 4 — Uji CLI `sort` & `bench` (Kontrak JSON & CSV)
```bash
# Insertion best case (n=500 -> comparisons == 499, allocations == 0)
./build/release/sortbench sort --data data/vgsales.csv --algo insertion --n 500 --scenario best --top 5 --pmu off --json

# Merge dengan filter Genre + Publisher
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --genre Action --publisher Nintendo --top 10 --pmu auto --json

# Smoke benchmark ke /tmp agar tidak menimpa results/
./build/release/sortbench bench --data data/vgsales.csv --sizes 100,200,400,600,800,1000 --scenarios best,average,worst,incremental --reps 7 --seed 42 --pmu auto --out /tmp/sortbench_test
wc -l /tmp/sortbench_test/bench_raw.csv   # ekspektasi: 1 + (2*4*6*7) = 337 baris
rm -rf /tmp/sortbench_test
```

#### Proses 5 — Uji Python Analysis & Dasbor Web Streamlit
```bash
uv run pytest -v
uv run ruff check src/dashboard
uv run ruff format --check src/dashboard
uv run streamlit run src/dashboard/app.py
```
**Ekspektasi**: `11/11` test pytest lulus; `ruff` 0 pelanggaran; seluruh 5 halaman (`app.py`, `Sort Explorer`, `Benchmark Report`, `Hardware Profile`, `ADR Insight`) berjalan normal di `http://localhost:8501`.

#### Proses 6 — Audit Kepatuhan Spesifikasi (Larangan Built-in Sort)
```bash
# Harus menghasilkan 0 baris (exit code 1 dari grep)
grep -rnE "std::(ranges::)?(stable_|partial_)?sort|std::(ranges::)?is_sorted|\bqsort\b" src/engine/
grep -rnE "\bsorted\s*\(|\.sort\s*\(|np\.sort\s*\(" src/dashboard/
```
**Ekspektasi**: Kedua perintah `grep` tidak mencetak satu baris pun.

</details>

---

## 5. Screenshot Aplikasi yang Sedang Berjalan & Penjelasannya

Seluruh tangkapan layar berikut diambil langsung dari dasbor web server `Streamlit` yang berjalan secara lokal dan terhubung ke binary C++23 `build/release/sortbench`.

### 5.1 Halaman Utama (`app.py`) — Ringkasan Status Engine & Lingkungan

![Halaman Utama Dasbor sortbench](screenshots/ui_home.png)

Menampilkan 4 indikator kesiapan sistem secara *real-time* dari subcommand `sortbench info --json`: status binary C++23 (`Siap`), ketersediaan Hardware PMU Linux (`Aktif` pada `AMD Ryzen 5 6600H`), ketersediaan dataset `data/vgsales.csv`, serta status hasil benchmark di `results/`, beserta detail kompiler (`g++ 15.2.0`), flag optimasi (`-O2 -march=native -fno-omit-frame-pointer`), dan algoritma terdaftar di `StrategyRegistry`.

### 5.2 Halaman 1 — `Sort Explorer` (Fitur Utama User Story)

![Halaman Sort Explorer](screenshots/ui_sort_explorer.png)

Memungkinkan analis bisnis memilih algoritma melalui kontrak `SortStrategy` (`Insertion Sort` atau `Merge Sort`), menentukan ukuran sampel `n`, skenario input (`best`/`average`/`worst`/`incremental`), serta memfilter berdasarkan `Genre` dan `Publisher`. Tombol **Bandingkan Insertion vs Merge** mengeksekusi kedua algoritma pada input identik — pada contoh di atas (`n = 500`, skenario `average`), `Merge Sort` mencatat **307,97 µs** (`3.850` perbandingan, `1` alokasi, kedalaman `10`) dibandingkan `Insertion Sort` sebesar **1,459 ms** (`59.979` perbandingan, `0` alokasi), atau **4,74× lebih cepat**, disertai metrik PMU (`CPU Cycles`, `Instructions`, `IPC`, `LLC Misses`, `Branch Misses`), status validasi `✓ Valid`, dan tabel Top-N game terlaris.

### 5.3 Halaman 2 — `Benchmark Report` (Laporan Efisiensi & Curve Fitting)

![Halaman Benchmark Report](screenshots/ui_benchmark_report.png)

Menyajikan laporan efisiensi interaktif berbasis Plotly dari `results/bench_summary.json`, dilengkapi kontrol sidebar untuk menjalankan ulang benchmark langsung ke engine C++23, ringkasan konfigurasi (`reps = 31`, `seed = 42`, `112` konfigurasi), grafik waktu median (+ pita IQR `p25–p75`) vs $n$, grafik perbandingan kunci vs $n$, serta plot *log-log* dengan hasil *curve fitting* SciPy dan koefisien determinasi $R^2$.

### 5.4 Halaman 3 — `Hardware Profile` (Telemetri PMU Linux)

![Halaman Hardware Profile](screenshots/ui_hardware_profile.png)

Menampilkan profil mikroarsitektur CPU langsung dari syscall `perf_event_open` Linux — meliputi **IPC** (*Instructions per Cycle*), **LLC / Cache Misses**, dan **Branch Misses** lintas ukuran `n` — serta snapshot metrik pada ukuran terbesar (`n = 8.000`). Apabila benchmark dijalankan dengan `--pmu off` atau di lingkungan tanpa akses PMU, halaman ini menampilkan pesan *graceful degradation* secara ramah tanpa error.

### 5.5 Halaman 4 — `ADR Insight` (Crossover Point & Matriks Keputusan)

![Halaman ADR Insight](screenshots/ui_adr_insight.png)

Mendeteksi secara otomatis *crossover point* ($n^*$) di mana Insertion Sort mulai disalip Merge Sort pada tiap skenario (`n ≈ 67` untuk `average`, `n ≈ 15` untuk `worst`, serta dominasi Insertion Sort di `best` dan `incremental`), memvisualisasikan rasio waktu $t_{\text{Insertion}} / t_{\text{Merge}}$ terhadap garis batas impas (`y = 1,0`), dan merangkum matriks keputusan arsitektur (Mini ADR).

---

## 6. Grafik Perbandingan Running Time

Eksperimen dilakukan pada build `Release` (`g++ 15.2.0`, `-O2 -march=native -fno-omit-frame-pointer`), CPU `AMD Ryzen 5 6600H with Radeon Graphics`, terikat ke satu core (`taskset -c 2`), `warmup = 3`, `R = 31` pengulangan, `seed = 42`, pada 14 ukuran input (`10, 20, 30, 50, 75, 100, 200, 400, 600, 800, 1000, 2000, 4000, 8000`) × 4 skenario × 2 algoritma (`112` konfigurasi, `3.472` sampel mentah di [`results/bench_raw.csv`](results/bench_raw.csv)).

### 6.1 Waktu Eksekusi Median (+ Pita IQR p25–p75) vs Ukuran Input (`n`)

![Grafik Waktu Eksekusi vs n untuk Best, Average, Worst](screenshots/time_vs_n_scenarios.png)

### 6.2 Jumlah Perbandingan Kunci (`Global_Sales`) vs Ukuran Input (`n`)

![Grafik Jumlah Perbandingan vs n](screenshots/comparisons_vs_n.png)

### 6.3 Skala Log-Log & *Curve Fitting* Teoretis ($a \cdot n^2$ vs $a \cdot n \log_2 n$)

![Grafik Skala Log-Log dan Curve Fit SciPy](screenshots/time_vs_n_loglog.png)

### 6.4 Rasio Waktu ($t_{\text{Insertion}} / t_{\text{Merge}}$), *Crossover Point* ($n^*$), & Skenario *Incremental*

![Grafik Crossover Point dan Skenario Incremental](screenshots/crossover_and_incremental.png)

### 6.5 Profil Hardware PMU Linux (IPC, LLC Misses, Branch Misses vs `n`)

![Grafik Profil Hardware PMU Linux](screenshots/hardware_profile.png)

---

## 7. Tabel & Rangkuman Kelas Kompleksitas Algoritma

### 7.1 Rangkuman Kompleksitas Teoretis & Karakteristik

| Dimensi | Insertion Sort (Iteratif) | Merge Sort (Rekursif) |
|---|---|---|
| **Jenis Implementasi** | Iteratif (`AlgoKind::Iterative`) | Rekursif *Divide-and-Conquer* (`AlgoKind::Recursive`) |
| **Time Complexity — Best Case** | $O(n)$ (tepat $n - 1$ perbandingan) | $\Theta(n \log n)$ |
| **Time Complexity — Average Case** | $\Theta(n^2)$ ($\approx n^2 / 4$ perbandingan) | $\Theta(n \log n)$ |
| **Time Complexity — Worst Case** | $\Theta(n^2)$ (hingga $n(n-1)/2$ perbandingan) | $\Theta(n \log n)$ |
| **Time Complexity — Incremental ($k$ item baru)** | $O(n + k \cdot n)$ (adaptif) | $\Theta(n \log n)$ (non-adaptif) |
| **Space Complexity (Tambahan)** | $O(1)$ (*in-place*) | $O(n)$ (1× buffer pra-alokasi + $O(\log n)$ call stack) |
| **Jumlah Alokasi Heap (`allocations`)** | `0` | `1` (buffer tunggal ukuran `n`) |
| **Max Recursion Depth (`max_depth`)** | `0` | $\lceil \log_2 n \rceil + 1$ (mis. `14` pada $n = 8.000$) |
| **Stabilitas (`Global_Sales` kembar)** | **Stabil** (perbandingan ketat `<`) | **Stabil** (pilih kiri saat `>=`) |
| **Adaptif terhadap urutan awal** | **Ya** | **Tidak** |

### 7.2 Cuplikan Data Empiris Kunci (`results/bench_summary.json`, Median dari `R = 31`)


| Skenario              |     $n$ |        Insertion Median |              Merge Median | Rasio $t_{Ins} / t_{Mrg}$ |     Perbandingan (Ins vs Mrg) |     LLC Misses (Ins vs Mrg) |     Branch Misses (Ins vs Mrg) |
| --------------------- | ------: | ----------------------: | ------------------------: | ------------------------: | ----------------------------: | --------------------------: | -----------------------------: |
| `best`                |   $100$ |   $\mathbf{3,91 \mu s}$ |             $33,01 \mu s$ |          $\mathbf{0,12×}$ |                 $99$ vs $316$ |                $10$ vs $39$ |                    $2$ vs $54$ |
| `best`                | $1.000$ |  $\mathbf{39,33 \mu s}$ |            $625,48 \mu s$ |          $\mathbf{0,06×}$ |              $999$ vs $4.932$ |            $162$ vs $1.630$ |              $231$ vs $18.835$ |
| `best`                | $8.000$ | $\mathbf{505,15 \mu s}$ |          $7.090,49 \mu s$ |          $\mathbf{0,07×}$ |           $7.999$ vs $51.456$ |           $747$ vs $22.873$ |          $24.785$ vs $259.845$ |
| `average`             |    $50$ |  $\mathbf{11,99 \mu s}$ |             $19,65 \mu s$ |          $\mathbf{0,61×}$ |                $658$ vs $219$ |                $9$ vs $158$ |                   $82$ vs $22$ |
| `average`             |    $75$ |           $22,92 \mu s$ |    $\mathbf{19,11 \mu s}$ |          $\mathbf{1,20×}$ |              $1.330$ vs $377$ |                 $8$ vs $40$ |                 $143$ vs $100$ |
| `average`             |   $100$ |           $42,42 \mu s$ |    $\mathbf{26,31 \mu s}$ |          $\mathbf{1,61×}$ |              $2.391$ vs $544$ |                $20$ vs $59$ |                  $375$ vs $75$ |
| `average`             | $1.000$ |        $4.725,20 \mu s$ |   $\mathbf{774,92 \mu s}$ |          $\mathbf{6,10×}$ |          $244.356$ vs $8.663$ |         $26.664$ vs $3.132$ |           $44.219$ vs $15.620$ |
| `average`             | $8.000$ |      $323.487,78 \mu s$ | $\mathbf{5.411,41 \mu s}$ |         $\mathbf{59,78×}$ |      $15.745.126$ vs $92.879$ |     $1.580.524$ vs $20.333$ |       $5.113.895$ vs $153.047$ |
| `worst`               |    $10$ |   $\mathbf{1,24 \mu s}$ |              $2,04 \mu s$ |          $\mathbf{0,61×}$ |                  $45$ vs $20$ |                 $4$ vs $38$ |                     $5$ vs $3$ |
| `worst`               |    $20$ |            $4,68 \mu s$ |     $\mathbf{3,99 \mu s}$ |          $\mathbf{1,17×}$ |                 $189$ vs $50$ |                $99$ vs $27$ |                    $33$ vs $4$ |
| `worst`               | $1.000$ |        $8.992,69 \mu s$ |   $\mathbf{442,35 \mu s}$ |         $\mathbf{20,33×}$ |          $490.607$ vs $5.693$ |         $49.354$ vs $1.274$ |           $119.041$ vs $9.364$ |
| `worst`               | $8.000$ |      $663.998,37 \mu s$ | $\mathbf{5.047,21 \mu s}$ |        $\mathbf{131,56×}$ |      $31.357.742$ vs $58.492$ |     $2.524.603$ vs $18.374$ |      $13.010.508$ vs $107.230$ |
| `incremental` ($k=5$) |   $100$ |   $\mathbf{6,81 \mu s}$ |             $27,02 \mu s$ |          $\mathbf{0,25×}$ |                $327$ vs $331$ |                $13$ vs $55$ |                  $22$ vs $105$ |
| `incremental` ($k=5$) | $1.000$ |  $\mathbf{93,05 \mu s}$ |            $434,28 \mu s$ |          $\mathbf{0,21×}$ |            $4.003$ vs $4.966$ |            $289$ vs $1.452$ |             $1.308$ vs $8.869$ |
| `incremental` ($k=5$) | $8.000$ | $\mathbf{706,02 \mu s}$ |          $6.033,83 \mu s$ |          $\mathbf{0,12×}$ |          $23.483$ vs $51.502$ |         $1.983$ vs $22.177$ |          $24.167$ vs $162.084$ |
### 7.3 Validasi Statistik *Curve Fitting* SciPy ($R^2$)

| Algoritma        | Skenario      | Model Teoretis            | $R^2$ (Asimtotik $0$-Intercept) | $R^2$ (OLS Penuh)   | $R^2$ Model Pembanding |
| ---------------- | ------------- | ------------------------- | ------------------------------: | ------------------: | ---------------------: |
| `Insertion Sort` | `best`        | Linear ($a \cdot n$)      | $0,9943$                        | $0,9966$            | $n\log n$: $0,9985$    | 
| `Insertion Sort` | `average`     | Kuadratik ($a \cdot n^2$) | $\mathbf{0,9993}$               | $\mathbf{0,9998}$   | $n\log n$: $0,9356$    |
| `Insertion Sort` | `worst`       | Kuadratik ($a \cdot n^2$) | $\mathbf{0,9996}$               | $\mathbf{0,9999}$   | $n\log n$: $0,9376$    |
| `Insertion Sort` | `incremental` | Linear ($a \cdot n$)      | $0,9967$                        | $0,9972$            | $n\log n$: $0,9981$    |
| `Merge Sort`     | `best`        | $a \cdot n \log_2 n$      | $\mathbf{0,9997}$               | $\mathbf{0,9999}$   | —                      |
| `Merge Sort`     | `average`     | $a \cdot n \log_2 n$      | $\mathbf{0,9974}$               | $\mathbf{0,9978}$   | —                      |
| `Merge Sort`     | `worst`       | $a \cdot n \log_2 n$      | $\mathbf{0,9995}$               | $\mathbf{0,9997}$   | —                      |
| `Merge Sort`     | `incremental` | $a \cdot n \log_2 n$      | $\mathbf{0,9953}$               | $\mathbf{0,9957}$   | —                      |

---

## 8. Analisis Perbandingan Kedua Algoritma (Empiris vs Teori & Mini ADR)

### 8.1 Kesesuaian Hasil Empiris dengan Teori Asimtotik

Hasil pengukuran di `results/bench_summary.json` mengonfirmasi prediksi teori kompleksitas dengan akurasi sangat tinggi (median variabilitas antar-repetisi `IQR/median = 9,79%` pada `R = 31`):

1. **Pertumbuhan Kuadratik $O(n^2)$ vs $O(n \log n)$**:
   - Pada skenario `average` dan `worst`, plot *log-log* ([§6.3](#63-skala-log-log--curve-fitting-teoretis-a-cdot-n2-vs-a-cdot-n-log_2-n)) memperlihatkan garis Insertion Sort memiliki kemiringan (*slope*) $\approx 2$ dengan kecocokan $a \cdot n^2$ mencapai **$R^2 = 0{,}9993$** (`average`) dan **$R^2 = 0{,}9996$** (`worst`), sedangkan model $n \log n$ gagal menjelaskan kurva tersebut ($R^2 \approx 0{,}936$).
   - Ketika ukuran input digandakan 2× dari `n = 4.000` ke `n = 8.000`, waktu Insertion Sort melonjak **4,46×** (`72,56 ms → 323,49 ms` pada `average`) dan **4,32×** (`153,70 ms → 664,00 ms` pada `worst`) — sesuai hukum kuadratik $2^2 = 4$ (sedikit di atas 4× akibat tekanan cache LLC).
   - Sebaliknya, Merge Sort hanya meningkat **2,18×** (`2,48 ms → 5,41 ms` pada `average`), tepat mengikuti $(2n \log_2 2n) / (n \log_2 n) \approx 2{,}17$, dengan $R^2 > 0{,}997$ di seluruh skenario. Pada `n = 8.000`, Merge Sort unggul **59,78×** (`average`) dan **131,56×** (`worst`).
2. **Jumlah Perbandingan Teoretis vs Aktual**:
   - Pada `best`, Insertion Sort mencatat tepat **$n - 1$** perbandingan (`99` pada `n = 100`, `999` pada `n = 1.000`, `7.999` pada `n = 8.000`) — 100% identik dengan teori.
   - Pada `worst`, jumlah perbandingan Insertion Sort sedikit di bawah batas teoritis maksimum $n(n-1)/2$ (`31.357.742` vs `31.996.000` pada `n = 8.000`, selisih `-2,0%`). **Penyebab empiris unik dataset**: karena 98,50% game di `vgsales.csv` memiliki nilai `Global_Sales` kembar dan kondisi pergeseran menggunakan `<` ketat (stabil), elemen bernilai sama tidak perlu digeser melewati kembarannya!
3. **Skenario `best` & `incremental` (Sifat Adaptif)**:
   - Insertion Sort secara konsisten mengalahkan Merge Sort di seluruh rentang `n = 10..8.000`: hingga **~14× lebih cepat** pada `best` (`505,15 µs` vs `7.090,49 µs` di `n = 8.000`) dan **8,55× lebih cepat** pada `incremental` (`k = 5`: `706,02 µs` vs `6.033,83 µs`). Merge Sort tetap menjalankan pembelahan & penyalinan penuh $\Theta(n \log n)$ karena sifatnya non-adaptif.

### 8.2 Analisis *Crossover Point* ($n^*$) & Profil Hardware PMU Linux

Di luar analisis Big-O murni, pengamatan *crossover point* dan hardware counter PMU Linux (`perf_event_open`) mengungkap fenomena tingkat mesin yang tidak terlihat dari hitungan perbandingan semata:

- ***Crossover point* empiris**:
  - Skenario `average` (acak): **$n^* \approx 66{,}7$**. Pada `n = 50`, Insertion Sort melakukan **3× lebih banyak perbandingan** (`658` vs `219`), namun **1,64× lebih cepat** (`11,99 µs` vs `19,65 µs`).
  - Skenario `worst` (terbalik): **$n^* \approx 15{,}4$** (Insertion unggul pada `n = 10`: `1,24 µs` vs `2,04 µs`).
- **Penjelasan mikroarsitektur dari PMU**:
  - **Di bawah $n^*$ (`average, n = 50`)**: Insertion Sort beroperasi *in-place* (`allocations = 0`, `max_depth = 0`) sepenuhnya di L1 cache — hanya mencatat **9 LLC misses** dengan **IPC = 3,16**. Sebaliknya, alokasi buffer tambahan Merge Sort (`std::vector<Game>(50)`) memicu **158 LLC misses** (17,5× lebih tinggi) dan menurunkan **IPC ke 1,98**.
  - **Di atas $n^*$ (`average, n = 8.000`)**: Ketika array struct `Game` melampaui kapasitas cache L1/L2, pergeseran $O(n^2)$ Insertion Sort (`15,75 juta` *moves*) memicu **1.580.524 LLC misses** (77,7× lebih banyak dari Merge Sort sebesar `20.333`) dan **5.113.895 branch misses** (33,4× lebih banyak dari Merge Sort sebesar `153.047`).
  - **Pada `incremental` (`n = 8.000`, `k = 5`)**: Pola akses Insertion Sort hampir sepenuhnya sekuensial, menekan **LLC misses ke 1.983** (11,2× lebih rendah dari Merge Sort sebesar `22.177`) dan **branch misses ke 24.167** (6,7× lebih rendah dari `162.084`).

### 8.3 Ringkasan Mini ADR — Kapan Insertion Sort Lebih Menguntungkan?

Keputusan arsitektur lengkap terdokumentasi di **[`docs/ADR-001-insertion-vs-merge.md`](docs/ADR-001-insertion-vs-merge.md)**:

| Kondisi Beban Kerja | Rekomendasi Algoritma | Dasar Empiris |
|---|---|---|
| **Katalog umum / urutan acak / tidak diketahui (`n ≥ 64`)** | **Merge Sort (Default)** | Jaminan $\Theta(n \log n)$, `5,41 ms` di `n = 8.000` (59,8×–131,6× lebih cepat dari Insertion Sort), stabil penuh. |
| **Subset hasil filter sangat kecil (`n ≤ 64` acak, `n ≤ 15` terbalik)** | **Insertion Sort** | Di bawah *crossover point* ($n^* \approx 66{,}7$); 0 alokasi heap, 17,5× lebih sedikit LLC misses, 1,64× lebih cepat di `n = 50`. |
| **Data sudah/hampir terurut atau *incremental append* ($k \ll n$)** | **Insertion Sort** | Sifat adaptif $O(n + k \cdot n)$; **8,55×–14× lebih cepat** di `n = 8.000` dengan 91% lebih sedikit LLC misses. |
| **Evolusi Sistem Produksi (*Timsort-style*)** | **Hybrid Merge + Insertion (cutoff $K \in [32, 64]$)** | Menggunakan Merge Sort di level atas dan Insertion Sort untuk subarray $\le 64$ elemen — selaras dengan ambang *minrun* `32..64` pada Timsort. |

---

## 9. Referensi

1. Cormen, T. H., Leiserson, C. E., Rivest, R. L., & Stein, C. (2022). *Introduction to Algorithms* (4th ed.). MIT Press. (Bab 2: *Getting Started — Insertion Sort & Merge Sort*).
2. Knuth, D. E. (1998). *The Art of Computer Programming, Volume 3: Sorting and Searching* (2nd ed.). Addison-Wesley. (Bagian 5.2.1 *Sorting by Insertion* & 5.2.4 *Sorting by Merging*).
3. Sedgewick, R., & Wayne, K. (2011). *Algorithms* (4th ed.). Addison-Wesley. (Bagian 2.1 *Elementary Sorts* & 2.2 *Mergesort*, termasuk *cutoff to insertion sort*).
4. Peters, T. (2002). *listsort.txt — Timsort Description*. CPython Documentation. <https://github.com/python/cpython/blob/main/Objects/listsort.txt>
5. Smith, G. (2016). *Video Game Sales Dataset (`vgsales.csv`)*. Kaggle. <https://www.kaggle.com/datasets/gregorut/videogamesales>
6. Linux Programmer's Manual. *`perf_event_open(2)` — Set up performance monitoring*. <https://man7.org/linux/man-pages/man2/perf_event_open.2.html>
7. ISO/IEC 14882:2024. *Programming Languages — C++ (C++23 Standard)*. International Organization for Standardization.
8. Gamma, E., Helm, R., Johnson, R., & Vlissides, J. (1994). *Design Patterns: Elements of Reusable Object-Oriented Software*. Addison-Wesley. (*Strategy Pattern*).
9. Dokumentasi Pustaka & Tooling: [CMake](https://cmake.org/documentation/), [vcpkg](https://learn.microsoft.com/en-us/vcpkg/), [CLI11](https://cliutils.github.io/CLI11/book/), [nlohmann/json](https://json.nlohmann.me/), [GoogleTest](https://google.github.io/googletest/), [uv](https://docs.astral.sh/uv/), [Streamlit](https://docs.streamlit.io/), [Polars](https://docs.pola.rs/), [SciPy `curve_fit`](https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.curve_fit.html), dan [Plotly](https://plotly.com/python/).
