"""Page 2 — Benchmark Report (time vs n, comparisons vs n, log-log SciPy curve fits)."""

from __future__ import annotations

import polars as pl
import streamlit as st

from analysis import (
    SCENARIO_LABELS,
    build_comparisons_vs_n_figure,
    build_loglog_fit_figure,
    build_time_vs_n_figure,
    fit_all_curves,
    summary_to_dataframe,
)
from engine_runner import EngineError, run_bench
from ui_common import (
    cached_bench_raw,
    cached_bench_summary,
    default_data_path,
    default_results_dir,
    resolve_summary_source,
)

st.set_page_config(
    page_title="Benchmark Report — Analisis Algoritma Pengurutan", page_icon="📈", layout="wide"
)
st.title("Benchmark Report — Analisis Efisiensi Empiris vs Teoretis")
st.caption(
    "Visualisasi waktu eksekusi median (+ IQR p25–p75), jumlah perbandingan, skala log-log, "
    "dan curve fitting SciPy (O(n²), O(n log n), O(n))."
)

summary_path, is_sample = resolve_summary_source()

with st.sidebar:
    st.header("Kontrol Benchmark")
    st.markdown("Jalankan ulang benchmark langsung melalui engine C++ (`sortbench bench`):")
    sizes_text = st.text_input("Ukuran Input (--sizes)", value="100,200,400,600,800,1000")
    selected_run_scenarios = st.multiselect(
        "Skenario",
        options=["best", "average", "worst", "incremental"],
        default=["best", "average", "worst"],
    )
    reps = int(st.number_input("Repetisi (--reps)", min_value=3, max_value=101, value=31, step=2))
    seed = int(st.number_input("Seed", min_value=0, max_value=1_000_000, value=42, step=1))
    pmu_mode = st.selectbox("Mode PMU", options=["auto", "off"])

    if st.button("Jalankan Benchmark ke results/", type="primary", width="stretch"):
        try:
            sizes_list = [int(x.strip()) for x in sizes_text.split(",") if x.strip()]
            if not sizes_list or not selected_run_scenarios:
                st.error("Ukuran dan skenario tidak boleh kosong.")
            else:
                with st.spinner("Menjalankan `sortbench bench` (C++ Release)..."):
                    run_bench(
                        data_path=default_data_path(),
                        sizes=sizes_list,
                        scenarios=selected_run_scenarios,
                        out_dir=default_results_dir(),
                        reps=reps,
                        seed=seed,
                        pmu=pmu_mode,
                    )
                st.cache_data.clear()
                st.success("Benchmark selesai dan disimpan ke `results/`.")
                st.rerun()
        except (ValueError, EngineError) as exc:
            st.error(str(exc))

if summary_path is None:
    st.warning(
        "Belum ditemukan `results/bench_summary.json`. Jalankan benchmark dari tombol di sidebar "
        "atau lewat CLI `./build/release/sortbench bench`."
    )
    st.stop()

if is_sample:
    rel_sample = summary_path.relative_to(default_results_dir().parent)
    st.info(
        f"Menampilkan sampel kontrak dari `{rel_sample}`. "
        "Jalankan benchmark penuh ke `results/` untuk melihat kurva lengkap semua ukuran."
    )

summary = cached_bench_summary(str(summary_path), summary_path.stat().st_mtime)
meta = summary["meta"]
df = summary_to_dataframe(summary)

if df.is_empty():
    st.warning("File ringkasan benchmark tidak memiliki baris hasil.")
    st.stop()

m1, m2, m3, m4, m5 = st.columns(5)
m1.metric("CPU", str(meta.get("cpu", "-"))[:26])
m2.metric("Compiler", str(meta.get("compiler", "-")))
m3.metric("Repetisi (R)", f"{meta.get('reps', '-')}")
m4.metric("Seed", f"{meta.get('seed', '-')}")
m5.metric("PMU", "Aktif" if meta.get("pmu") else "Tidak Aktif")
st.caption(f"Build flags: `{meta.get('flags', '-')}` | Sumber: `{summary_path.name}`")

avail_scenarios = df["scenario"].unique(maintain_order=True).to_list()
chosen_scenarios = st.multiselect(
    "Filter Skenario Grafik",
    options=avail_scenarios,
    default=avail_scenarios,
    format_func=lambda s: SCENARIO_LABELS.get(s, s),
)

if chosen_scenarios:
    log_toggle = st.checkbox(
        "Tampilkan sumbu grafik Waktu vs n dalam skala logaritmik", value=False
    )
    st.plotly_chart(
        build_time_vs_n_figure(df, scenarios=chosen_scenarios, log_scale=log_toggle),
        width="stretch",
    )
    st.plotly_chart(
        build_comparisons_vs_n_figure(df, scenarios=chosen_scenarios),
        width="stretch",
    )

st.divider()
st.subheader("Skala Log-Log & Curve Fitting Teoretis (SciPy)")

fit_scenario = st.selectbox(
    "Pilih Skenario untuk Grafik Log-Log + Curve Fit",
    options=avail_scenarios,
    index=avail_scenarios.index("average") if "average" in avail_scenarios else 0,
    format_func=lambda s: SCENARIO_LABELS.get(s, s),
)
st.plotly_chart(build_loglog_fit_figure(df, scenario=fit_scenario), width="stretch")

fit_rows = fit_all_curves(df, metric_col="median_ns")
if fit_rows:
    fit_df = pl.DataFrame(fit_rows)
    st.markdown("#### Ringkasan Koefisien Determinasi ($R^2$) — Model Teoretis vs Alternatif")
    st.dataframe(
        fit_df,
        width="stretch",
        hide_index=True,
        column_config={
            "algorithm": "Algoritma",
            "scenario": "Skenario",
            "expected_model": "Model Teoretis",
            "r2_expected": st.column_config.NumberColumn("R² (Teoretis)", format="%.5f"),
            "formula_expected": "Persamaan Fit (ns)",
            "alt_model": "Model Pembanding",
            "r2_alt": st.column_config.NumberColumn("R² (Pembanding)", format="%.5f"),
        },
    )

st.divider()
with st.expander("Tabel Ringkasan Lengkap (`bench_summary.json`)", expanded=False):
    st.dataframe(df, width="stretch", hide_index=True)

raw_path = summary_path.parent / "bench_raw.csv"
if raw_path.is_file():
    with st.expander("Inspeksi Sampel Mentah per Repetisi (`bench_raw.csv`)", expanded=False):
        raw_df = cached_bench_raw(str(raw_path), raw_path.stat().st_mtime)
        st.caption(f"Total sampel mentah: **{raw_df.height:,} baris**")
        st.dataframe(raw_df.head(200), width="stretch", hide_index=True)
