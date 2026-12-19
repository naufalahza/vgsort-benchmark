# Analisis Algoritma Pengurutan Insertion dan Merge pada Penjualan Global *Video Game*

[![C++23](https://img.shields.io/badge/Engine-C%2B%2B23-00599C?logo=cplusplus)](src/engine/)
[![Python 3.12+](https://img.shields.io/badge/Dashboard-Python%20%2B%20Streamlit-FF4B4B?logo=streamlit)](src/dashboard/)
[![Strategy Pattern](https://img.shields.io/badge/Pattern-Strategy%20Pattern-2E8B57)](src/engine/include/sortbench/sort_strategy.hpp)
[![Linux PMU](https://img.shields.io/badge/Telemetry-Linux%20perf__event__open-FCC624?logo=linux)](src/engine/profiler/perf_counters.cpp)

Proyek ini mengimplementasikan dan membandingkan algoritma Insertion Sort iteratif serta Merge Sort rekursif [1] pada studi kasus Fitur Urutkan Game berdasarkan Penjualan Global untuk dasbor internal *publisher* game. Sistem mengolah dataset Kaggle Video Game Sales sebanyak $16.598$ baris data game pada [data/vgsales.csv](data/vgsales.csv) dengan memisahkan mesin pengukuran C++23 dari dasbor visualisasi Python berbasis Streamlit.

## Daftar Isi

1. [Deskripsi Studi Kasus Permasalahan](#1-deskripsi-studi-kasus-permasalahan)
2. [Deskripsi Algoritma dan Relevansi](#2-deskripsi-algoritma-dan-relevansi)
3. [Mini Architecture Decision Record (ADR)](#3-mini-architecture-decision-record-adr)
4. [Cara Menjalankan Aplikasi](#4-cara-menjalankan-aplikasi)
5. [Tangkapan Layar Aplikasi dan Penjelasan](#5-tangkapan-layar-aplikasi-dan-penjelasan)
6. [Grafik Perbandingan Waktu Eksekusi](#6-grafik-perbandingan-waktu-eksekusi)
7. [Tabel dan Rangkuman Kompleksitas Algoritma](#7-tabel-dan-rangkuman-kompleksitas-algoritma)
8. [Analisis Perbandingan Algoritma](#8-analisis-perbandingan-algoritma)
9. [Referensi](#9-referensi)

## 1. Deskripsi Studi Kasus Permasalahan

### 1.1 Konteks Bisnis dan User Story

Analis bisnis pada sebuah *publisher* game membutuhkan cara yang cepat dan terukur untuk mengurutkan katalog game berdasarkan penjualan global agar judul dengan performa terbaik dapat langsung diidentifikasi. Selain kebutuhan penyajian data, sistem juga harus menyediakan sarana evaluasi efisiensi algoritma pengurutan di berbagai ukuran dan pola distribusi data.

> Sebagai analis bisnis *publisher* game, saya ingin mengurutkan daftar game berdasarkan penjualan global, sehingga saya bisa mengidentifikasi game dengan performa penjualan terbaik.

### 1.2 Karakteristik Dataset

Data pengujian diambil dari dataset Kaggle Video Game Sales oleh Gregory Smith yang berisi $16.598$ baris data valid dan $11$ kolom dengan ukuran berkas $1{,}3\text{ MB}$ [2]. Kolom yang digunakan meliputi `Rank`, `Name`, `Platform`, `Year`, `Genre`, `Publisher`, serta `Global_Sales` dalam satuan juta kopi sebagai kunci pengurutan utama. Hasil eksplorasi pada [data/NOTES.md](data/NOTES.md) menunjukkan terdapat $123$ baris yang mengandung koma di dalam tanda kutip RFC 4180, $271$ baris dengan `Year` bernilai `N/A`, serta $58$ baris dengan `Publisher` bernilai `N/A`. Selain itu, sebanyak $16.349$ dari $16.598$ baris atau $98{,}50\%$ memiliki nilai `Global_Sales` kembar karena hanya ada $623$ nilai unik, sehingga stabilitas pengurutan sangat penting untuk menjaga urutan relatif judul bernilai sama. Berkas asli sudah terurut *descending* dengan $0$ inversi, sehingga [ScenarioGenerator](src/engine/core/scenario.cpp) membentuk $4$ skenario uji deterministik menggunakan `seed` tetap, yaitu `best` (terurut *descending*), `average` (acak), `worst` (terbalik atau *ascending*), dan `incremental` (data terurut *descending* ditambah $k$ item baru).

### 1.3 Kebutuhan Fungsional dan Arsitektur Sistem

Sistem memisahkan lapisan komputasi dan pengukuran di C++23 [3] dari lapisan analisis serta visualisasi di Python melalui kontrak JSON eksplisit agar *overhead* antarmuka tidak memengaruhi waktu eksekusi. Seluruh algoritma pengurutan dan validator ditulis manual tanpa fungsi bawaan seperti `std::sort`, `std::stable_sort`, `std::is_sorted`, `qsort`, `sorted()`, maupun `.sort()`. Pengukuran waktu menggunakan `std::chrono::steady_clock` bersama penghitung operasi `OpCounter` dan *hardware counter* PMU Linux `perf_event_open` [4] hanya membungkus pemanggilan `strategy.sort()`.

```mermaid
flowchart TD
    subgraph PY["Python (uv): Presentation and Analysis"]
        UI["Streamlit Web Dashboard (localhost:8501)"]
        AN["Analysis: Polars, NumPy, SciPy Curve Fit, Plotly"]
        RUN["engine_runner.py (subprocess wrapper)"]
    end

    subgraph CPP["C++23: sortbench Engine"]
        CLI["CLI Layer (CLI11: info, sort, bench)"]
        DATA["CSV Loader (RFC 4180) and ScenarioGenerator"]
        STRAT["SortStrategy (Strategy Pattern and StrategyRegistry)"]
        PROF["Profiler: steady_clock, OpCounter, Linux PMU"]
        OUT["JSON and CSV Reporter"]
    end

    CSV[("data/vgsales.csv")]
    RES[("results/bench_summary.json and bench_raw.csv")]

    UI --> RUN -->|"spawn sortbench"| CLI
    CLI --> DATA --> STRAT
    PROF -.->|"hanya membungkus strategy.sort()"| STRAT
    STRAT --> OUT --> RES
    CSV --> DATA
    RES --> AN --> UI
```

## 2. Deskripsi Algoritma dan Relevansi

Kedua algoritma mengimplementasikan satu antarmuka tunggal `SortStrategy` pada [sort_strategy.hpp](src/engine/include/sortbench/sort_strategy.hpp) sesuai pola perancangan Strategy Pattern [5] dan didaftarkan melalui [StrategyRegistry](src/engine/include/sortbench/strategy_registry.hpp). Pendekatan ini memungkinkan kode pemanggil seperti handler CLI dan `BenchmarkHarness` menukar algoritma secara dinamis tanpa percabangan terhadap tipe konkret.

```cpp
class SortStrategy {
public:
    virtual ~SortStrategy() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual AlgoKind kind() const noexcept = 0;
    virtual void sort(std::span<Game> data, OpCounter& ops) const = 0;
};
```

### 2.1 Insertion Sort Iteratif

Implementasi pada [insertion_sort.cpp](src/engine/algorithms/insertion_sort.cpp) menjaga awalan `data[0..i-1]` tetap terurut dan pada setiap iterasi $i = 1, \dots, n - 1$ menyisipkan elemen `key` ke posisi yang tepat dengan menggeser elemen di sebelah kirinya ke kanan secara iteratif. Pergeseran dilakukan selama `data[j - 1].global_sales < key.global_sales` menggunakan operator perbandingan ketat sehingga elemen bernilai kembar tidak saling melewati dan sifat stabil tetap terjaga. Algoritma ini bekerja *in-place* dengan ruang tambahan $O(1)$, $0$ alokasi *heap*, kedalaman rekursi $0$, bersifat adaptif terhadap urutan awal, serta memanfaatkan lokalitas *cache* L1 secara baik.

### 2.2 Merge Sort Rekursif

Implementasi pada [merge_sort.cpp](src/engine/algorithms/merge_sort.cpp) menerapkan paradigma *divide-and-conquer* secara rekursif dengan membagi rentang `[lo, hi)` menjadi dua paruh sama besar hingga berukuran paling banyak $1$, lalu menggabungkannya kembali secara *descending* melalui fungsi `merge()`. Untuk menekan biaya alokasi, algoritma menyiapkan $1$ *buffer* pra-alokasi `std::vector<Game>(data.size())` di luar rekursi sehingga jumlah alokasi *heap* selalu $1$ dengan kedalaman rekursi maksimum $\lceil \log_2 n \rceil + 1$. Saat proses penggabungan, elemen dari paruh kiri dipilih lebih dulu apabila `data[l].global_sales >= data[r].global_sales` agar stabilitas tetap terjamin di seluruh tingkat rekursi.

### 2.3 Relevansi dengan Studi Kasus

Pemilihan kedua algoritma ini sesuai dengan kebutuhan katalog game karena keduanya stabil secara alami terhadap $98{,}50\%$ data `Global_Sales` kembar, termasuk $1.071$ judul dengan nilai $0{,}02$ juta kopi. Keduanya juga mewakili dua pola beban kerja yang berbeda dalam operasional nyata. Pengurutan katalog penuh atau acak pada rentang $n = 500$ hingga $n = 16.598$ memerlukan jaminan $O(n \log n)$ dari Merge Sort agar waktu respons tetap rendah, sedangkan penyaringan sempit berdasarkan `Genre` dan `Publisher` atau pembaruan inkremental berupa penambahan beberapa game baru pada daftar terurut memanfaatkan sifat adaptif dan bebas alokasi *heap* dari Insertion Sort.

## 3. Mini Architecture Decision Record (ADR)

### 3.1 Konteks dan Keputusan

Keputusan arsitektur lengkap terdokumentasi pada [docs/ADR-001-insertion-vs-merge.md](docs/ADR-001-insertion-vs-merge.md) dengan status diterima. Sistem menetapkan Merge Sort sebagai algoritma bawaan untuk pengurutan katalog umum, data acak, atau distribusi yang tidak diketahui pada ukuran $n \ge 64$ guna menghindari risiko pertumbuhan waktu kuadratik $O(n^2)$. Sementara itu, Insertion Sort dipilih secara terarah ketika ukuran data sangat kecil di bawah titik potong empiris atau ketika data sudah dan hampir terurut, termasuk saat melakukan pembaruan inkremental dengan $k$ item baru di mana $k \ll n$.

### 3.2 Matriks Keputusan Beban Kerja

Tabel berikut merangkum kondisi kapan Insertion Sort lebih menguntungkan dibandingkan Merge Sort berdasarkan hasil pengukuran empiris pada [results/bench_summary.json](results/bench_summary.json).

| Kondisi Beban Kerja | Rekomendasi Algoritma | Dasar Empiris |
|---|---|---|
| Katalog umum, acak, atau urutan tidak diketahui ($n \ge 64$) | Merge Sort (bawaan) | Jaminan $\Theta(n \log n)$, waktu median $5{,}41\text{ ms}$ pada $n = 8.000$ ($59{,}78\times$ hingga $131{,}56\times$ lebih cepat dari Insertion Sort), dan stabil. |
| Subset hasil filter sangat kecil ($n \le 64$ acak, $n \le 15$ terbalik) | Insertion Sort | Berada di bawah *crossover point* ($n^* \approx 66{,}7$ pada data acak), $0$ alokasi *heap*, $17{,}5\times$ lebih sedikit *LLC misses*, dan $1{,}64\times$ lebih cepat pada $n = 50$. |
| Data sudah atau hampir terurut serta *incremental append* ($k \ll n$) | Insertion Sort | Bersifat adaptif $O(n + k \cdot n)$, tercatat $8{,}55\times$ hingga $14{,}04\times$ lebih cepat pada $n = 8.000$ dengan penurunan *LLC misses* sebesar $91\%$. |
| Evolusi sistem produksi bergaya Timsort | Hybrid Merge dan Insertion ($K \in [32, 64]$) | Merge Sort menangani partisi besar dan Insertion Sort menangani *subarray* berukuran paling banyak $64$ elemen, selaras dengan ambang *minrun* pada Timsort [6]. |

### 3.3 Konsekuensi dan Arah Pengembangan

Penerapan Strategy Pattern membuat analis bisnis dapat beralih antara Merge Sort dan Insertion Sort di dasbor tanpa mengubah kode pemanggil, namun pemilihan Insertion Sort secara manual pada data acak atau terbalik berskala besar ($n > 8.000$) akan menghasilkan waktu tunggu ratusan milidetik hingga beberapa detik. Apabila struktur `Game` diubah di masa depan, misalnya menjadi larik indeks `(double sales, uint32_t idx)`, titik potong $n^*$ perlu diukur ulang karena perubahan ukuran elemen memengaruhi pemanfaatan *cache line*. Sebagai pengembangan lanjutan, strategi ketiga berupa `HybridMergeInsertionSort` dengan ambang $K = 64$ dapat didaftarkan langsung ke `StrategyRegistry`.

## 4. Cara Menjalankan Aplikasi

### 4.1 Prasyarat Sistem

Aplikasi mendukung sistem operasi Linux (native atau WSL2) serta Windows 10 dan Windows 11 arsitektur x64, dengan *graceful fallback* otomatis untuk fitur PMU Linux pada sistem non-Linux. Diperlukan kompiler C++23 berupa GCC versi 14 atau lebih baru (teruji pada `g++ 15.2.0`), Clang versi 18 dengan libc++ 18, atau Visual Studio 2022 versi 17.10 ke atas pada Windows. Perangkat bangun yang dibutuhkan meliputi CMake versi 3.28 atau lebih baru [7], Ninja (opsional di Windows bila memakai preset `vs`), vcpkg yang sudah disertakan sebagai *git submodule* pada direktori `vcpkg/` [8], serta `uv` untuk mengelola lingkungan Python versi 3.12 ke atas secara otomatis [9].

### 4.2 Instalasi dan Eksekusi di Linux atau WSL2

Jalankan perintah berikut dari direktori root repositori untuk menginisialisasi submodule vcpkg, membangun *engine* C++23 pada mode rilis, menjalankan pengujian unit GoogleTest [10], menyinkronkan pustaka Python, serta membuka dasbor Streamlit [11]. Langkah *benchmark* penuh bersifat opsional karena berkas [results/bench_summary.json](results/bench_summary.json) dan [results/bench_raw.csv](results/bench_raw.csv) sudah tersedia di repositori.

```bash
git submodule update --init
cmake --preset release
cmake --build --preset release
ctest --test-dir build/release --output-on-failure

uv sync

# Opsional: jalankan ulang benchmark penuh ke results/
./build/release/sortbench bench --data data/vgsales.csv \
    --sizes 10,20,30,50,75,100,200,400,600,800,1000,2000,4000,8000 \
    --scenarios best,average,worst,incremental \
    --reps 31 --warmup 3 --seed 42 --incremental-k 5 --pmu auto --out results/

uv run streamlit run src/dashboard/app.py
```

### 4.3 Instalasi dan Eksekusi di Windows 10/11

Pada PowerShell biasa di Windows, gunakan preset Visual Studio `vs` agar tidak memerlukan Ninja, lalu jalankan dasbor Streamlit yang akan mendeteksi berkas `sortbench.exe` secara otomatis. Setelah server berjalan, buka `http://localhost:8501` pada peramban untuk mengakses seluruh halaman dasbor.

```powershell
git submodule update --init
cmake --preset vs
cmake --build --preset vs-release
ctest --preset vs-release

uv sync

.\build\vs\Release\sortbench.exe info
.\build\vs\Release\sortbench.exe sort --data data\vgsales.csv --algo merge --n 500 --scenario average --top 10

uv run streamlit run src/dashboard/app.py
```

Pada mode `--pmu auto`, *engine* membaca *counter* ruang pengguna (`exclude_kernel=1`, `exclude_hv=1`) melalui `perf_event_open` tanpa memerlukan hak `sudo` ataupun perubahan `/proc/sys/kernel/perf_event_paranoid`. Jika akses PMU dibatasi oleh kernel atau aplikasi dijalankan di Windows, *engine* tetap berjalan normal dengan `metrics.pmu` bernilai `null`, sedangkan hasil PMU yang sudah tersimpan di direktori `results/` tetap dapat dilihat pada halaman Hardware Profile.

### 4.4 Panduan Uji Manual per Tahap

<details>
<summary>Buka panduan verifikasi manual langkah demi langkah (Proses 0 sampai Proses 6)</summary>

#### Proses 0: Setup dan Build Environment

Perintah berikut memastikan vcpkg memasang `cli11` [12], `nlohmann-json` [13], dan `gtest` [10], lalu membangun preset `debug` serta `release` dengan $0$ peringatan kompiler dan membentuk `.venv/` melalui `uv`.

```bash
git submodule update --init
cmake --preset debug && cmake --build --preset debug
cmake --preset release && cmake --build --preset release
uv sync
```

#### Proses 1: Verifikasi Dataset

Perintah berikut memeriksa ukuran berkas sekitar $1{,}3\text{ MB}$ dengan total $16.599$ baris yang terdiri atas $1$ baris *header* dan $16.598$ data game.

```bash
ls -lh data/vgsales.csv
wc -l data/vgsales.csv
head -n 5 data/vgsales.csv
```

#### Proses 2: Uji Core Engine dan Unit Test C++23

Kedua perintah berikut harus meluluskan seluruh $38$ dari $38$ pengujian GoogleTest pada mode `debug` maupun `release`, termasuk pemeriksaan urutan *descending*, stabilitas nilai kembar, paritas hasil, `OpCounter`, parser CSV, dan reporter JSON/CSV.

```bash
ctest --test-dir build/debug --output-on-failure
ctest --test-dir build/release --output-on-failure
```

#### Proses 3: Uji Profiler dan Hardware Counter PMU

Perintah berikut memverifikasi keluaran JSON valid pada subcommand `info` dan `sort`, dengan `metrics.pmu` bernilai `null` saat `--pmu off` serta kode keluar $0$ saat `--pmu auto`.

```bash
./build/release/sortbench info --json
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --top 5 --pmu off --json
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --top 5 --pmu auto --json
```

#### Proses 4: Uji CLI sort dan bench

Pengujian ini memeriksa Insertion Sort pada kasus `best` ($n = 500$ harus menghasilkan $499$ perbandingan dan $0$ alokasi), penyaringan `Genre` dan `Publisher`, serta *smoke benchmark* ke `/tmp` dengan ekspektasi $1 + (2 \times 4 \times 6 \times 7) = 337$ baris pada `bench_raw.csv`.

```bash
./build/release/sortbench sort --data data/vgsales.csv --algo insertion --n 500 --scenario best --top 5 --pmu off --json
./build/release/sortbench sort --data data/vgsales.csv --algo merge --n 200 --scenario average --genre Action --publisher Nintendo --top 10 --pmu auto --json
./build/release/sortbench bench --data data/vgsales.csv --sizes 100,200,400,600,800,1000 --scenarios best,average,worst,incremental --reps 7 --seed 42 --pmu auto --out /tmp/sortbench_test
wc -l /tmp/sortbench_test/bench_raw.csv
rm -rf /tmp/sortbench_test
```

#### Proses 5: Uji Python Analysis dan Dasbor Streamlit

Rangkaian perintah ini memastikan seluruh $11$ dari $11$ pengujian `pytest` lulus, `ruff` mencatat $0$ pelanggaran gaya maupun lint, dan $5$ halaman dasbor berjalan normal di `http://localhost:8501`.

```bash
uv run pytest -v
uv run ruff check src/dashboard
uv run ruff format --check src/dashboard
uv run streamlit run src/dashboard/app.py
```

#### Proses 6: Audit Kepatuhan Larangan Sort Bawaan

Kedua perintah `grep` berikut harus menghasilkan $0$ baris keluaran untuk membuktikan tidak ada pemanggilan fungsi pengurutan bawaan bahasa pada jalur kode *engine* maupun dasbor.

```bash
grep -rnE "std::(ranges::)?(stable_|partial_)?sort|std::(ranges::)?is_sorted|\bqsort\b" src/engine/
grep -rnE "\bsorted\s*\(|\.sort\s*\(|np\.sort\s*\(" src/dashboard/
```

</details>

## 5. Tangkapan Layar Aplikasi dan Penjelasan

Seluruh tangkapan layar berikut diambil dari dasbor web Streamlit yang berjalan secara lokal dan terhubung langsung ke berkas eksekusi C++23 `build/release/sortbench`.

### 5.1 Halaman Utama

![Halaman Utama Dasbor](screenshots/ui_home.png)

Halaman utama menampilkan $4$ indikator kesiapan sistem secara langsung dari keluaran `sortbench info --json`, yaitu status berkas eksekusi C++23, ketersediaan *hardware* PMU Linux pada prosesor AMD Ryzen 5 6600H, keberadaan dataset `data/vgsales.csv`, serta status berkas hasil di `results/`. Bagian bawah halaman turut menyajikan informasi kompiler `g++ 15.2.0`, *flag* optimasi `-O2 -march=native -fno-omit-frame-pointer`, dan daftar algoritma yang terdaftar pada `StrategyRegistry`.

### 5.2 Halaman Sort Explorer

![Halaman Sort Explorer](screenshots/ui_sort_explorer.png)

Halaman Sort Explorer merupakan antarmuka utama fitur pengguna untuk memilih algoritma melalui kontrak `SortStrategy`, mengatur ukuran sampel $n$, memilih skenario input, serta menyaring data berdasarkan `Genre` dan `Publisher`. Pada contoh pengujian $n = 500$ dengan skenario `average`, Merge Sort mencatat waktu $307{,}97\ \mu\text{s}$ ($3.850$ perbandingan, $1$ alokasi, kedalaman $10$), sedangkan Insertion Sort memerlukan $1{,}459\text{ ms}$ ($59.979$ perbandingan, $0$ alokasi), sehingga Merge Sort $4{,}74\times$ lebih cepat. Halaman ini juga menampilkan metrik PMU, status validasi urutan, dan tabel daftar game terlaris.

### 5.3 Halaman Benchmark Report

![Halaman Benchmark Report](screenshots/ui_benchmark_report.png)

Halaman Benchmark Report menyajikan laporan efisiensi interaktif berbasis Plotly [14] yang dibaca dari `results/bench_summary.json` serta diolah menggunakan Polars [15], NumPy [16], dan SciPy [17]. Pengguna dapat memicu ulang *benchmark* dari bilah samping dan melihat ringkasan $112$ konfigurasi dengan $R = 31$ pengulangan dan `seed` bernilai $42$. Visualisasi yang ditampilkan meliputi grafik waktu median beserta pita IQR $p_{25}$ hingga $p_{75}$, grafik jumlah perbandingan kunci, serta plot skala *log-log* dengan kurva regresi dan nilai koefisien determinasi $R^2$.

### 5.4 Halaman Hardware Profile

![Halaman Hardware Profile](screenshots/ui_hardware_profile.png)

Halaman Hardware Profile menampilkan profil mikroarsitektur CPU yang direkam oleh `perf_event_open` Linux, meliputi *Instructions per Cycle* (IPC), *LLC misses*, dan *branch misses* lintas ukuran input $n$. Selain grafik tren, halaman ini menyertakan ringkasan metrik pada ukuran terbesar $n = 8.000$ untuk membandingkan perilaku *cache* dan prediksi cabang kedua algoritma. Apabila data diambil tanpa akses PMU, halaman akan menampilkan pemberitahuan informatif tanpa menimbulkan galat.

### 5.5 Halaman ADR Insight

![Halaman ADR Insight](screenshots/ui_adr_insight.png)

Halaman ADR Insight mendeteksi secara otomatis titik potong (*crossover point*) $n^*$ pada setiap skenario, yakni $n^* \approx 67$ untuk `average` dan $n^* \approx 15$ untuk `worst`, sementara Insertion Sort unggul di seluruh rentang pada skenario `best` dan `incremental`. Halaman ini juga memvisualisasikan rasio waktu $t_{\text{Ins}} / t_{\text{Mrg}}$ terhadap garis impas $y = 1{,}0$ serta merangkum matriks keputusan arsitektur untuk pemilihan algoritma.

## 6. Grafik Perbandingan Waktu Eksekusi

Eksperimen dilakukan pada build rilis menggunakan `g++ 15.2.0` dengan *flag* `-O2 -march=native -fno-omit-frame-pointer` pada prosesor AMD Ryzen 5 6600H yang diikat ke $1$ inti (`taskset -c 2`). Pengujian menggunakan $3$ kali pemanasan (*warmup*), $R = 31$ pengulangan, `seed` bernilai $42$, dan $k = 5$ untuk skenario inkremental pada $14$ ukuran input ($10, 20, 30, 50, 75, 100, 200, 400, 600, 800, 1.000, 2.000, 4.000, 8.000$). Kombinasi $14$ ukuran, $4$ skenario, dan $2$ algoritma menghasilkan $112$ konfigurasi atau $3.472$ sampel mentah yang tersimpan pada [results/bench_raw.csv](results/bench_raw.csv) dan diekspor ke PNG menggunakan Kaleido [18].

### 6.1 Waktu Eksekusi Median terhadap Ukuran Input

![Grafik Waktu Eksekusi vs n untuk Best, Average, Worst](screenshots/time_vs_n_scenarios.png)

Grafik ini memperlihatkan kurva waktu eksekusi median beserta pita IQR $p_{25}$ hingga $p_{75}$ untuk skenario `best`, `average`, dan `worst`. Pada skenario `average` dan `worst`, waktu Insertion Sort meningkat tajam secara parabolik hingga mencapai $323{,}49\text{ ms}$ dan $664{,}00\text{ ms}$ pada $n = 8.000$, sedangkan Merge Sort tetap landai di kisaran $5{,}05\text{ ms}$ hingga $5{,}41\text{ ms}$.

### 6.2 Jumlah Perbandingan Kunci terhadap Ukuran Input

![Grafik Jumlah Perbandingan vs n](screenshots/comparisons_vs_n.png)

Grafik ini membandingkan jumlah operasi perbandingan pada kunci `Global_Sales` yang direkam oleh `OpCounter`. Pada $n = 8.000$, Insertion Sort melakukan $15.745.126$ perbandingan pada `average` dan $31.357.742$ perbandingan pada `worst`, sementara Merge Sort hanya memerlukan $92.879$ dan $58.492$ perbandingan pada dua skenario yang sama.

### 6.3 Skala Log-Log dan Curve Fitting Teoretis

![Grafik Skala Log-Log dan Curve Fit SciPy](screenshots/time_vs_n_loglog.png)

Plot *log-log* menampilkan garis kecenderungan waktu eksekusi bersama hasil *curve fitting* SciPy [17] untuk model $a \cdot n^2$ dan $a \cdot n \log_2 n$. Pada skenario `average` dan `worst`, kurva Insertion Sort membentuk garis lurus dengan kemiringan mendekati $2$, sedangkan kurva Merge Sort memiliki kemiringan yang sedikit lebih besar dari $1$ sesuai perilaku $n \log_2 n$.

### 6.4 Rasio Waktu, Crossover Point, dan Skenario Incremental

![Grafik Crossover Point dan Skenario Incremental](screenshots/crossover_and_incremental.png)

Grafik kiri memperlihatkan rasio waktu $t_{\text{Ins}} / t_{\text{Mrg}}$ terhadap garis impas $1{,}0$ yang menandai perpindahan keunggulan dari Insertion Sort ke Merge Sort pada $n^* \approx 66{,}7$ (`average`) dan $n^* \approx 15{,}4$ (`worst`). Grafik kanan menunjukkan skenario `incremental` dengan $k = 5$, di mana Insertion Sort tetap berada jauh di bawah Merge Sort hingga $n = 8.000$.

### 6.5 Profil Hardware PMU Linux

![Grafik Profil Hardware PMU Linux](screenshots/hardware_profile.png)

Grafik ini menyajikan metrik IPC, *LLC misses*, dan *branch misses* dari *hardware counter* PMU Linux terhadap ukuran input $n$. Terlihat bahwa lonjakan waktu Insertion Sort pada skala besar diiringi oleh kenaikan tajam *LLC misses* dan *branch misses* akibat pola pergeseran elemen yang melampaui kapasitas *cache* L1 dan L2.

## 7. Tabel dan Rangkuman Kompleksitas Algoritma

### 7.1 Rangkuman Kompleksitas Teoretis

Tabel berikut merangkum kelas kompleksitas waktu, ruang tambahan, serta karakteristik implementasi kedua algoritma berdasarkan analisis teoretis CLRS [1] dan rancangan implementasi pada proyek ini.

| Dimensi | Insertion Sort (Iteratif) | Merge Sort (Rekursif) |
|---|---|---|
| Jenis implementasi | Iteratif (`AlgoKind::Iterative`) | Rekursif *divide-and-conquer* (`AlgoKind::Recursive`) |
| Kompleksitas waktu (*best case*) | $\Theta(n)$ ($n - 1$ perbandingan) | $\Theta(n \log n)$ |
| Kompleksitas waktu (*average case*) | $\Theta(n^2)$ ($\approx n^2 / 4$ perbandingan) | $\Theta(n \log n)$ |
| Kompleksitas waktu (*worst case*) | $\Theta(n^2)$ (maksimal $n(n - 1) / 2$ perbandingan) | $\Theta(n \log n)$ |
| Kompleksitas waktu (*incremental*, $k$ item baru) | $O(n + k \cdot n)$ | $\Theta(n \log n)$ |
| Kompleksitas ruang tambahan | $O(1)$ (*in-place*) | $O(n)$ ($1$ *buffer* dan $O(\log n)$ *call stack*) |
| Jumlah alokasi *heap* | $0$ | $1$ (*buffer* tunggal ukuran $n$) |
| Kedalaman rekursi maksimum | $0$ | $\lceil \log_2 n \rceil + 1$ ($14$ pada $n = 8.000$) |
| Stabilitas pada `Global_Sales` kembar | Stabil (operator ketat `<`) | Stabil (pilih kiri saat `>=`) |
| Adaptif terhadap urutan awal | Ya | Tidak |

### 7.2 Cuplikan Data Empiris Kunci

Tabel berikut menampilkan nilai median dari $R = 31$ pengulangan pada [results/bench_summary.json](results/bench_summary.json) untuk titik ukuran representatif di sekitar batas wajib dan *crossover point*.

| Skenario | $n$ | Insertion Median | Merge Median | Rasio $t_{\text{Ins}} / t_{\text{Mrg}}$ | Perbandingan (Ins vs Mrg) | LLC Misses (Ins vs Mrg) | Branch Misses (Ins vs Mrg) |
|---|---:|---:|---:|---:|---:|---:|---:|
| `best` | $100$ | $3{,}91\ \mu\text{s}$ | $33{,}01\ \mu\text{s}$ | $0{,}12\times$ | $99$ vs $316$ | $10$ vs $39$ | $2$ vs $54$ |
| `best` | $1.000$ | $39{,}33\ \mu\text{s}$ | $625{,}48\ \mu\text{s}$ | $0{,}06\times$ | $999$ vs $4.932$ | $162$ vs $1.630$ | $231$ vs $18.835$ |
| `best` | $8.000$ | $505{,}15\ \mu\text{s}$ | $7.090{,}49\ \mu\text{s}$ | $0{,}07\times$ | $7.999$ vs $51.456$ | $747$ vs $22.873$ | $24.785$ vs $259.845$ |
| `average` | $50$ | $11{,}99\ \mu\text{s}$ | $19{,}65\ \mu\text{s}$ | $0{,}61\times$ | $658$ vs $219$ | $9$ vs $158$ | $82$ vs $22$ |
| `average` | $75$ | $22{,}92\ \mu\text{s}$ | $19{,}11\ \mu\text{s}$ | $1{,}20\times$ | $1.330$ vs $377$ | $8$ vs $40$ | $143$ vs $100$ |
| `average` | $100$ | $42{,}42\ \mu\text{s}$ | $26{,}31\ \mu\text{s}$ | $1{,}61\times$ | $2.391$ vs $544$ | $20$ vs $59$ | $375$ vs $75$ |
| `average` | $1.000$ | $4.725{,}20\ \mu\text{s}$ | $774{,}92\ \mu\text{s}$ | $6{,}10\times$ | $244.356$ vs $8.663$ | $26.664$ vs $3.132$ | $44.219$ vs $15.620$ |
| `average` | $8.000$ | $323.487{,}78\ \mu\text{s}$ | $5.411{,}41\ \mu\text{s}$ | $59{,}78\times$ | $15.745.126$ vs $92.879$ | $1.580.524$ vs $20.333$ | $5.113.895$ vs $153.047$ |
| `worst` | $10$ | $1{,}24\ \mu\text{s}$ | $2{,}04\ \mu\text{s}$ | $0{,}61\times$ | $45$ vs $20$ | $4$ vs $38$ | $5$ vs $3$ |
| `worst` | $20$ | $4{,}68\ \mu\text{s}$ | $3{,}99\ \mu\text{s}$ | $1{,}17\times$ | $189$ vs $50$ | $99$ vs $27$ | $33$ vs $4$ |
| `worst` | $1.000$ | $8.992{,}69\ \mu\text{s}$ | $442{,}35\ \mu\text{s}$ | $20{,}33\times$ | $490.607$ vs $5.693$ | $49.354$ vs $1.274$ | $119.041$ vs $9.364$ |
| `worst` | $8.000$ | $663.998{,}37\ \mu\text{s}$ | $5.047{,}21\ \mu\text{s}$ | $131{,}56\times$ | $31.357.742$ vs $58.492$ | $2.524.603$ vs $18.374$ | $13.010.508$ vs $107.230$ |
| `incremental` ($k = 5$) | $100$ | $6{,}81\ \mu\text{s}$ | $27{,}02\ \mu\text{s}$ | $0{,}25\times$ | $327$ vs $331$ | $13$ vs $55$ | $22$ vs $105$ |
| `incremental` ($k = 5$) | $1.000$ | $93{,}05\ \mu\text{s}$ | $434{,}28\ \mu\text{s}$ | $0{,}21\times$ | $4.003$ vs $4.966$ | $289$ vs $1.452$ | $1.308$ vs $8.869$ |
| `incremental` ($k = 5$) | $8.000$ | $706{,}02\ \mu\text{s}$ | $6.033{,}83\ \mu\text{s}$ | $0{,}12\times$ | $23.483$ vs $51.502$ | $1.983$ vs $22.177$ | $24.167$ vs $162.084$ |

### 7.3 Validasi Statistik Curve Fitting

Tabel berikut merangkum koefisien determinasi $R^2$ dari hasil pencocokan kurva menggunakan SciPy [17] untuk model asimtotik tanpa intersep, regresi OLS penuh, serta model pembanding.

| Algoritma | Skenario | Model Teoretis | $R^2$ ($0$-Intercept) | $R^2$ (OLS Penuh) | $R^2$ Model Pembanding |
|---|---|---|---:|---:|---:|
| Insertion Sort | `best` | Linear ($a \cdot n$) | $0{,}9943$ | $0{,}9966$ | $n \log_2 n$: $0{,}9985$ |
| Insertion Sort | `average` | Kuadratik ($a \cdot n^2$) | $0{,}9993$ | $0{,}9998$ | $n \log_2 n$: $0{,}9356$ |
| Insertion Sort | `worst` | Kuadratik ($a \cdot n^2$) | $0{,}9996$ | $0{,}9999$ | $n \log_2 n$: $0{,}9376$ |
| Insertion Sort | `incremental` | Linear ($a \cdot n$) | $0{,}9967$ | $0{,}9972$ | $n \log_2 n$: $0{,}9981$ |
| Merge Sort | `best` | $a \cdot n \log_2 n$ | $0{,}9997$ | $0{,}9999$ | - |
| Merge Sort | `average` | $a \cdot n \log_2 n$ | $0{,}9974$ | $0{,}9978$ | - |
| Merge Sort | `worst` | $a \cdot n \log_2 n$ | $0{,}9995$ | $0{,}9997$ | - |
| Merge Sort | `incremental` | $a \cdot n \log_2 n$ | $0{,}9953$ | $0{,}9957$ | - |

## 8. Analisis Perbandingan Algoritma

### 8.1 Analisis Teoretis Insertion Sort (CLRS Bab 2)

Berdasarkan analisis baris demi baris pada *Introduction to Algorithms* edisi keempat Bab 2 (Bagian 2.1 dan 2.2) [1], setiap baris $k$ pada prosedur `INSERTION-SORT(A, n)` membutuhkan biaya konstan $c_k$, sedangkan baris komentar ke-$3$ tidak memiliki biaya eksekusi. Dengan memisalkan $t_i$ sebagai jumlah pengujian kondisi kalang `while` pada iterasi $i \in \{2, \dots, n\}$, total waktu eksekusi $T(n)$ dinyatakan sebagai berikut.

$$
T(n) = c_1 n + c_2(n - 1) + c_4(n - 1) + c_5 \sum_{i=2}^{n} t_i + c_6 \sum_{i=2}^{n} (t_i - 1) + c_7 \sum_{i=2}^{n} (t_i - 1) + c_8(n - 1)
$$

Pada kasus terbaik (*best case*), larik sudah terurut *descending* sehingga kondisi `while` langsung berhenti dan $t_i = 1$ untuk setiap $i$, menghasilkan fungsi linear $T(n) = (c_1 + c_2 + c_4 + c_5 + c_8)n - (c_2 + c_4 + c_5 + c_8) = \Theta(n)$ dengan tepat $n - 1$ perbandingan. Pada kasus terburuk (*worst case*), larik terurut terbalik tanpa nilai kembar sehingga $t_i = i$ untuk setiap $i$. Dengan menyubstitusikan identitas deret $\sum_{i=2}^{n} i = \frac{n(n + 1)}{2} - 1$ dan $\sum_{i=2}^{n} (i - 1) = \frac{n(n - 1)}{2}$, diperoleh fungsi kuadratik berikut.

$$
T(n) = \left(\frac{c_5 + c_6 + c_7}{2}\right)n^2 + \left(c_1 + c_2 + c_4 + \frac{c_5 - c_6 - c_7}{2} + c_8\right)n - (c_2 + c_4 + c_5 + c_8) = \Theta(n^2)
$$

Pada kasus rata-rata (*average case*), secara ekspektasi separuh elemen pada *subarray* `A[1 : i - 1]` bernilai lebih kecil dari `key`, sehingga $t_i \approx i / 2$ dan kompleksitas waktunya tetap berada pada kelas kuadratik $\Theta(n^2)$.

### 8.2 Analisis Teoretis Merge Sort (CLRS Bab 2 dan Bab 4)

Pada CLRS Bab 2 (Bagian 2.3) [1], Merge Sort dianalisis melalui tahapan *divide-and-conquer*. Tahap pembagian indeks tengah memerlukan waktu $D(n) = \Theta(1)$, tahap penyelesaian rekursif dua *subarray* berukuran $n / 2$ memerlukan waktu $2T(n / 2)$, dan tahap penggabungan melalui prosedur `MERGE` memerlukan waktu $C(n) = \Theta(n)$. Karena algoritma selalu membelah dan menggabungkan tanpa melihat urutan awal, relasi rekurensi berikut berlaku seragam pada *best*, *average*, maupun *worst case*.

$$
T(n) = \begin{cases} \Theta(1) & \text{jika } n = 1, \\ 2T(n / 2) + \Theta(n) & \text{jika } n > 1. \end{cases}
$$

Solusi asimtotik rekurensi tersebut diselesaikan menggunakan *Master Method* pada CLRS Bab 4 (Bagian 4.5, Teorema 4.1) [1] untuk bentuk umum $T(n) = aT(n / b) + f(n)$ dengan $a > 0$ dan $b > 1$. Dari rekurensi Merge Sort diperoleh parameter $a = 2$, $b = 2$, serta fungsi pendorong $f(n) = \Theta(n)$. Fungsi pembanding (*watershed function*) bernilai $n^{\log_b a} = n^{\log_2 2} = n^1 = n$. Karena terdapat konstanta $k = 0 \ge 0$ sedemikian hingga $f(n) = \Theta(n^{\log_b a} \lg^k n) = \Theta(n \lg^0 n) = \Theta(n)$, maka Kasus 2 pada Teorema Master berlaku dan menghasilkan batas ketat berikut, dengan $\lg n$ menyatakan $\log_2 n$.

$$
T(n) = \Theta(n^{\log_b a} \lg^{k + 1} n) = \Theta(n \lg n)
$$

### 8.3 Kesesuaian Pertumbuhan Waktu Empiris dengan Teori

Hasil pengukuran pada [results/bench_summary.json](results/bench_summary.json) dengan median variabilitas antar-repetisi $\text{IQR} / \text{median} = 9{,}79\%$ mengonfirmasi prediksi asimtotik CLRS secara kuat. Pada skenario `average` dan `worst`, model kuadratik $a \cdot n^2$ cocok dengan data Insertion Sort masing-masing sebesar $R^2 = 0{,}9993$ dan $R^2 = 0{,}9996$, jauh melampaui model pembanding $n \log_2 n$ yang hanya mencapai $R^2 \approx 0{,}936$. Ketika ukuran input digandakan dari $n = 4.000$ menjadi $n = 8.000$, waktu Insertion Sort naik $4{,}46\times$ pada `average` (dari $72{,}56\text{ ms}$ ke $323{,}49\text{ ms}$) dan $4{,}32\times$ pada `worst` (dari $153{,}70\text{ ms}$ ke $664{,}00\text{ ms}$), mendekati rasio teoretis $2^2 = 4$ dengan sedikit kelebihan akibat tekanan *cache* LLC. Sebaliknya, Merge Sort hanya meningkat $2{,}18\times$ pada `average` (dari $2{,}48\text{ ms}$ ke $5{,}41\text{ ms}$), sangat dekat dengan rasio teoretis $(2n \lg 2n) / (n \lg n) \approx 2{,}17$, serta mempertahankan $R^2 > 0{,}995$ pada seluruh skenario.

### 8.4 Jumlah Perbandingan dan Pengaruh Data Kembar

Pengukuran `OpCounter` memperlihatkan kecocokan eksak pada skenario `best`, di mana Insertion Sort mencatat tepat $n - 1$ perbandingan, yaitu $99$ pada $n = 100$, $999$ pada $n = 1.000$, dan $7.999$ pada $n = 8.000$. Pada skenario `worst` dengan $n = 8.000$, jumlah perbandingan Insertion Sort tercatat $31.357.742$, sedikit lebih rendah sebesar $2{,}0\%$ dibandingkan batas maksimum teoretis $n(n - 1) / 2 = 31.996.000$. Selisih ini disebabkan oleh karakteristik `vgsales.csv` yang memiliki $98{,}50\%$ nilai `Global_Sales` kembar serta penggunaan operator perbandingan ketat `<` agar algoritma tetap stabil, sehingga elemen bernilai sama menghentikan kalang `while` lebih awal tanpa saling menggeser.

### 8.5 Sifat Adaptif pada Skenario Best dan Incremental

Pada skenario `best` dan `incremental` dengan $k = 5$, Insertion Sort secara konsisten mengungguli Merge Sort di seluruh rentang $n = 10$ hingga $n = 8.000$. Pada $n = 8.000$, Insertion Sort lebih cepat $14{,}04\times$ pada `best` ($505{,}15\ \mu\text{s}$ dibanding $7.090{,}49\ \mu\text{s}$) dan $8{,}55\times$ pada `incremental` ($706{,}02\ \mu\text{s}$ dibanding $6.033{,}83\ \mu\text{s}$). Hal ini terjadi karena sifat adaptif Insertion Sort hanya memeriksa $1$ perbandingan per elemen yang sudah terurut, sedangkan Merge Sort tetap menjalankan pembelahan rekursif dan penyalinan *buffer* penuh $\Theta(n \lg n)$ sesuai relasi rekurensi yang non-adaptif.

### 8.6 Crossover Point dan Profil Mikroarsitektur PMU

Telemetri PMU Linux menjelaskan mengapa Insertion Sort tetap lebih cepat di bawah *crossover point* $n^* \approx 66{,}7$ (`average`) meskipun melakukan lebih banyak perbandingan. Pada `average` dengan $n = 50$, Insertion Sort melakukan $658$ perbandingan atau $3{,}00\times$ lebih banyak dari Merge Sort sebesar $219$, namun selesai $1{,}64\times$ lebih cepat ($11{,}99\ \mu\text{s}$ dibanding $19{,}65\ \mu\text{s}$) karena beroperasi *in-place* di *cache* L1 dengan $9$ *LLC misses* dan IPC sebesar $3{,}16$, sedangkan alokasi *buffer* Merge Sort memicu $158$ *LLC misses* dan menurunkan IPC ke $1{,}98$. Sebaliknya, pada `average` dengan $n = 8.000$, data melampaui kapasitas *cache* L1 dan L2 sehingga pergeseran $O(n^2)$ Insertion Sort memicu $1.580.524$ *LLC misses* ($77{,}7\times$ dari Merge Sort sebesar $20.333$) dan $5.113.895$ *branch misses* ($33{,}4\times$ dari Merge Sort sebesar $153.047$).

## 9. Referensi

[1] T. H. Cormen, C. E. Leiserson, R. L. Rivest, and C. Stein, *Introduction to Algorithms*, 4th ed. Cambridge, MA, USA: MIT Press, 2022.

[2] G. Smith, "Video Game Sales," Kaggle, 2016. [Online]. Available: https://www.kaggle.com/datasets/gregorut/videogamesales

[3] ISO/IEC, *Information technology: Programming languages, C++*, ISO/IEC 14882:2024, 2024.

[4] M. Kerrisk, "perf_event_open(2)," *Linux Programmer's Manual*. [Online]. Available: https://man7.org/linux/man-pages/man2/perf_event_open.2.html

[5] E. Gamma, R. Helm, R. Johnson, and J. Vlissides, *Design Patterns: Elements of Reusable Object-Oriented Software*. Reading, MA, USA: Addison-Wesley, 1994.

[6] T. Peters, "listsort.txt: Timsort Description," CPython Documentation, 2002. [Online]. Available: https://github.com/python/cpython/blob/main/Objects/listsort.txt

[7] Kitware, "CMake Documentation." [Online]. Available: https://cmake.org/documentation/

[8] Microsoft, "vcpkg Documentation." [Online]. Available: https://learn.microsoft.com/en-us/vcpkg/

[9] Astral, "uv Documentation." [Online]. Available: https://docs.astral.sh/uv/

[10] Google, "GoogleTest User's Guide." [Online]. Available: https://google.github.io/googletest/

[11] Snowflake, "Streamlit Documentation." [Online]. Available: https://docs.streamlit.io/

[12] H. Schreiner, "CLI11: Command Line Parser for C++11 and Beyond." [Online]. Available: https://cliutils.github.io/CLI11/book/

[13] N. Lohmann, "JSON for Modern C++." [Online]. Available: https://json.nlohmann.me/

[14] Plotly Technologies Inc., "Plotly Open Source Graphing Library for Python." [Online]. Available: https://plotly.com/python/

[15] Polars, "Polars User Guide." [Online]. Available: https://docs.pola.rs/

[16] NumPy Developers, "NumPy Documentation." [Online]. Available: https://numpy.org/doc/

[17] SciPy Developers, "scipy.optimize.curve_fit." [Online]. Available: https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.curve_fit.html

[18] Plotly Technologies Inc., "Kaleido: Static Image Export for Web-Based Visualization Libraries." [Online]. Available: https://github.com/plotly/Kaleido
