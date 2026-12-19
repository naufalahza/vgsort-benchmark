# ADR-001: Strategi Pemilihan Algoritma Sorting — Insertion Sort (Iteratif) vs Merge Sort (Rekursif)

**Status:** Accepted  
**Date:** 2026-12-06  
**Deciders:** Tim Pengembang Analisis Algoritma Pengurutan Insertion dan Merge pada Penjualan Global *Video Game* (Dashboard Internal Publisher Game)  
**Konteks Implementasi:** [`SortStrategy`](../src/engine/include/sortbench/sort_strategy.hpp), [`InsertionSort`](../src/engine/algorithms/insertion_sort.cpp), [`MergeSort`](../src/engine/algorithms/merge_sort.cpp), [`StrategyRegistry`](../src/engine/include/sortbench/strategy_registry.hpp)

---

## Context

Dasbor internal publisher game (*Video Game Sales* — 16.598 judul dari Kaggle `data/vgsales.csv`) memerlukan fitur pengurutan **descending** dan **stabil** berdasarkan `Global_Sales` (juta kopi). Hasil eksplorasi dataset ([`data/NOTES.md`](../data/NOTES.md)) menunjukkan karakteristik kunci berikut:

1. **Tingkat nilai kembar (*ties*) sangat tinggi**: 16.349 dari 16.598 baris (**98,50%**) berbagi nilai `Global_Sales` yang sama persis dengan minimal satu game lain (hanya 623 nilai unik). Oleh karena itu, **stabilitas** mutlak dibutuhkan agar urutan relatif game bernilai penjualan sama tidak berubah secara acak.
2. **Pola beban kerja beragam**:
   - Analis bisnis mengurutkan seluruh katalog atau subset hasil filter `Genre`/`Publisher` dalam urutan acak/tak terstruktur (`n = 100..16.598`).
   - Filter sempit (mis. publisher khusus + genre tertentu) sering menghasilkan daftar kecil (`n ≤ 64`).
   - Pembaruan berkala katalog (*incremental update*) menambahkan sedikit game baru (`k` item) ke daftar penjualan yang sebelumnya sudah terurut descending.
3. **Kontrak arsitektur**: Kedua algoritma wajib diakses melalui satu antarmuka tunggal (**Strategy Pattern**: `SortStrategy`) tanpa mengubah kode pemanggil (CLI maupun `BenchmarkHarness`).

Pertanyaan arsitektur utama yang dijawab oleh ADR ini:
> **Kapan Insertion Sort (iteratif) lebih menguntungkan dibanding Merge Sort (rekursif), dan algoritma mana yang harus dijadikan standar default pada sistem produksi?**

---

## Decision

1. **Tetapkan `MergeSort` (rekursif, stabil, single pre-allocated buffer) sebagai algoritma default** untuk pengurutan katalog umum (`average` / tak diketahui / `n ≥ 64`) guna menjamin batas atas waktu $O(n \log n)$ yang deterministik tanpa risiko degradasi kuadratik $O(n^2)$.
2. **Gunakan `InsertionSort` (iteratif, stabil, in-place) secara terarah** pada dua kondisi spesifik yang terbukti unggul secara empiris:
   - **Data berukuran sangat kecil**: di bawah *crossover point* empiris ($n \le 64$ pada distribusi acak, atau $n \le 15$ pada urutan terbalik).
   - **Data sudah/hampir terurut & pembaruan inkremental**: daftar katalog yang telah terurut descending lalu disisipi sejumlah kecil game baru (`incremental`, $k \ll n$), di mana sifat **adaptif** Insertion Sort menurunkannya ke $O(n + k \cdot n)$.
3. **Pertahankan `SortStrategy` + `StrategyRegistry`** agar pemanggil dapat menukar algoritma secara dinamis, dan jadwalkan evolusi produksi menuju **Hybrid Merge-Insertion Sort** (cutoff subarray $K \in [32, 64]$) sebagai langkah lanjutan di luar batas kurikulum.

---

## Empirical Evidence

Seluruh data diambil dari eksperimen terkontrol ([`results/bench_summary.json`](../results/bench_summary.json)) pada build `Release` (`g++ 15.2.0`, `-O2 -march=native -fno-omit-frame-pointer`), CPU `AMD Ryzen 5 6600H with Radeon Graphics`, terikat ke satu core (`taskset -c 2`), `warmup = 3`, `R = 31` pengulangan, `seed = 42`, dan PMU Linux aktif.

