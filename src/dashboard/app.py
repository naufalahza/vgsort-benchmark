"""Main entry point for the Streamlit Dashboard."""

from __future__ import annotations

import streamlit as st

from ui_common import (
    cached_engine_info,
    default_data_path,
    default_results_dir,
    resolve_summary_source,
)

st.set_page_config(
    page_title="Analisis Algoritma Pengurutan Insertion dan Merge pada Penjualan Global Video Game",
    page_icon="🎮",
    layout="wide",
)

st.title("Analisis Algoritma Pengurutan Insertion dan Merge pada Penjualan Global *Video Game*")
st.caption(
    "Engine C++23 (Insertion Sort Iteratif vs Merge Sort Rekursif via Strategy Pattern) "
    "+ Dasbor Analisis Statistik & Profil Hardware PMU Linux"
)

info, err = cached_engine_info()
data_path = default_data_path()
summary_path, is_sample = resolve_summary_source()

col1, col2, col3, col4 = st.columns(4)
with col1:
    st.metric("Engine C++23", "Siap" if info else "Belum Dibangun")
with col2:
    pmu_label = "Aktif" if (info and info.get("pmu_available")) else "Fallback (Off)"
    st.metric("Hardware PMU Linux", pmu_label)
with col3:
    st.metric("Dataset vgsales.csv", "Tersedia" if data_path.is_file() else "Tidak Ditemukan")
with col4:
    if summary_path is None:
        bench_status = "Belum Ada"
    elif is_sample:
        bench_status = "Sampel Kontrak"
    else:
        bench_status = "Siap (results/)"
    st.metric("Data Benchmark", bench_status)

if err:
    st.error(err)
elif info:
    with st.expander("Detail Lingkungan Engine (`sortbench info`)", expanded=True):
        c_a, c_b = st.columns(2)
        with c_a:
            st.markdown(f"- **Binary**: `{info.get('binary_path', '-')}`")
            st.markdown(f"- **CPU**: `{info.get('cpu', '-')}`")
            st.markdown(f"- **Compiler**: `{info.get('compiler', '-')}`")
            st.markdown(f"- **Flags**: `{info.get('flags', '-')}`")
        with c_b:
            st.markdown(
                f"- **PMU**: `{info.get('pmu_available')}` (`{info.get('pmu_reason', '-')}`)"
            )
            algos = ", ".join(f"`{a['name']}` ({a['kind']})" for a in info.get("algorithms", []))
            st.markdown(f"- **Algoritma Terdaftar (`StrategyRegistry`)**: {algos}")

st.divider()
st.subheader("Navigasi Halaman Dasbor")
st.markdown(
    """
Gunakan menu di sidebar kiri untuk menjelajahi 4 modul utama:

1. **Sort Explorer** — Urutkan dataset `vgsales.csv` berdasarkan `Global_Sales` (descending, stabil)
   melalui binary C++ `sortbench`, pilih strategi (`insertion` / `merge`), skenario, dan filter
   `Genre` / `Publisher`, serta bandingkan waktu eksekusi dan jumlah perbandingan secara langsung.
2. **Benchmark Report** — Grafik waktu eksekusi median (+ pita IQR `p25–p75`) vs `n`, jumlah
   perbandingan vs `n`, skala log-log + *curve fitting* SciPy ($a n^2$ vs $a n \\log_2 n$ vs $a n$)
   beserta nilai $R^2$.
3. **Hardware Profile** — Profil low-level PMU Linux (`IPC`, `LLC/Cache Misses`, `Branch Misses`,
   `Cycles`, `Instructions`) dengan degradasi anggun bila PMU tidak tersedia.
4. **ADR Insight** — Identifikasi empiris *crossover point* $n^*$, skenario update inkremental, dan
   rekomendasi keputusan arsitektur kapan Insertion Sort lebih unggul dibanding Merge Sort.
"""
)

if is_sample:
    st.info(
        f"Folder `{default_results_dir().name}/bench_summary.json` belum berisi eksperimen penuh. "
        "Halaman laporan sementara dapat meninjau sampel kontrak atau menjalankan benchmark dari "
        "halaman **Benchmark Report**."
    )
