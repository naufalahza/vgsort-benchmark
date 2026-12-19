"""Page 1 — Interactive Sort Explorer (user story: top-selling video games by Global_Sales)."""

from __future__ import annotations

import polars as pl
import streamlit as st

from engine_runner import EngineError, run_sort
from ui_common import (
    cached_filter_choices,
    default_data_path,
    format_duration_ns,
    format_int,
)

st.set_page_config(
    page_title="Sort Explorer — Analisis Algoritma Pengurutan", page_icon="🔎", layout="wide"
)
st.title("Sort Explorer — Urutkan Game Berdasarkan Global_Sales")
st.caption(
    "Seluruh proses pengurutan descending & pengukuran dijalankan oleh engine C++23 `sortbench` "
    "melalui kontrak `SortStrategy` (tanpa built-in sort Python)."
)

data_path = default_data_path()
if not data_path.is_file():
    st.error(f"Dataset tidak ditemukan di `{data_path}`. Pastikan `data/vgsales.csv` tersedia.")
    st.stop()

genres, publishers = cached_filter_choices(str(data_path))

with st.sidebar:
    st.header("Konfigurasi Sort")
    algo = st.selectbox(
        "Algoritma (`SortStrategy`)",
        options=["merge", "insertion"],
        format_func=lambda x: (
            "Merge Sort (Rekursif)" if x == "merge" else "Insertion Sort (Iteratif)"
        ),
    )
    scenario = st.selectbox(
        "Skenario Input",
        options=["average", "best", "worst", "incremental"],
        format_func=lambda s: {
            "best": "Best (Terurut Desc)",
            "average": "Average (Acak)",
            "worst": "Worst (Terbalik Asc)",
            "incremental": "Incremental (Sisip k Item Baru)",
        }[s],
    )
    n = st.number_input(
        "Jumlah Data (n, 0 = semua hasil filter)", min_value=0, max_value=16598, value=500, step=100
    )
    incremental_k = 5
    if scenario == "incremental":
        incremental_k = int(
            st.number_input("Jumlah Item Baru (k)", min_value=1, max_value=500, value=5, step=1)
        )

    genre_choice = st.selectbox("Filter Genre", options=["(Semua)", *genres])
    publisher_choice = st.selectbox("Filter Publisher", options=["(Semua)", *publishers])
    seed = int(st.number_input("Seed RNG", min_value=0, max_value=1_000_000, value=42, step=1))
    top_n = int(
        st.slider("Jumlah Top Game Ditampilkan", min_value=5, max_value=200, value=50, step=5)
    )
    pmu_mode = st.selectbox("Mode PMU Linux", options=["auto", "off"])

    run_clicked = st.button("Jalankan Sort", type="primary", width="stretch")
    compare_clicked = st.button("Bandingkan Insertion vs Merge", width="stretch")

genre_filter = None if genre_choice == "(Semua)" else genre_choice
publisher_filter = None if publisher_choice == "(Semua)" else publisher_choice

if "sort_result" not in st.session_state or run_clicked:
    try:
        with st.spinner(f"Menjalankan `sortbench sort --algo {algo}`..."):
            st.session_state["sort_result"] = run_sort(
                data_path=data_path,
                algo=algo,
                n=int(n),
                scenario=scenario,
                genre=genre_filter,
                publisher=publisher_filter,
                seed=seed,
                top=top_n,
                incremental_k=incremental_k,
                pmu=pmu_mode,
            )
            st.session_state.pop("compare_results", None)
    except EngineError as exc:
        st.error(str(exc))
        st.stop()

if compare_clicked:
    try:
        with st.spinner("Menjalankan perbandingan Insertion Sort vs Merge Sort di C++..."):
            res_ins = run_sort(
                data_path=data_path,
                algo="insertion",
                n=int(n),
                scenario=scenario,
                genre=genre_filter,
                publisher=publisher_filter,
                seed=seed,
                top=top_n,
                incremental_k=incremental_k,
                pmu=pmu_mode,
            )
            res_mrg = run_sort(
                data_path=data_path,
                algo="merge",
                n=int(n),
                scenario=scenario,
                genre=genre_filter,
                publisher=publisher_filter,
                seed=seed,
                top=top_n,
                incremental_k=incremental_k,
                pmu=pmu_mode,
            )
            st.session_state["compare_results"] = (res_ins, res_mrg)
            st.session_state["sort_result"] = res_mrg if algo == "merge" else res_ins
    except EngineError as exc:
        st.error(str(exc))
        st.stop()