![Rasio Waktu Eksekusi Insertion vs Merge dan Crossover Point](../screenshots/crossover_and_incremental.png)

### 1. Titik Potong (*Crossover Point* $n^*$) Empiris

| Skenario | Crossover Point ($n^*$) | Titik Pengamatan Sekitar $n^*$ | Pemenang di Rentang $n = 10..8000$ |
|---|---:|---|---|
| **`average` (Random)** | **$n^* \approx 66{,}7$** | `n=50`: Ins `11,99 µs` vs Mrg `19,65 µs` (`0,61×`)<br>`n=75`: Ins `22,92 µs` vs Mrg `19,11 µs` (`1,20×`) | Insertion unggul di $n \le 66$; Merge unggul di $n \ge 67$ |
| **`worst` (Reversed / Asc)** | **$n^* \approx 15{,}4$** | `n=10`: Ins `1,24 µs` vs Mrg `2,04 µs` (`0,61×`)<br>`n=20`: Ins `4,68 µs` vs Mrg `3,99 µs` (`1,17×`) | Insertion unggul hanya di $n \le 15$; Merge unggul di $n \ge 16$ |
| **`best` (Sorted Desc)** | **Tidak terpotong** | `n=100`: `0,12×`; `n=1000`: `0,06×`; `n=8000`: `0,07×` (`505 µs` vs `7.090 µs`) | **Insertion Sort unggul di seluruh rentang** (**~14× lebih cepat** di `n=8000`) |
| **`incremental` (Append `k=5`)** | **Tidak terpotong** | `n=100`: `0,25×`; `n=1000`: `0,21×`; `n=8000`: `0,12×` (`706 µs` vs `6.034 µs`) | **Insertion Sort unggul di seluruh rentang** (**~8,5× lebih cepat** di `n=8000`) |

### 2. Perbandingan Metrik Operasional & Hardware PMU pada Skala Kunci

| Skenario & Ukuran | Metrik | Insertion Sort | Merge Sort | Rasio (`Ins / Mrg`) |
|---|---|---:|---:|---:|
| **`average`, `n = 50`** *(di bawah $n^*$)* | Waktu median | **11,99 µs** | 19,65 µs | **0,61×** (Ins lebih cepat) |
| | Comparisons / Moves | 658 / 711 | 219 / 572 | 3,00× / 1,24× |
| | Allocations / Max Depth | **0 / 0** | 1 / 7 | — |
| | IPC / LLC Misses | **3,16** / **9** | 1,98 / 158 | **0,06×** LLC misses |
| **`average`, `n = 1.000`** | Waktu median | 4.725,20 µs | **774,92 µs** | **6,10×** (Mrg lebih cepat) |
| | Comparisons / Moves | 244.356 / 245.361 | **8.663 / 19.952** | 28,21× / 12,30× |
| | LLC Misses / Branch Misses | 26.664 / 44.219 | **3.132 / 15.620** | 8,51× / 2,83× |
| **`average`, `n = 8.000`** | Waktu median | 323,49 ms | **5,41 ms** | **59,78×** (Mrg lebih cepat) |
| | Comparisons / Moves | 15.745.126 / 15.753.133 | **92.879 / 207.616** | 169,52× / 75,88× |
| | LLC Misses / Branch Misses | 1.580.524 / 5.113.895 | **20.333 / 153.047** | 77,73× / 33,41× |
| **`worst`, `n = 8.000`** | Waktu median | 664,00 ms | **5,05 ms** | **131,56×** (Mrg lebih cepat) |
| | Comparisons | 31.357.742 | **58.492** | 536,10× |
| | LLC Misses / Branch Misses | 2.524.603 / 13.010.508 | **18.374 / 107.230** | 137,40× / 121,33× |
| **`incremental` (`k=5`), `n = 8.000`** | Waktu median | **706,02 µs** | 6.033,83 µs | **0,12×** (Ins 8,55× lebih cepat) |
| | Comparisons / Moves | **23.483 / 31.482** | 51.502 / 207.616 | **0,46× / 0,15×** |
| | LLC Misses / Branch Misses | **1.983 / 24.167** | 22.177 / 162.084 | **0,09× / 0,15×** |

### 3. Mengapa Insertion Sort Bisa Menang di $n$ Kecil meski Lebih Banyak Perbandingan?

