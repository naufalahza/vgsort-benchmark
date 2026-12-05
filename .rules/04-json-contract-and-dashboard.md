# Rule 04 — JSON Data Contract & Python Dashboard (`src/dashboard/`)

Aturan untuk menjaga keselarasan kontrak antara CLI C++ (`sortbench`) dan lapisan analisis/visualisasi Python (`uv` + Streamlit).

---

## 1. Kontrak CLI & Skema JSON

**Aturan stdout/stderr**: Saat flag `--json` aktif (atau subcommand yang menulis JSON ke stdout), `stdout` **hanya** boleh berisi JSON valid. Segala pesan log, peringatan CSV rusak, atau fallback PMU harus dikirim ke `stderr`.

### Subcommand `sortbench info [--json]`
Mengembalikan informasi lingkungan: `cpu`, `compiler`, `flags`, `pmu_available`, `pmu_reason`, `algorithms` (`[{"name": "insertion", "kind": "iterative"}, {"name": "merge", "kind": "recursive"}]`).

### Subcommand `sortbench sort`
```bash
sortbench sort --data data/vgsales.csv --algo <insertion|merge> \
  --n <N> --scenario <best|average|worst|incremental> \
  [--genre <G>] [--publisher <P>] [--seed 42] [--top 50] [--pmu auto|on|off] --json
```
Skema JSON respons:
```json
{
  "meta": {
    "algorithm": "merge",
    "kind": "recursive",
    "scenario": "average",
    "n": 500,
    "seed": 42,
    "genre_filter": null,
    "publisher_filter": null,
    "pmu_enabled": false,
    "validated_sorted": true
  },
  "metrics": {
    "elapsed_ns": 123456,
    "comparisons": 4210,
    "moves": 8900,
    "allocations": 1,
    "max_depth": 10,
    "pmu": null
  },
  "top_games": [
    {
      "rank": 1,
      "name": "Wii Sports",
      "platform": "Wii",
      "year": 2006,
      "genre": "Sports",
      "publisher": "Nintendo",
      "global_sales": 82.74
    }
  ]
}
```
> Jika PMU aktif, `"pmu"` berisi `{ "cycles": int, "instructions": int, "ipc": float, "llc_misses": int, "branch_misses": int }`.

### Subcommand `sortbench bench`
```bash
sortbench bench --data data/vgsales.csv \
  --sizes 100,200,400,600,800,1000 --reps 31 --seed 42 --pmu auto --out results/
```
Menghasilkan dua file di `--out`:
1. `bench_summary.json` (mengikuti `app-spec.md` §5.4):
   ```json
   {
     "meta": {
       "cpu": "...",
       "compiler": "g++ 15.2",
       "flags": "-O2 -march=native -fno-omit-frame-pointer",
       "pmu": false,
       "reps": 31,
       "seed": 42
     },
     "results": [
       {
         "algorithm": "insertion",
         "kind": "iterative",
         "scenario": "worst",
         "n": 1000,
         "time_ns": { "median": 0, "p25": 0, "p75": 0 },
         "comparisons": 0,
         "moves": 0,
         "allocations": 0,
         "max_depth": 0,
         "pmu": null
       }
     ]
   }
   ```
2. `bench_raw.csv` — satu baris per repetisi:
   `algorithm,kind,scenario,n,rep,elapsed_ns,comparisons,moves,allocations,max_depth,cycles,instructions,ipc,llc_misses,branch_misses`

---

## 2. Standar Python Dashboard (`src/dashboard/`)

- **Environment**: Dikelola sepenuhnya lewat `uv` (`pyproject.toml` + `uv.lock`, Python `>=3.12`). Jangan pakai `pip install` manual.
- **Pemanggilan Engine (`engine_runner.py`)**:
  - Cari binary `sortbench` secara otomatis (env `SORTBENCH_BIN` → `build/release/sortbench` → `build/debug/sortbench`), dengan pesan error jelas di UI bila binary belum dibangun.
  - Gunakan `subprocess.run([...], capture_output=True, text=True, check=False)` — **jangan pernah** memakai `shell=True`.
  - Validasi exit code dan tangani kegagalan JSON parsing dengan pesan ramah di Streamlit.
- **Caching & Performa**:
  - Gunakan `@st.cache_data` untuk membaca `results/bench_summary.json`, `results/bench_raw.csv`, daftar filter unik `Genre`/`Publisher`, dan hasil curve fit.
- **4 Halaman Wajib (`src/dashboard/pages/`)**:
  1. `1_Sort_Explorer.py` — pilih algoritma (Strategy), `n`, skenario, filter `Genre`/`Publisher` → tampilkan tabel game terlaris, waktu eksekusi, jumlah perbandingan, moves, dan status validasi.
  2. `2_Benchmark_Report.py` — grafik waktu vs $n$ (per skenario, kedua algoritma), perbandingan vs $n$, skala log-log, hasil curve fit SciPy ($a \cdot n^2$ vs $a \cdot n \log n$) dan nilai $R^2$.
  3. `3_Hardware_Profile.py` — IPC, LLC/cache-miss, branch-miss per algoritma. Jika `meta.pmu == false` atau `pmu == null` di seluruh hasil, tampilkan info ramah bahwa PMU tidak tersedia pada run tersebut (atau muat hasil PMU yang sudah di-commit di `results/`) tanpa error/traceback.
  4. `4_ADR_Insight.py` — crossover point empiris, analisis skenario update inkremental, dan ringkasan keputusan kapan Insertion Sort lebih unggul dari Merge Sort.
- **Ekspor Grafik (`screenshots/`)**:
  - Sediakan helper/skrip berbasis Plotly + Kaleido untuk mengekspor grafik PNG resolusi tinggi (mis. `width=1200, height=700, scale=2`) ke `screenshots/` agar bisa langsung di-embed di `README.md`.
- **Kualitas Kode Python**:
  - Type hints pada seluruh fungsi publik di `engine_runner.py` dan `analysis.py`.
  - Lolos `uv run ruff check src/dashboard` dan unit test `uv run pytest` (minimal uji parsing JSON kontrak, curve fitting $R^2$, dan deteksi crossover point).