if "compare_results" in st.session_state:
    res_ins, res_mrg = st.session_state["compare_results"]
    st.subheader("Perbandingan Langsung — Insertion Sort vs Merge Sort")
    m_ins = res_ins["metrics"]
    m_mrg = res_mrg["metrics"]
    speedup = m_ins["elapsed_ns"] / max(m_mrg["elapsed_ns"], 1)
    winner = "Merge Sort" if speedup > 1.0 else "Insertion Sort"
    factor = speedup if speedup >= 1.0 else (1.0 / max(speedup, 1e-9))

    cmp_df = pl.DataFrame(
        [
            {
                "Algoritma": "Insertion Sort (iterative)",
                "Waktu": format_duration_ns(m_ins["elapsed_ns"]),
                "Elapsed (ns)": m_ins["elapsed_ns"],
                "Comparisons": m_ins["comparisons"],
                "Moves": m_ins["moves"],
                "Allocations": m_ins["allocations"],
                "Max Depth": m_ins["max_depth"],
                "Tervalidasi": res_ins["meta"]["validated_sorted"],
            },
            {
                "Algoritma": "Merge Sort (recursive)",
                "Waktu": format_duration_ns(m_mrg["elapsed_ns"]),
                "Elapsed (ns)": m_mrg["elapsed_ns"],
                "Comparisons": m_mrg["comparisons"],
                "Moves": m_mrg["moves"],
                "Allocations": m_mrg["allocations"],
                "Max Depth": m_mrg["max_depth"],
                "Tervalidasi": res_mrg["meta"]["validated_sorted"],
            },
        ]
    )
    st.dataframe(cmp_df, width="stretch", hide_index=True)
    st.success(
        f"**{winner}** lebih cepat **{factor:.2f}×** pada konfigurasi ini "
        f"(`n={res_ins['meta']['n']}`, skenario `{res_ins['meta']['scenario']}`)."
    )
    st.divider()

res = st.session_state.get("sort_result")
if not res:
    st.stop()

meta = res["meta"]
metrics = res["metrics"]

st.subheader(
    f"Hasil Sort — `{meta['algorithm']}` ({meta['kind']}) | "
    f"Skenario: `{meta['scenario']}` | n = {meta['n']:,}"
)

c1, c2, c3, c4, c5, c6 = st.columns(6)
c1.metric(
    "Waktu Eksekusi", format_duration_ns(metrics["elapsed_ns"]), f"{metrics['elapsed_ns']:,} ns"
)
c2.metric("Comparisons", format_int(metrics["comparisons"]))
c3.metric("Moves", format_int(metrics["moves"]))
c4.metric("Allocations", format_int(metrics["allocations"]))
c5.metric("Max Depth", format_int(metrics["max_depth"]))
c6.metric("Validasi Desc", "✓ Valid" if meta["validated_sorted"] else "✗ Gagal")

pmu = metrics.get("pmu")
if pmu:
    p1, p2, p3, p4, p5 = st.columns(5)
    p1.metric("CPU Cycles", format_int(pmu["cycles"]))
    p2.metric("Instructions", format_int(pmu["instructions"]))
    p3.metric("IPC", f"{pmu['ipc']:.3f}")
    p4.metric("LLC Misses", format_int(pmu["llc_misses"]))
    p5.metric("Branch Misses", format_int(pmu["branch_misses"]))

top_games = res.get("top_games", [])
if top_games:
    # Displayed verbatim in the descending order returned by C++ `sortbench`.
    games_df = pl.DataFrame(top_games)
    st.markdown(f"### Top {len(top_games)} Game Terlaris (`Global_Sales`, juta kopi)")
    st.dataframe(
        games_df,
        width="stretch",
        hide_index=True,
        column_config={
            "rank": st.column_config.NumberColumn("Rank", format="%d"),
            "name": "Name",
            "platform": "Platform",
            "year": st.column_config.NumberColumn("Year", format="%d"),
            "genre": "Genre",
            "publisher": "Publisher",
            "global_sales": st.column_config.NumberColumn("Global_Sales (M)", format="%.2f"),
        },
    )
else:
    st.warning("Tidak ada game yang dikembalikan untuk filter tersebut.")