Perhatikan data `average, n = 50`: Insertion Sort melakukan **3× lebih banyak perbandingan** (`658` vs `219`), namun **1,64× lebih cepat** (`11,99 µs` vs `19,65 µs`). Counter PMU Linux menjelaskan penyebab mikroarsitekturalnya secara langsung:
- **Zero heap allocation & zero call-stack overhead**: `MergeSort` wajib mengalokasikan buffer sementara `std::vector<Game>(n)` (1× heap allocation + konstruktor/destruktor `std::string` di dalam `Game`) dan melakukan rekursi sedalam $\lceil \log_2 n \rceil + 1 = 7$ level.
- **Lokalitas cache L1/LLC jauh lebih baik**: pada `n = 50`, seluruh working set Insertion Sort muat di L1 cache (**9 LLC misses**, **IPC = 3,16**), sedangkan alokasi buffer tambahan Merge Sort memicu **158 LLC misses** dan menurunkan **IPC ke 1,98**.
- Pada skenario `incremental` (`n = 8.000`, `k = 5`), elemen `0..7994` sudah terurut sehingga Insertion Sort hanya menyapu 1 perbandingan per elemen (berhenti seketika pada loop dalam) dan menggeser 5 item baru ke posisinya. Hasilnya: **0,09× LLC misses** (`1.983` vs `22.177`) dan **0,15× branch misses** (`24.167` vs `162.084`) dibanding Merge Sort yang tetap membelah dan menyalin seluruh 8.000 struct `Game` sebanyak $\lceil \log_2 8000 \rceil = 13$ tingkat.

---

## Options Considered

### Option A: Insertion Sort (Iteratif) Tunggal untuk Semua Beban Kerja

| Dimension | Assessment |
|---|---|
| Complexity | Rendah — ~25 baris kode iteratif, mudah diverifikasi |
| Cost (Memory & CPU) | Memori $O(1)$ (*0 alokasi heap*), namun waktu meledak $O(n^2)$ |
| Scalability | **Buruk** — pada `n = 8.000` (`worst`) mencapai **664 ms**; proyeksi pada dataset penuh `n = 16.598` mencapai **~2,85 detik** per request |
| Stability & Correctness | Stabil penuh (`<` ketat), akurat untuk semua edge case |

- **Pros:** Tercepat untuk `n ≤ 64`, `best` (~14× lebih cepat), dan `incremental` (~8,5× lebih cepat); bebas alokasi heap; lokalitas cache sangat baik.
- **Cons:** Tidak dapat diterima sebagai default untuk katalog penuh acak/terbalik karena pertumbuhan kuadratik memperburuk latensi UI dan pemborosan energi CPU (13 juta *branch misses* & 2,5 juta *LLC misses* di `n = 8.000`).

### Option B: Merge Sort (Rekursif) Tunggal untuk Semua Beban Kerja

| Dimension | Assessment |
|---|---|
| Complexity | Sedang — rekursif *divide-and-conquer* dengan 1 buffer pra-alokasi |
| Cost (Memory & CPU) | Memori tambahan $O(n)$ (`allocations = 1`), waktu konsisten $O(n \log n)$ |
| Scalability | **Sangat baik** — hanya **5,05–5,41 ms** di `n = 8.000` (proyeksi ~11–12 ms di `n = 16.598`) di semua distribusi input |
| Stability & Correctness | Stabil penuh (`>=` memilih sisi kiri lebih dulu) |

- **Pros:** Tahan terhadap input terbalik/adversarial (`worst` bahkan sedikit lebih cepat dari `average` karena pola cabang lebih terprediksi: `5,05 ms` vs `5,41 ms`); kurva $a \cdot n \log_2 n$ dengan $R^2 > 0{,}997$.
- **Cons:** Tidak adaptif — pada data yang sudah terurut (`best`) atau `incremental` tetap melakukan penyalinan buffer penuh (7–14× lebih lambat dari Insertion Sort); overhead alokasi buffer terasa pada `n ≤ 64`.

### Option C: Strategy Pattern + Merge Sort Default & Insertion Sort Selektif (Dipilih) → Evolusi Hybrid

| Dimension | Assessment |
|---|---|
| Complexity | Sedang — sudah tersedia melalui `SortStrategy` + `StrategyRegistry` |
| Cost (Memory & CPU) | Optimal sesuai konteks beban kerja; biaya *virtual dispatch* hanya 1× per `sort()` (diabaikan vs µs/ms) |
| Scalability | **Optimal** — $O(n \log n)$ di skala besar, $O(n)$ di *incremental/nearly sorted*, konstanta minimal di $n$ kecil |
| Maintainability | Sangat baik — menambah strategi baru (mis. `HybridMergeInsertionSort`) tidak menyentuh kode CLI, harness, atau dasbor |

