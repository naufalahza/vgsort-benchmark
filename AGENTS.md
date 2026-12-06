# AGENTS.md — `sortbench` (Video Game Sales Sorting & Benchmarking)

Panduan utama bagi agent yang mengembangkan, menguji, dan mengaudit proyek **Fitur Urutkan Game berdasarkan Penjualan Global — Insertion Sort (iteratif) vs Merge Sort (rekursif)** sesuai spesifikasi di `app-spec.md`.

---

## 1. Ringkasan & Prinsip Arsitektur

Aplikasi terdiri dari dua dunia yang terpisah jelas melalui kontrak JSON:

1. **Engine C++23 (`sortbench`)** — memuat dataset `data/vgsales.csv`, membentuk skenario uji, menjalankan algoritma sort via **Strategy Pattern**, mengukur waktu + `OpCounter` + hardware PMU Linux (`perf_event_open`), dan menulis hasil JSON/CSV.
2. **Dasbor Python (`uv` + Streamlit)** — memanggil binary `sortbench` via `subprocess`, melakukan analisis statistik (Polars, NumPy, SciPy curve fit), dan merender visualisasi interaktif (Plotly + ekspor PNG Kaleido).

**Prinsip wajib:**
- **C++ mengukur, Python menampilkan.** Timing hanya membungkus `strategy.sort(span, ops)`; overhead load CSV, copy input, subprocess, JSON, dan render UI tidak pernah masuk pengukuran.
- **Kontrak data eksplisit.** Skema JSON antara CLI `sortbench` dan `src/dashboard/` menjadi sumber kebenaran tunggal.
- **Strategy Pattern.** Kode pemanggil (CLI, `BenchmarkHarness`) tidak boleh mengenal tipe konkret algoritma di luar `StrategyRegistry`.
- **Degradasi anggun (graceful degradation).** Bila PMU Linux tidak tersedia (`perf_event_paranoid > 1`, WSL, container, non-Linux), engine tetap jalan normal dengan timer + `OpCounter` dan UI menyembunyikan/menonaktifkan panel PMU secara ramah.

---

## 2. Aturan Non-Negotiable (Ringkasan)

Sebelum menulis atau mengubah kode, **WAJIB** mematuhi aturan modular di folder `.rules/`:

| File Aturan | Ruang Lingkup | Kapan Dibaca |
|---|---|---|
| [`.rules/01-academic-compliance.md`](.rules/01-academic-compliance.md) | Larangan sort bawaan, arah descending, stabilitas, kolom wajib, checklist kepatuhan | **Selalu** sebelum menulis algoritma, validator, skenario, atau audit akhir |
| [`.rules/02-cpp-engine.md`](.rules/02-cpp-engine.md) | C++23, Strategy Pattern, `OpCounter`, parser CSV, CMake/vcpkg, GoogleTest | Saat menyentuh `src/engine/`, `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json` |
| [`.rules/03-benchmarking-pmu.md`](.rules/03-benchmarking-pmu.md) | Metodologi pengukuran (warm-up, `R=31`, median/IQR, DCE), Linux `perf_event_open` RAII + fallback | Saat menyentuh `src/engine/profiler/`, menjalankan benchmark, atau mengolah data mentah |
| [`.rules/04-json-contract-and-dashboard.md`](.rules/04-json-contract-and-dashboard.md) | Skema CLI/JSON (`sort`, `bench`, `info`), `results/`, Streamlit, Polars/SciPy/Plotly, `uv` | Saat menyentuh `src/engine/report/`, `src/engine/main.cpp`, atau `src/dashboard/` |

**Larangan keras (tanpa pengecualian):**
- **DILARANG** memakai `std::sort`, `std::stable_sort`, `std::partial_sort`, `std::ranges::sort`, `std::ranges::stable_sort`, `std::is_sorted`, `qsort`, maupun `sorted()` / `.sort()` / `df.sort()` untuk mengurutkan atau memvalidasi data game di jalur fitur sort. Tulis fungsi `is_sorted_desc(...)` sendiri.
- **DILARANG** mewajibkan pengguna/asisten mengubah `/proc/sys/kernel/perf_event_paranoid` atau menjalankan dengan `sudo`.

---

## 3. Struktur Repositori Target

```text
.
├── AGENTS.md
├── .gitmodules
├── .rules/                        ← aturan modular per domain
├── skills/                        ← skill khusus proyek (+ system)
├── README.md                      ← laporan proyek (10 poin wajib)
├── docs/
│   └── ADR-001-insertion-vs-merge.md
├── CMakeLists.txt
├── CMakePresets.json
├── vcpkg/                         ← git submodule (microsoft/vcpkg)
├── vcpkg.json
├── pyproject.toml
├── uv.lock
├── data/
│   └── vgsales.csv                ← dataset Kaggle (±16.600 baris)
├── results/                       ← output benchmark (bench_raw.csv, bench_summary.json — di-commit)
├── screenshots/                   ← PNG grafik & screenshot UI untuk README
└── src/
    ├── engine/                    ← C++23
    │   ├── include/sortbench/     (game.hpp, sort_strategy.hpp, op_counter.hpp, ...)
    │   ├── core/                  (csv_loader.cpp, scenario.cpp)
    │   ├── algorithms/            (insertion_sort.cpp, merge_sort.cpp)
    │   ├── profiler/              (benchmark.cpp, perf_counters.cpp)
    │   ├── report/                (json_reporter.cpp)
    │   ├── tests/                 (test_sorts.cpp, test_scenario.cpp)
    │   └── main.cpp
    └── dashboard/                 ← Python (uv + Streamlit)
        ├── app.py
        ├── pages/
        │   ├── 1_Sort_Explorer.py
        │   ├── 2_Benchmark_Report.py
        │   ├── 3_Hardware_Profile.py
        │   └── 4_ADR_Insight.py
        ├── engine_runner.py
        └── analysis.py
```

