---
name: pmu-perf-profiler
description: Implement, test, or debug the Linux perf_event_open RAII hardware counter profiler (PerfCounterGroup) and its graceful fallback path in sortbench. Use when working on src/engine/profiler/perf_counters.cpp, hardware metrics (cycles, instructions, IPC, LLC misses, branch misses), or perf_event_paranoid / non-Linux fallback behavior.
---

# Linux PMU Hardware Counter Profiler (`perf_event_open`)

Gunakan skill ini saat membangun, menguji, atau men-debug `PerfCounterGroup` di `src/engine/profiler/perf_counters.cpp` dan header terkait.

## Prasyarat

Baca terlebih dahulu `.rules/03-benchmarking-pmu.md`.

## Langkah Kerja

### 1. Desain API & Tipe Data
- `struct PerfSample`:
  ```cpp
  struct PerfSample {
      std::uint64_t cycles = 0;
      std::uint64_t instructions = 0;
      double ipc = 0.0;
      std::uint64_t llc_misses = 0;
      std::uint64_t branch_misses = 0;
  };
  ```
- `struct PmuError`: menyimpan `int err_no` dan `std::string message` (mis. alasan `EACCES` karena `perf_event_paranoid`, `ENOENT`, atau `non-Linux build`).
- `class PerfCounterGroup`:
  - Non-copyable (`PerfCounterGroup(const PerfCounterGroup&) = delete;`), movable (`noexcept`), destructor otomatis `close()` semua fd valid (`>= 0`).
  - `static std::expected<PerfCounterGroup, PmuError> open() noexcept;`
  - `void start() noexcept;`
  - `[[nodiscard]] std::expected<PerfSample, PmuError> stop() noexcept;`

### 2. Implementasi Syscall Linux (`#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)`)
1. Helper wrapper `perf_event_open`:
   ```cpp
   inline long sys_perf_event_open(perf_event_attr* attr, pid_t pid, int cpu,
                                   int group_fd, unsigned long flags) noexcept {
       return syscall(SYS_perf_event_open, attr, pid, cpu, group_fd, flags);
   }
   ```
2. Konfigurasi `perf_event_attr` (nolkan dengan `{}` terlebih dahulu):
   - `size = sizeof(perf_event_attr)`
   - `disabled = 1` (khusus leader; follower bisa `disabled = 0` agar ikut dikontrol leader)
   - `exclude_kernel = 1`, `exclude_hv = 1`
   - Leader memakai `read_format = PERF_FORMAT_GROUP | PERF_FORMAT_ID`
   - Panggil dengan `pid = 0` (thread saat ini), `cpu = -1` (CPU mana pun), `flags = PERF_FLAG_FD_CLOEXEC`.
3. Buka event secara berurutan:
   - Leader: `PERF_TYPE_HARDWARE`, `PERF_COUNT_HW_CPU_CYCLES` (`group_fd = -1`)
   - Follower 1: `PERF_TYPE_HARDWARE`, `PERF_COUNT_HW_INSTRUCTIONS` (`group_fd = leader_fd`)
   - Follower 2: `PERF_TYPE_HARDWARE`, `PERF_COUNT_HW_CACHE_MISSES` (atau `PERF_TYPE_HW_CACHE` LLC read miss) (`group_fd = leader_fd`)
   - Follower 3: `PERF_TYPE_HARDWARE`, `PERF_COUNT_HW_BRANCH_MISSES` (`group_fd = leader_fd`)
   - Ambil `id` tiap event dengan `ioctl(fd, PERF_EVENT_IOC_ID, &id)` untuk memetakan slot output `PERF_FORMAT_GROUP` dengan aman.
   - **Penting**: Jika salah satu follower (mis. `CACHE_MISSES` di VM/hybrid CPU) gagal dibuka dengan `ENOENT`/`EOPNOTSUPP`, tutup hanya fd yang gagal dan degradasi parsial atau kembalikan `std::unexpected` yang informatif; pastikan **tidak ada file descriptor leak** saat kegagalan parsial!
4. Pembacaan pada `start()` & `stop()`:
   - `start()`:
     - `ioctl(leader_fd_, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP)`
     - `ioctl(leader_fd_, PERF_EVENT_IOC_ENABLE, PERF_IOC_FLAG_GROUP)`
   - `stop()`:
     - `ioctl(leader_fd_, PERF_EVENT_IOC_DISABLE, PERF_IOC_FLAG_GROUP)`
     - Satu `read(leader_fd_, buf, sizeof(buf))` membaca `{ uint64_t nr; struct { uint64_t value; uint64_t id; } values[N]; }`.
     - Cocokkan berdasarkan `id`, lalu hitung `ipc = cycles > 0 ? static_cast<double>(instructions) / static_cast<double>(cycles) : 0.0`.

### 3. Implementasi Stub Non-Linux / PMU Disabled
Saat `#else`:
- `PerfCounterGroup::open()` langsung mengembalikan `std::unexpected(PmuError{ENOSYS, "PMU disabled at compile time or unsupported OS"})`.

### 4. Pengujian Kedua Jalur (PMU Aktif & Fallback)
1. Cek nilai paranoid mesin saat ini:
   ```bash
   cat /proc/sys/kernel/perf_event_paranoid
   ```
   - Jika nilainya `> 1` (mis. `2` pada Ubuntu default), itu adalah **kesempatan bagus untuk menguji jalur fallback otomatis**!
2. Verifikasi tiga mode CLI:
   - `./build/release/sortbench info --json` → harus melaporkan `pmu_available` dan `pmu_reason` secara akurat tanpa crash.
   - `./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --pmu off --json` → `stdout` JSON valid dengan `metrics.pmu == null`.
   - `./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --pmu auto --json` → selalu exit 0; `metrics.pmu` terisi jika tersedia atau `null` jika tidak, tanpa pesan sampah di `stdout`.
   - `./build/release/sortbench sort ... --pmu on --json` → exit non-zero + pesan jelas di `stderr` jika PMU tidak bisa dibuka.
3. Jangan pernah menyuruh pengguna mengubah sysctl secara paksa; dokumentasikan hanya sebagai catatan opsional di README jika ingin merekam profil PMU asli.
