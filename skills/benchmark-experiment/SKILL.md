---
name: benchmark-experiment
description: Run controlled sortbench benchmark experiments, perform SciPy curve fitting (a*n^2 vs a*n*log(n), R^2, crossover point), and export Plotly PNG charts to screenshots/. Use when running benchmarks, generating results/bench_raw.csv and bench_summary.json, analyzing empirical vs theoretical complexity, or exporting report figures.
---

# Benchmark Experiment, Statistical Analysis & Chart Export

Gunakan skill ini untuk menjalankan eksperimen benchmark end-to-end, memvalidasi kualitas data pengukuran, melakukan curve fitting, dan menghasilkan grafik PNG siap-README di `screenshots/`.

## Prasyarat

Baca terlebih dahulu:
- `.rules/01-academic-compliance.md`
- `.rules/03-benchmarking-pmu.md`
- `.rules/04-json-contract-and-dashboard.md`

## Langkah Kerja

### 1. Pastikan Build `release` Terbaru & Test Lulus
Jangan pernah mengambil data eksperimen dari build `debug`!
```bash
cmake --preset release
cmake --build --preset release
ctest --test-dir build/release --output-on-failure
```

### 2. Jalankan Benchmark Utama + Ekstra Crossover + Skenario Inkremental

Pastikan matriks mencakup:
- **6 ukuran wajib**: `100,200,400,600,800,1000`
- **Ukuran ekstra (crossover & skala nyata)**: mis. `2000,4000,8000,16000` (sesuaikan batas atas jika worst-case Insertion Sort memakan waktu terlalu lama, namun usahakan tetap mencakup titik crossover yang jelas)
- **3 skenario wajib**: `best` (nearly sorted), `average` (random), `worst` (reversed/ascending)
- **Skenario ekstra ADR**: `incremental` (sisip `1..m` item baru ke data yang sudah terurut descending)
- **Repetisi & seed**: `--reps 31 --seed 42`

Contoh eksekusi (tambahkan `taskset -c 2` bila tersedia di Linux untuk mengurangi noise migrasi core):
```bash
mkdir -p results screenshots
./build/release/sortbench bench \
    --data data/vgsales.csv \
    --sizes 100,200,400,600,800,1000,2000,4000,8000 \
    --reps 31 \
    --seed 42 \
    --pmu auto \
    --out results/
```

### 3. Sanity Check Hasil Mentah & Ringkasan
Periksa `results/bench_summary.json` dan `results/bench_raw.csv`:
- Jumlah baris di `bench_raw.csv` = `jumlah_algo × jumlah_skenario × jumlah_sizes × reps`.
- Tidak ada nilai `elapsed_ns <= 0` yang janggal atau NaN.
- Tren empiris masuk akal:
  - Insertion Sort `best` tumbuh linier ($\approx O(n)$) dan `comparisons` jauh lebih kecil daripada Merge Sort pada $n$ kecil / nearly sorted.
  - Insertion Sort `worst` dan `average` tumbuh kuadratik ($\approx O(n^2)$) dan jauh lebih lambat daripada Merge Sort pada $n$ besar.
  - Merge Sort konsisten $\approx O(n \log n)$ di semua skenario (`best`, `average`, `worst`).
- Periksa sebaran IQR (`(p75 - p25) / median`); jika noise sangat tinggi (> 20–30%), tutup aplikasi berat di background dan ulangi run.

### 4. Analisis Statistik & Curve Fitting (`src/dashboard/analysis.py`)
Gunakan Polars + NumPy + SciPy (`scipy.optimize.curve_fit`):
1. Fit model teoretis pada median waktu (dan opsional `comparisons`):
   - Model kuadratik: $f_{\text{quad}}(n) = a \cdot n^2 + b \cdot n + c$ (atau $a \cdot n^2$)
   - Model linearitmik: $f_{\text{nlogn}}(n) = a \cdot n \log_2 n + b$
   - Model linier (untuk Insertion `best`): $f_{\text{lin}}(n) = a \cdot n + b$
2. Hitung koefisien determinasi $R^2$ untuk masing-masing model agar terlihat jelas kesesuaian empiris vs teori.
3. Hitung **crossover point** $n^*$ di mana kurva waktu median Insertion Sort memotong kurva Merge Sort (pada skenario `average` dan `best`/`incremental`) untuk bahan bukti di `docs/ADR-001-insertion-vs-merge.md`.

### 5. Ekspor Grafik PNG ke `screenshots/`
Gunakan Plotly + Kaleido (`fig.write_image(..., width=1200, height=700, scale=2)`) untuk menghasilkan minimal grafik berikut:
- `screenshots/time_vs_n_scenarios.png` — waktu median (+ pita IQR) vs $n$ untuk Insertion vs Merge pada skenario best/average/worst
- `screenshots/comparisons_vs_n.png` — jumlah perbandingan vs $n$
- `screenshots/time_vs_n_loglog.png` — skala log-log + garis curve fit & $R^2$
- `screenshots/crossover_and_incremental.png` — visualisasi crossover point & skenario update inkremental untuk ADR
- `screenshots/hardware_profile.png` — IPC, LLC miss, branch miss (bila `meta.pmu == true`)

Pastikan semua file PNG non-kosong dan label sumbu/judul/satuan (ms / µs / ns) terbaca jelas tanpa terpotong.
