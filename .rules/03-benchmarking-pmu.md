# Rule 03 — Scientific Benchmarking & Linux PMU Rules

Aturan ketat untuk memastikan hasil pengukuran valid secara ilmiah, reproducible, dan portabel.

---

## 1. Isolasi Pengukuran Waktu

1. **Lingkup timer**: `std::chrono::steady_clock::now()` **hanya** membungkus:
   ```cpp
   auto t0 = std::chrono::steady_clock::now();
   strategy.sort(work_buf, ops);
   auto t1 = std::chrono::steady_clock::now();
   ```
   Loading CSV, pembentukan skenario, deep-copy `work_buf`, validasi `is_sorted_desc`, dan penulisan JSON/CSV **HARUS berada di luar timer**.
2. **Copy ulang per repetisi**: Sebelum setiap repetisi (baik warm-up maupun pengukuran), salin input asli ke buffer kerja baru (`work_buf = base_input`) di luar timer agar repetisi ke-2 tidak mengurutkan data yang sudah terurut.
3. **Warm-up & Repetisi**:
   - Lakukan **warm-up 3×** sebelum pencatatan (tidak masuk sampel).
   - Default **`R = 31`** repetisi per titik `(algorithm, scenario, n)`.
   - Laporkan **median** (`p50`) dan **IQR** (`p25`, `p75`) dari `elapsed_ns`, serta simpan seluruh sampel mentah di `results/bench_raw.csv`.
4. **Anti Dead-Code Elimination (DCE)**:
   - Setelah timer berhenti, konsumsi hasil sort (mis. validasi `is_sorted_desc(work_buf)` dan/atau hitung checksum `double`/`uint64_t` yang disimpan ke `volatile` sink atau dipakai di verifikasi) agar kompiler dengan `-O2` tidak dapat mengeliminasi pemanggilan `sort()`.
   - Jangan meletakkan `volatile` atau I/O di dalam loop `sort()`!
5. **Reproducibility**:
   - Build benchmark wajib menggunakan preset `release` (`-O2 -march=native -fno-omit-frame-pointer`).
   - Seed RNG wajib tetap (default `42`) dan dicatat bersama metadata `cpu`, `compiler`, `flags`, `pmu`, `reps`, `seed`.
   - Opsional saat eksperimen final di Linux: pin CPU dengan `taskset -c 2` bila memungkinkan.

---

## 2. Aturan Hardware Counter Linux (`perf_event_open`)

- **Tanpa dependensi eksternal**: Panggil syscall Linux langsung via `<linux/perf_event.h>` dan `syscall(SYS_perf_event_open, ...)`. Bungkus seluruh kode Linux dalam `#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)`.
- **RAII ketat (`PerfCounterGroup`)**:
  - Tidak copyable (`= delete`), movable (`noexcept`), destructor menutup seluruh file descriptor valid (`fd >= 0`).
  - Factory static `PerfCounterGroup::open() -> std::expected<PerfCounterGroup, PmuError>`.
- **Event group**:
  - Group leader: `PERF_TYPE_HARDWARE` / `PERF_COUNT_HW_CPU_CYCLES`.
  - Followers (terikat ke `leader_fd`):
    - `PERF_COUNT_HW_INSTRUCTIONS`
    - `PERF_COUNT_HW_CACHE_MISSES` (atau `PERF_TYPE_HW_CACHE` L1D/LLC read miss — fallback graceful bila event tertentu tidak didukung CPU)
    - `PERF_COUNT_HW_BRANCH_MISSES`
  - Set `disabled = 1`, `exclude_kernel = 1`, `exclude_hv = 1`, `read_format = PERF_FORMAT_GROUP | PERF_FORMAT_ID` pada leader agar pembacaan atomik dalam satu `read()`.
  - `start()`: `ioctl(leader_fd, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP)` lalu `PERF_EVENT_IOC_ENABLE`.
  - `stop()`: `ioctl(leader_fd, PERF_EVENT_IOC_DISABLE, PERF_IOC_FLAG_GROUP)` lalu `read()` & hitung `ipc = cycles > 0 ? double(instructions) / double(cycles) : 0.0`.
- **Graceful Degradation (WAJIB)**:
  - Flag CLI `--pmu` mendukung `auto` (default), `on`, `off`.
  - Pada mode `auto`, jika `perf_event_open` gagal karena `EACCES`, `EPERM`, `ENOENT`, `EOPNOTSUPP`, `ENOSYS`, atau build non-Linux: **jangan gagal/exit non-zero** — catat `meta.pmu = false`, isi field `pmu` dengan `null` di JSON (dan kolom kosong/NA di CSV), serta cetak catatan informatif ke `stderr` (jangan mencemari `stdout` saat `--json`!).
  - Pada mode `on`, kembalikan pesan error jelas ke `stderr` dan exit non-zero jika PMU tidak bisa dibuka.
  - **Jangan pernah** mewajibkan `sudo` atau mengubah `/proc/sys/kernel/perf_event_paranoid` sebagai syarat menjalankan aplikasi.
