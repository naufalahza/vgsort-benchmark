---
name: compliance-audit
description: Run a full pre-submission or phase-gate compliance audit for sortbench against app-spec.md and .rules/*. Use before final commit, submission, PR review, or when verifying there are no built-in sorts, all tests pass, JSON contracts match, results/screenshots/ADR/README are complete.
---

# Specification Compliance Audit (`app-spec.md` §7.1)

Gunakan skill ini sebelum menyelesaikan fase besar atau sebelum pengumpulan akhir proyek untuk memastikan 100% kepatuhan spesifikasi.

## Langkah Audit (Jalankan Berurutan)

### 1. Audit Larangan Built-in Sort (WAJIB 0 PELANGGARAN)
```bash
# Cek C++ engine
grep -rnE "std::(ranges::)?(stable_|partial_)?sort|std::(ranges::)?is_sorted|\bqsort\b" src/engine/ || echo "PASS: C++ clean"

# Cek Python dashboard (verifikasi manual jika ada match di analysis.py — TIDAK BOLEH ada pengurutan daftar Game di Python)
grep -rnE "\bsorted\s*\(|\.sort\s*\(|np\.sort\s*\(" src/dashboard/ || echo "PASS: Python clean"
```

### 2. Audit Struktur Repositori & Kebersihan File
Pastikan file/folder wajib ada dan tidak ada artefak sampah:
- `data/vgsales.csv` ada (dan tidak ada `vgsales.csv:Zone.Identifier` atau `vgsales.csv` duplikat di root)
- `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `pyproject.toml`, `uv.lock`
- `src/engine/` & `src/dashboard/` (termasuk 4 halaman di `src/dashboard/pages/`)
- `results/bench_raw.csv` & `results/bench_summary.json`
- `screenshots/` berisi grafik PNG non-kosong & screenshot UI
- `docs/ADR-001-insertion-vs-merge.md`
- `README.md`

### 3. Audit Build & Test C++23
```bash
cmake --preset release
cmake --build --preset release
ctest --test-dir build/release --output-on-failure
```
Verifikasi:
- Kompilasi bersih tanpa warning `-Wall -Wextra -Wpedantic`.
- Unit test menguji: `InsertionSort` (iteratif), `MergeSort` (rekursif), stabilitas descending pada nilai kembar, `n=0/1`, `OpCounter`, `ScenarioGenerator`, dan CSV loader (`Year=N/A`, quoted commas, `\r\n`).
- `StrategyRegistry` memiliki `#if defined(__cpp_lib_flat_map)` fallback agar portabel di GCC 14 & GCC 15.

### 4. Audit Kontrak CLI & Graceful PMU Fallback
```bash
./build/release/sortbench info --json
./build/release/sortbench sort --data data/vgsales.csv --algo insertion --n 200 --scenario worst --pmu off --json | head -c 500
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --pmu auto --json | head -c 500
```
Verifikasi:
- `stdout` adalah JSON valid (bisa di-parse `python3 -m json.tool` tanpa error).
- `metrics.elapsed_ns` dan `metrics.comparisons` selalu muncul.
- `meta.validated_sorted == true`.
- Filter `--genre` dan `--publisher` berfungsi.
- Mode `--pmu auto` dan `--pmu off` keduanya exit `0` tanpa perlu `sudo` / ubah `perf_event_paranoid`.

### 5. Audit Python Dashboard & Analisis
```bash
uv sync
uv run ruff check src/dashboard
uv run pytest
```
Verifikasi:
- Semua 4 halaman (`1_Sort_Explorer`, `2_Benchmark_Report`, `3_Hardware_Profile`, `4_ADR_Insight`) dapat di-import tanpa syntax/runtime error.
- `3_Hardware_Profile` menangani `pmu == null` secara anggun.

### 6. Audit Kelengkapan Benchmark, ADR, & README
Periksa checklist `app-spec.md` §7.1:
- [ ] Insertion Sort (iteratif) & Merge Sort (rekursif) ditulis sendiri tanpa sort bawaan
- [ ] Keduanya diakses melalui satu kontrak `SortStrategy`
- [ ] Waktu eksekusi + jumlah perbandingan tampil di setiap sort
- [ ] Kolom `Global_Sales`, `Genre`, `Publisher` digunakan
- [ ] ≥ 6 ukuran (`100–1000`) × `best/average/worst` dari dataset asli `vgsales.csv` + ukuran ekstra
- [ ] Grafik waktu vs $n$ berupa file gambar PNG di `screenshots/` yang di-embed di `README.md`
- [ ] Dasbor Streamlit memiliki menu laporan efisiensi
- [ ] `docs/ADR-001-insertion-vs-merge.md` membahas kapan Insertion Sort lebih menguntungkan dengan data empiris & crossover point
- [ ] `README.md` memuat 10 poin wajib + instruksi reproduksi dari clean clone

## Format Output Audit
Laporkan hasil audit dalam tabel ringkas (`PASS` / `FAIL` / `WARN`) per kategori beserta temuan spesifik (file + baris) dan tindakan perbaikan untuk setiap `FAIL`.
