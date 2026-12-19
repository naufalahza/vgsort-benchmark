"""Page 4 — Mini ADR Insight (crossover point, incremental updates, architectural decision)."""

from __future__ import annotations

import polars as pl
import streamlit as st

from analysis import (
    SCENARIO_LABELS,
    build_crossover_figure,
    find_crossover_point,
    summary_to_dataframe,
)
from ui_common import cached_bench_summary, resolve_summary_source

st.set_page_config(
    page_title="ADR Insight — Analisis Algoritma Pengurutan", page_icon="🧭", layout="wide"
)
st.title("ADR Insight — Kapan Insertion Sort Lebih Menguntungkan dari Merge Sort?")
st.caption(
    "Bukti empiris *crossover point* n*, performa skenario update inkremental, dan panduan "
    "keputusan arsitektur (bahan pendukung `docs/ADR-001-insertion-vs-merge.md`)."
)

summary_path, is_sample = resolve_summary_source()
if summary_path is None:
    st.warning(
        "Belum ada data benchmark di `results/bench_summary.json`. Jalankan benchmark terlebih "
        "dahulu di halaman **Benchmark Report** atau lewat CLI."
    )
    st.stop()

if is_sample:
    st.info(
        "Analisis sementara menggunakan sampel kontrak "
        "(`docs/contract-samples/bench_summary.json`). Jalankan eksperimen penuh (Tahap 6) "
        "dengan ukuran ekstra & skenario `incremental` untuk bukti ADR final."
    )

summary = cached_bench_summary(str(summary_path), summary_path.stat().st_mtime)
df = summary_to_dataframe(summary)
if df.is_empty():
    st.warning("Data benchmark kosong.")
    st.stop()

avail_scenarios = df["scenario"].unique(maintain_order=True).to_list()

st.subheader("1. Deteksi Crossover Point (n*) per Skenario")
cols = st.columns(len(avail_scenarios))
crossover_rows: list[dict[str, object]] = []
for col, scenario in zip(cols, avail_scenarios, strict=True):
    cx = find_crossover_point(df, scenario=scenario, metric_col="median_ns")
    crossover_rows.append(
        {
            "Skenario": SCENARIO_LABELS.get(scenario, scenario),
            "Crossover n*": (
                f"{cx.crossover_n:.1f}" if cx.crossover_n is not None else "Tidak terpotong"
            ),
            "Metode": cx.method,
            "Kesimpulan": cx.note,
        }
    )
    with col:
        if cx.crossover_n is not None and cx.method == "empirical_interpolation":
            val = f"n ≈ {cx.crossover_n:.0f}"
        elif cx.insertion_faster_below:
            val = "Insertion"
        else:
            val = f"n < {int(cx.crossover_n or 0)}"
        st.metric(SCENARIO_LABELS.get(scenario, scenario), val)
        st.caption(cx.note)

st.plotly_chart(build_crossover_figure(df, scenarios=avail_scenarios), width="stretch")

st.dataframe(pl.DataFrame(crossover_rows), width="stretch", hide_index=True)

st.divider()
st.subheader("2. Matriks Keputusan Arsitektur (Mini ADR)")

adr_matrix = pl.DataFrame(
    [
        {
            "Kondisi Beban Kerja": "Ukuran data sangat kecil (n < n*)",
            "Algoritma Disarankan": "Insertion Sort (iteratif)",
            "Alasan Empiris & Teoretis": (
                "Konstanta rendah, in-place O(1), 0 alokasi heap, dan lokalitas cache tinggi "
                "mengalahkan overhead rekursi & buffer Merge Sort."
            ),
        },
        {
            "Kondisi Beban Kerja": "Hampir terurut / Update inkremental (sisip k item baru)",
            "Algoritma Disarankan": "Insertion Sort (iteratif)",
            "Alasan Empiris & Teoretis": (
                "Adaptif: kompleksitas turun ke O(n + k·n) dengan perbandingan & pergeseran "
                "jauh lebih kecil dibanding Merge Sort yang selalu O(n log n)."
            ),
        },
        {
            "Kondisi Beban Kerja": "Dataset acak/terbalik sedang–besar (n >= n*, 16.598 game)",
            "Algoritma Disarankan": "Merge Sort (rekursif)",
            "Alasan Empiris & Teoretis": (
                "Jaminan stabil O(n log n) di semua kasus tanpa degradasi kuadratik O(n²)."
            ),
        },
        {
            "Kondisi Beban Kerja": "Sistem produksi nyata (Hybrid / Timsort-style)",
            "Algoritma Disarankan": "Merge Sort + cutoff Insertion Sort",
            "Alasan Empiris & Teoretis": (
                "Merge Sort di level atas dan beralih ke Insertion Sort untuk subarray kecil "
                "(<= 32–64 elemen) atau append inkremental sedikit item."
            ),
        },
    ]
)
st.dataframe(adr_matrix, width="stretch", hide_index=True)

with st.expander("Tabel Rasio Waktu (t_Insertion / t_Merge) per Titik (n)", expanded=False):
    ins = df.filter(pl.col("algorithm") == "insertion").select(
        [
            "scenario",
            "n",
            pl.col("median_us").alias("insertion_us"),
            pl.col("comparisons").alias("ins_comp"),
        ]
    )
    mrg = df.filter(pl.col("algorithm") == "merge").select(
        [
            "scenario",
            "n",
            pl.col("median_us").alias("merge_us"),
            pl.col("comparisons").alias("mrg_comp"),
        ]
    )
    joined = ins.join(mrg, on=["scenario", "n"], how="inner").with_columns(
        (pl.col("insertion_us") / pl.col("merge_us")).alias("ratio_ins_over_merge"),
        pl.when(pl.col("insertion_us") < pl.col("merge_us"))
        .then(pl.lit("Insertion"))
        .otherwise(pl.lit("Merge"))
        .alias("lebih_cepat"),
    )
    st.dataframe(joined, width="stretch", hide_index=True)
