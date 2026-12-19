"""Page 3 — Linux PMU Hardware Profile (IPC, LLC misses, branch misses) with graceful fallback."""

from __future__ import annotations

import polars as pl
import streamlit as st

from analysis import (
    SCENARIO_LABELS,
    build_hardware_profile_figure,
    has_pmu_data,
    summary_to_dataframe,
)
from ui_common import (
    cached_bench_summary,
    cached_engine_info,
    format_int,
    resolve_summary_source,
)

st.set_page_config(
    page_title="Hardware Profile — Analisis Algoritma Pengurutan", page_icon="🔬", layout="wide"
)
st.title("Hardware Profile — Counter PMU Linux (`perf_event_open`)")
st.caption(
    "Analisis mikroarsitektur CPU: Instructions Per Cycle (IPC), LLC/Cache Misses, "
    "Branch Misses, Cycles, dan Instructions untuk Insertion Sort vs Merge Sort."
)

summary_path, is_sample = resolve_summary_source()
if summary_path is None:
    st.info(
        "Belum ada hasil benchmark (`results/bench_summary.json`). Jalankan benchmark terlebih "
        "dahulu di halaman **Benchmark Report** atau melalui CLI `./build/release/sortbench bench`."
    )
    st.stop()

summary = cached_bench_summary(str(summary_path), summary_path.stat().st_mtime)
meta = summary["meta"]

if not has_pmu_data(summary):
    reason = meta.get("pmu_reason", "PMU dinonaktifkan atau tidak didukung lingkungan eksekusi")
    st.info(
        "**Hardware PMU tidak tersedia pada hasil benchmark saat ini (Graceful Degradation).**\n\n"
        f"- Alasan tercatat: `{reason}`\n"
        "- Engine tetap berjalan normal menggunakan `std::chrono::steady_clock` + `OpCounter`.\n"
        "- Tidak perlu mengubah `/proc/sys/kernel/perf_event_paranoid` atau menjalankan `sudo` "
        "untuk menggunakan aplikasi ini; bila Anda berada di host Linux dengan PMU aktif, jalankan "
        "`./build/release/sortbench bench --pmu auto --out results/` untuk merekam profil hardware."
    )
    info, _ = cached_engine_info()
    if info:
        st.caption(
            f"Status PMU mesin lokal saat ini: `pmu_available={info.get('pmu_available')}` "
            f"(`{info.get('pmu_reason')}`)"
        )
    st.stop()

if is_sample:
    st.info(
        "Menampilkan profil PMU dari sampel kontrak (`docs/contract-samples/bench_summary.json`). "
        "Jalankan benchmark penuh ke `results/` untuk grafik multi-skala."
    )

df = summary_to_dataframe(summary)
pmu_df = df.filter(pl.col("ipc").is_not_null())
avail_scenarios = pmu_df["scenario"].unique(maintain_order=True).to_list()

scenario = st.selectbox(
    "Pilih Skenario",
    options=avail_scenarios,
    index=avail_scenarios.index("average") if "average" in avail_scenarios else 0,
    format_func=lambda s: SCENARIO_LABELS.get(s, s),
)

st.plotly_chart(build_hardware_profile_figure(pmu_df, scenario=scenario), width="stretch")

# Highlight KPI cards at largest measured n for selected scenario.
sub = pmu_df.filter(pl.col("scenario") == scenario)
max_n = int(sub["n"].max()) if not sub.is_empty() else 0
if max_n > 0:
    st.subheader(
        f"Snapshot Hardware Counter pada n = {max_n:,} ({SCENARIO_LABELS.get(scenario, scenario)})"
    )
    cols = st.columns(2)
    for col, algo in zip(cols, ("insertion", "merge"), strict=True):
        row = sub.filter((pl.col("algorithm") == algo) & (pl.col("n") == max_n))
        with col:
            st.markdown(f"#### {algo.title()} Sort")
            if row.is_empty():
                st.caption("Tidak ada data.")
            else:
                rec = row.to_dicts()[0]
                k1, k2, k3 = st.columns(3)
                k1.metric("IPC", f"{rec['ipc']:.3f}")
                k2.metric("LLC Misses", format_int(rec["llc_misses"]))
                k3.metric("Branch Misses", format_int(rec["branch_misses"]))
                st.caption(
                    f"Cycles: `{format_int(rec['cycles'])}` | "
                    f"Instructions: `{format_int(rec['instructions'])}`"
                )

st.divider()
st.markdown(
    """
### Interpretasi Mikroarsitektur
- **Insertion Sort (Iteratif, In-Place)**: Akses memori berurutan (*high spatial locality*) tanpa
  alokasi buffer tambahan (`allocations = 0`), sehingga sering memiliki *cache miss* sangat rendah
  pada data kecil atau hampir terurut (*best/incremental*). Namun pada data acak/terbalik besar,
  jumlah instruksi dan *branch misprediction* melonjak kuadratik.
- **Merge Sort (Rekursif, Buffer O(n))**: Memerlukan satu buffer tambahan (`allocations = 1`) dan
  aliran merge dua-arah, sehingga pada $n$ kecil memiliki overhead instruksi & cache footprint lebih
  besar. Namun pada $n$ besar, pertumbuhan instruksi $O(n \\log n)$ dan pola akses sekuensial saat
  merge menghasilkan total siklus jauh lebih kecil.
"""
)

with st.expander("Tabel Metrik Hardware Lengkap", expanded=False):
    st.dataframe(
        pmu_df.select(
            [
                "algorithm",
                "scenario",
                "n",
                "median_us",
                "cycles",
                "instructions",
                "ipc",
                "llc_misses",
                "branch_misses",
            ]
        ),
        width="stretch",
        hide_index=True,
    )