- **Pros:** Menggabungkan jaminan worst-case Merge Sort dengan keunggulan konstanta/adaptivitas Insertion Sort; sejalan 100% dengan arsitektur pustaka standar modern (seperti **Timsort** di Python/Java yang memadukan Merge Sort dengan Insertion Sort untuk *run* pendek).
- **Cons:** Memerlukan dokumentasi panduan pemilihan algoritma (atau heuristik cutoff $K$ bila diotomatisasi ke strategi hybrid).

---

## Trade-off Analysis

1. **Throughput vs Prediktabilitas Latensi**:
   - Pada katalog publik/analitik yang urutannya tidak dijamin, risiko tail-latency $O(n^2)$ dari Insertion Sort terlalu tinggi (selisih **59,8× hingga 131,6×** di `n = 8.000`). Oleh sebab itu **Merge Sort** wajib menjadi default.
   - Sebaliknya, pada *pipeline* sinkronisasi harian yang hanya menambahkan `k = 5..20` judul baru ke snapshot terurut, mengulang Merge Sort penuh membuang ~88% waktu komputasi dan ~91% bandwidth cache dibanding Insertion Sort.
2. **Alokasi Memori vs Kecepatan**:
   - Struct `Game` memuat beberapa `std::string` (`name`, `platform`, `genre`, `publisher`). Setiap pergeseran (`moves`) memicu *move assignment* ringan (pointer swap), tetapi `MergeSort` tetap butuh satu kali alokasi `std::vector<Game>(n)` di awal. Pada `n ≤ 64`, biaya alokasi + rekursi tersebut melampaui keuntungan pengurangan jumlah perbandingan.
3. **Keterkaitan dengan Industri (Timsort / Introsort)**:
   - Nilai *crossover point* empiris $n^* \approx 66{,}7$ pada data acak `Game` selaras erat dengan ambang *minrun* `32..64` pada **Timsort** (CPython `list.sort`, OpenJDK `Arrays.sort` untuk objek).

---

## Consequences

- **Yang menjadi lebih mudah:**
  - Analis bisnis di halaman **Sort Explorer** dapat memilih `Merge Sort` (default) untuk keamanan skala penuh atau `Insertion Sort` saat menguji subset kecil / data hampir terurut tanpa perubahan kode apa pun.
  - Penambahan strategi hybrid di masa depan cukup mendaftarkan kelas baru `HybridMergeSort : public SortStrategy` ke [`StrategyRegistry`](../src/engine/include/sortbench/strategy_registry.hpp).
- **Yang menjadi lebih sulit / perlu diperhatikan:**
  - Pengguna yang memilih `Insertion Sort` secara manual pada skenario `average`/`worst` dengan `n` sangat besar (`n > 8.000`) akan mengalami waktu tunggu beberapa ratus milidetik hingga detik — dasbor menampilkan peringatan/informasi kompleksitas secara transparan.
- **Hal yang perlu ditinjau ulang di masa depan:**
  - Jika ukuran struct `Game` berubah signifikan (mis. berubah menjadi *SoA / index array* berisi `(double sales, uint32_t idx)`), nilai *crossover point* $n^*$ perlu diukur ulang dengan `sortbench bench` karena perubahan ukuran cache-line per elemen akan menggeser $n^*$.

---

## Action Items

1. [x] Implementasikan `InsertionSort` (iteratif, stabil) dan `MergeSort` (rekursif, stabil, 1 buffer) di balik kontrak [`SortStrategy`](../src/engine/include/sortbench/sort_strategy.hpp).
2. [x] Verifikasi empiris lintas 14 ukuran (`10..8000`) × 4 skenario (`best`, `average`, `worst`, `incremental`) dengan PMU Linux pada [`results/bench_summary.json`](../results/bench_summary.json).
3. [x] Tampilkan deteksi *crossover point* otomatis dan matriks keputusan ini secara interaktif di halaman [`4_ADR_Insight.py`](../src/dashboard/pages/4_ADR_Insight.py).
4. [ ] *(Opsional pasca-proyek)* Tambahkan strategi ketiga `HybridMergeInsertionSort` dengan cutoff subarray `K = 64` di `StrategyRegistry` untuk membandingkan percepatan terhadap Merge Sort murni.