> **Catatan kondisi awal repo:** Pada tahap setup awal, file `vgsales.csv` berada di root repositori (bersama artefak Windows `vgsales.csv:Zone.Identifier`). Pindahkan ke `data/vgsales.csv` dan hapus `vgsales.csv:Zone.Identifier` pada Tahap 0/1.

---

## 4. Perintah Build, Test, Lint, dan Run

### Engine C++23 (CMake ≥ 3.28 + Ninja + vcpkg submodule)

```bash
# Inisialisasi submodule vcpkg (bila repo di-clone tanpa --recurse-submodules)
git submodule update --init

# Configure & build (debug / release; vcpkg di-bootstrap otomatis oleh CMake bila perlu)
cmake --preset debug
cmake --build --preset debug
ctest --test-dir build/debug --output-on-failure

cmake --preset release
cmake --build --preset release
ctest --test-dir build/release --output-on-failure

# Jalankan CLI
./build/release/sortbench info
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 500 --scenario random --json
./build/release/sortbench bench --data data/vgsales.csv \
    --sizes 100,200,400,600,800,1000 --reps 31 --pmu auto --out results/

# Formatting & static analysis (jika terpasang)
clang-format -i src/engine/**/*.{hpp,cpp}
clang-tidy -p build/debug src/engine/**/*.cpp
```

### Dasbor & Analisis Python (`uv`, Python ≥ 3.12)

```bash
uv sync
uv run pytest
uv run ruff check src/dashboard
uv run ruff format --check src/dashboard
uv run streamlit run src/dashboard/app.py
```

---

## 5. Skill Proyek Tersedia

Gunakan skill yang relevan sebelum mengerjakan tugas spesifik:

- **`cpp-sort-algorithm`** (`skills/cpp-sort-algorithm/SKILL.md`) — implementasi, instrumentasi `OpCounter`, dan unit test algoritma sort berbasis `SortStrategy` (stabil, descending, tanpa sort bawaan).
- **`pmu-perf-profiler`** (`skills/pmu-perf-profiler/SKILL.md`) — implementasi, pengujian, dan debugging wrapper RAII `perf_event_open` Linux beserta fallback `std::expected`.
- **`benchmark-experiment`** (`skills/benchmark-experiment/SKILL.md`) — eksekusi eksperimen benchmark terkontrol, curve fitting SciPy ($a \cdot n^2$ vs $a \cdot n \log n$), identifikasi crossover point, dan ekspor PNG ke `screenshots/`.
- **`compliance-audit`** (`skills/compliance-audit/SKILL.md`) — audit menyeluruh terhadap seluruh syarat spesifikasi (`app-spec.md` §7.1), grep larangan sort bawaan, skema JSON, test, README, dan ADR.

Untuk ADR dan dokumentasi umum, kombinasikan dengan skill global `architecture`, `documentation`, `code-review`, atau `testing-strategy`.

---

## 6. Tahapan Pengerjaan & Definition of Done

Ikuti urutan tahap dari `app-spec.md` §7 agar kontrak dan verifikasi selalu terjaga:

| # | Tahap | Definition of Done |
|---|---|---|
| 0 | **Setup** | `CMakeLists.txt`, `CMakePresets.json`, `vcpkg/` (submodule), `vcpkg.json`, `pyproject.toml`, `.gitignore`; `cmake --preset release` & `uv sync` berhasil |
| 1 | **Data** | `data/vgsales.csv` bersih di lokasi target, `Zone.Identifier` dibuang, edge case (`Year=N/A`, tanda kutip, CRLF, nilai kembar) terdokumentasi |
| 2 | **Core Engine** | `Game`, CSV loader (`std::expected`), `SortStrategy`, `StrategyRegistry`, `InsertionSort`, `MergeSort`, `OpCounter`, `ScenarioGenerator`; seluruh GoogleTest lulus (terurut desc, stabil, `n=0/1`/duplikat, counter akurat) |
| 3 | **Profiler + PMU** | Timer `steady_clock`, `BenchmarkHarness` (warm-up, copy input, `R=31`, median/IQR, anti-DCE), `PerfCounterGroup` RAII + fallback anggun |
| 4 | **CLI + Kontrak** | Subcommand `sort`, `bench`, `info` (CLI11); skema JSON final & sampel output terverifikasi |
| 5 | **Dashboard** | `engine_runner.py`, `analysis.py`, `app.py` + 4 halaman di `src/dashboard/pages/`, `st.cache_data`, fallback UI saat PMU off |
| 6 | **Eksperimen** | Benchmark ≥ 6 ukuran wajib (`100..1000`) × 3 skenario × 2 algoritma + ukuran ekstra (`2000..16000`) + skenario inkremental; `results/` final & grafik PNG di `screenshots/` |
| 7 | **Dokumentasi** | `README.md` (10 poin wajib, tabel kompleksitas, analisis empiris vs teori, gambar) + `docs/ADR-001-insertion-vs-merge.md` |
| 8 | **Final Check** | Jalankan skill `compliance-audit` & verifikasi clean build dari nol sesuai instruksi `README.md` |
