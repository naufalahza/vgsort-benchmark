# Rule 02 — C++23 Engine Standards (`src/engine/`)

Panduan teknis untuk seluruh kode C++23, build system CMake/vcpkg, parser data, `OpCounter`, dan unit testing.

---

## 1. Standar Bahasa, Kompiler, & Portabilitas

- **Standar**: C++23 (`CMAKE_CXX_STANDARD 23`, `CMAKE_CXX_EXTENSIONS OFF`, `CMAKE_EXPORT_COMPILE_COMMANDS ON`).
- **Kompiler minimum**: GCC 14 atau Clang 18 + libc++ 18.
- **Peringatan wajib**: `-Wall -Wextra -Wpedantic` (usahakan 0 warning di seluruh target).
- **Fallback `std::flat_map`**: Karena GCC 14 belum menyediakan `<flat_map>` (baru hadir di GCC 15), wajib pakai feature-test macro di `StrategyRegistry`:
  ```cpp
  #if defined(__cpp_lib_flat_map) && __cpp_lib_flat_map >= 202207L
  #include <flat_map>
  // alias ke std::flat_map
  #else
  #include <map>
  // fallback ke std::map
  #endif
  ```
- **Fitur C++23 yang diprioritaskan sesuai kasus pakai**:
  - `std::expected<T, E>` untuk error handling eksplisit tanpa exception pada CSV loader, `StrategyRegistry::get`, dan `PerfCounterGroup::open`.
  - `std::print` / `std::println` untuk output CLI & verbose logging (hindari `std::iostream`).
  - `std::span<Game>` untuk parameter `SortStrategy::sort(...)`.
  - `std::ranges::views` (`enumerate`, `zip`, `chunk`) untuk generator skenario & agregasi repetisi.
  - `std::generator` (dengan fallback sederhana bila library belum mendukung `__cpp_lib_generator`) untuk bootstrap sampling *lazy* saat $n > |\text{dataset}|$.
  - `concept SortAlgorithm` + *deducing this* bila sesuai untuk verifikasi compile-time di unit test.

---

## 2. Arsitektur Kelas & Header Layout

Semua header publik berada di `src/engine/include/sortbench/` dengan `#pragma once` dan namespace `sortbench`.

- `game.hpp` — struct `Game`:
  - `int rank`, `std::string name`, `std::string platform`, `std::optional<int> year`, `std::string genre`, `std::string publisher`, `double global_sales`.
- `op_counter.hpp` — struct `OpCounter` (`uint64_t comparisons = 0`, `moves = 0`, `allocations = 0`, `max_recursion_depth = 0`) + helper `reset()`.
- `sort_strategy.hpp` — `enum class AlgoKind { Iterative, Recursive }`, interface virtual `SortStrategy`, dan `concept SortAlgorithm<T>`.
  - Virtual dispatch hanya terjadi 1× per pemanggilan `sort()`, bukan di dalam loop.
- `strategy_registry.hpp` — menyimpan `std::unique_ptr<SortStrategy>` dalam `flat_map`/`map`, `get(std::string_view) -> std::expected<SortStrategy*, RegistryError>` dan `list() -> std::vector<std::string_view>`.
- `validation.hpp` — fungsi `is_sorted_desc(std::span<const Game>)` buatan sendiri + helper cek stabilitas untuk test.

---

## 3. Semantik `OpCounter` (Harus Konsisten Antar Algoritma)

Agar perbandingan operasi antar algoritma adil dan dapat diaudit:

