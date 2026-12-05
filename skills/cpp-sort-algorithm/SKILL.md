---
name: cpp-sort-algorithm
description: Implement, instrument, or unit-test a C++23 sorting algorithm (InsertionSort, MergeSort, or new SortStrategy) for sortbench. Use when writing or modifying src/engine/algorithms/*, SortStrategy, OpCounter, StrategyRegistry, or GoogleTest sort tests — enforces descending Global_Sales stability, zero built-in sort, and accurate OpCounter metrics.
---

# C++23 Sort Algorithm Implementation & Verification

Gunakan skill ini saat mengimplementasikan, mengubah, menginstrumentasi, atau menguji algoritma pengurutan di `src/engine/algorithms/`.

## Prasyarat

Baca terlebih dahulu:
- `.rules/01-academic-compliance.md`
- `.rules/02-cpp-engine.md`

## Langkah Kerja

### 1. Verifikasi Kontrak `SortStrategy` & `SortAlgorithm`
Pastikan setiap algoritma memenuhi:
- Mengimplementasikan interface `sortbench::SortStrategy`:
  - `[[nodiscard]] std::string_view name() const noexcept override`
  - `[[nodiscard]] AlgoKind kind() const noexcept override`
  - `void sort(std::span<Game> data, OpCounter& ops) const override`
- Memenuhi compile-time concept `SortAlgorithm<T>` di unit test (`static_assert`).
- Terdaftar di `StrategyRegistry` sehingga pemanggil tidak pernah bercabang berdasarkan tipe algoritma.
- Tidak memanggil fungsi sort bawaan apa pun (`std::sort`, `std::stable_sort`, `std::ranges::sort`, `std::is_sorted`, `qsort`).

### 2. Jaga Invarian Arah Descending & Stabilitas

Arah pengurutan adalah **descending** berdasarkan `Game::global_sales` (nilai terbesar di indeks `0`), dan **harus stabil** (urutan relatif elemen dengan `global_sales` sama harus terjaga).

- **Insertion Sort (iteratif)**:
  - Guard cepat: `if (data.size() <= 1) return;`
  - Untuk `i = 1 .. n-1`:
    - `Game key = std::move(data[i]);` (`++ops.moves`)
    - Loop mundur `j` selama `j >= 0`:
      - Hitung `++ops.comparisons` **sebelum** membandingkan `data[j].global_sales < key.global_sales`.
      - Gunakan `<` ketat (**bukan** `<=`) agar elemen setara di kiri tidak tergeser → **stabil**.
      - Jika `<`: `data[j + 1] = std::move(data[j]); ++ops.moves;`
      - Jika tidak: `break;`
    - Tulis balik `data[j + 1] = std::move(key); ++ops.moves;`
  - `ops.allocations = 0`, `ops.max_recursion_depth = 0`.

- **Merge Sort (rekursif)**:
  - Guard cepat: `if (data.size() <= 1) return;`
  - Pra-alokasikan **1 buffer tambahan** `std::vector<Game> buffer(data.size());` sekali di `sort()` dan catat `++ops.allocations;` (hindari alokasi berulang per rekursi agar performa cache realistis).
  - Rekursi `sort_rec(data, buffer, lo, hi, depth, ops)` dengan interval half-open `[lo, hi)`:
    - Update `ops.max_recursion_depth = std::max(ops.max_recursion_depth, depth);`
    - Base case: `if (hi - lo <= 1) return;`
    - `mid = lo + (hi - lo) / 2;`
    - Rekursi ke `[lo, mid)` dan `[mid, hi)` dengan `depth + 1`.
  - Saat `merge`:
    - Bandingkan `data[l].global_sales >= data[r].global_sales` (`++ops.comparisons`).
    - Gunakan `>=` (**bukan** `>`) agar elemen paruh kiri selalu dipilih lebih dulu saat nilai sama → **stabil**.
    - Catat setiap `std::move` ke `buffer` dan dari `buffer` kembali ke `data` pada `ops.moves`.

### 3. Validasi Custom (`is_sorted_desc`)
Pastikan `validation.hpp` memakai loop manual:
```cpp
constexpr bool is_sorted_desc(std::span<const Game> data) noexcept {
    for (std::size_t i = 1; i < data.size(); ++i) {
        if (data[i - 1].global_sales < data[i].global_sales) {
            return false;
        }
    }
    return true;
}
```

### 4. Matriks Unit Test Wajib (`src/engine/tests/test_sorts.cpp`)

Uji setiap strategi dengan `TYPED_TEST` atau parameterized test untuk seluruh kasus berikut:
1. **Compile-time check**: `static_assert(SortAlgorithm<InsertionSort>)`, `static_assert(SortAlgorithm<MergeSort>)`.
2. **Edge cases ukuran**: `n = 0`, `n = 1`, `n = 2` (sudah terurut & terbalik).
3. **Nilai identik & stabilitas**: buat beberapa `Game` dengan `global_sales` sama persis tetapi `rank` berbeda (mis. `rank = 1, 2, 3, 4`); setelah `sort()`, verifikasi `rank` untuk tiap grup `global_sales` yang sama tetap menaik ketat!
4. **Skenario**: sudah terurut desc (best), acak seeded (average), terurut asc (worst), ukuran sedang (`n = 500`).
5. **Paritas hasil antar algoritma**: output `InsertionSort` dan `MergeSort` pada input acak dengan banyak nilai kembar harus **identik elemen demi elemen** (termasuk `rank`) karena keduanya stabil!
6. **Akurasi `OpCounter`**:
   - Insertion Sort pada input sudah terurut desc (`n >= 2`): `comparisons == n - 1`, `allocations == 0`, `max_recursion_depth == 0`.
   - Insertion Sort pada input terurut asc (strictly increasing): `comparisons == n * (n - 1) / 2`.
   - Merge Sort pada `n >= 2`: `allocations == 1`, `max_recursion_depth > 0`, `comparisons > 0` dan `comparisons <= n * ceil(log2(n))`.

### 5. Verifikasi Akhir

```bash
cmake --build --preset debug
ctest --test-dir build/debug --output-on-failure
grep -rnE "std::(ranges::)?(stable_|partial_)?sort|std::(ranges::)?is_sorted|\bqsort\b" src/engine/
```
Pastikan seluruh test lulus, 0 compiler warning, dan grep menghasilkan 0 baris.