| Field | Definisi penghitungan |
|---|---|
| `comparisons` | Setiap perbandingan kunci `global_sales` antar dua `Game`. Hitung **tepat** sebelum evaluasi kondisi (termasuk perbandingan yang mengakhiri `while` pada Insertion Sort!). |
| `moves` | Setiap pemindahan/penulisan objek `Game` (ambil `key`, geser `data[j+1] = std::move(data[j])`, tulis balik `key`, copy ke/dari buffer merge). |
| `allocations` | Jumlah alokasi heap tambahan di dalam `sort()` (Insertion Sort = `0`; Merge Sort = `1` jika memakai 1 buffer pra-alokasi `std::vector<Game>(n)`, atau hitung setiap alokasi jika per-subarray — **disarankan 1 buffer pra-alokasi** agar realistis dan cache-friendly, dokumentasikan pilihan ini di `README.md`). |
| `max_recursion_depth` | Kedalaman maksimum stack rekursi (Insertion Sort = `0`; Merge Sort = $\lceil \log_2 n \rceil + 1$ atau mulai dari depth `1` di panggilan akar — dokumentasikan konvensinya dan uji di unit test). |

- Reset `ops` (atau pastikan caller memanggil `ops.reset()`) sebelum setiap pemanggilan `sort()`.

---

## 4. Aturan Parsing CSV (`csv_loader.cpp`)

Dataset `data/vgsales.csv` memiliki karakteristik nyata yang wajib ditangani:
1. **Line endings CRLF (`\r\n`) dan LF (`\n`)**: strip `\r` di akhir baris.
2. **Quoted fields (RFC 4180)**: banyak `Name` dan `Publisher` mengandung koma di dalam tanda kutip ganda (mis. `"Pokemon Red/Pokemon Blue"`, `"Grand Theft Auto, ..."`) serta escaped quotes `""`. **Jangan** split naif dengan `,`!
3. **Nilai kosong / `N/A`**:
   - `Year == "N/A"` atau kosong → `std::nullopt` (baris tetap valid!).
   - `Publisher == "N/A"` → simpan string `"N/A"` atau `"Unknown"` secara konsisten.
   - `Global_Sales` gagal parse ke `double` atau `NaN`/negatif, atau jumlah kolom tidak sesuai → lewati baris rusak dan catat jumlah baris dilewati (warning/metadata), jangan crash.
4. **Error I/O**: File tidak ditemukan / tidak bisa dibaca → kembalikan `std::unexpected(CsvError{...})`.

---

## 5. Build, Kualitas Kode, & Unit Test

- **CMake + vcpkg (git submodule di `vcpkg/`)**:
  - `CMakePresets.json` mengarah langsung ke `${sourceDir}/vcpkg/scripts/buildsystems/vcpkg.cmake` (tanpa perlu `VCPKG_ROOT` eksternal).
  - Dependensi manifest `vcpkg.json`: `cli11`, `nlohmann-json`, serta `gtest` di feature `tests`.
  - Preset `debug` (`CMAKE_BUILD_TYPE=Debug`) dan `release` (`CMAKE_BUILD_TYPE=Release`, `-O2 -march=native -fno-omit-frame-pointer`).
- **Unit Test (GoogleTest + CTest)**:
  - `test_sorts.cpp`: verifikasi `static_assert(SortAlgorithm<InsertionSort>)` & `MergeSort`; uji `n = 0`, `n = 1`, `n = 2`, semua nilai sama, duplikat (uji **stabilitas** menggunakan `rank` sebagai ID unik), sudah terurut desc, terurut terbalik asc, acak, ukuran sedang (`n = 500`); verifikasi `OpCounter` (Insertion best case `comparisons == n - 1`, `moves` minimal, `allocations == 0`, `max_recursion_depth == 0`; Merge Sort `max_recursion_depth > 0`, `comparisons <= n * ceil(log2(n))`).
  - `test_scenario.cpp`: verifikasi determinisme seed, panjang output `sample(n, seed)` termasuk bootstrap saat $n > |\text{dataset}|$, properti `nearly_sorted`, `reversed`, dan `incremental`, serta parsing edge case CSV (`Year=N/A`, tanda kutip berkoma, `\r\n`, baris rusak).
- **Kebersihan**: Jalankan `clang-format` dan `clang-tidy` bila tersedia sebelum menyelesaikan perubahan C++.
