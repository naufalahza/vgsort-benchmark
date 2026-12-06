"""Statistical analysis, SciPy curve fitting, crossover detection, and Plotly charts."""

from __future__ import annotations

import json
import math
import warnings
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import numpy as np
import plotly.graph_objects as go
import polars as pl
from plotly.subplots import make_subplots
from scipy.optimize import OptimizeWarning, curve_fit

ALGO_COLORS: dict[str, str] = {
    "insertion": "#E45756",
    "merge": "#4C78A8",
}

ALGO_FILL_COLORS: dict[str, str] = {
    "insertion": "rgba(228, 87, 86, 0.18)",
    "merge": "rgba(76, 120, 168, 0.18)",
}

SCENARIO_LABELS: dict[str, str] = {
    "best": "Best (Nearly Sorted / Desc)",
    "average": "Average (Random)",
    "worst": "Worst (Reversed / Asc)",
    "incremental": "Incremental (Append k New)",
}

SCENARIO_COLORS: dict[str, str] = {
    "best": "#54A24B",
    "average": "#4C78A8",
    "worst": "#E45756",
    "incremental": "#F58518",
}


@dataclass(frozen=True)
class CurveFitResult:
    """Result of fitting a theoretical complexity curve to empirical measurements."""

    model_name: str
    formula: str
    params: tuple[float, ...]
    r_squared: float
    n_grid: np.ndarray
    y_grid: np.ndarray


@dataclass(frozen=True)
class CrossoverResult:
    """Empirical or fitted crossover point n* where Insertion Sort meets Merge Sort."""

    scenario: str
    crossover_n: float | None
    method: str
    insertion_faster_below: bool
    note: str


def load_bench_summary(path: Path) -> dict[str, Any]:
    """Load and validate a `bench_summary.json` contract file."""
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or "meta" not in data or "results" not in data:
        raise ValueError(f"Format `bench_summary.json` tidak valid pada {path}")
    return data


def load_bench_raw(path: Path) -> pl.DataFrame:
    """Load `bench_raw.csv` into a Polars DataFrame."""
    return pl.read_csv(path)


def has_pmu_data(summary: dict[str, Any]) -> bool:
    """Return True if the benchmark run captured non-null hardware PMU counters."""
    if not summary.get("meta", {}).get("pmu", False):
        return False
    return any(item.get("pmu") is not None for item in summary.get("results", []))


def summary_to_dataframe(summary: dict[str, Any]) -> pl.DataFrame:
    """Flatten `bench_summary.json` results into a tidy Polars DataFrame."""
    rows: list[dict[str, Any]] = []
    for item in summary.get("results", []):
        time_ns = item.get("time_ns", {})
        median_ns = float(time_ns.get("median", 0.0))
        p25_ns = float(time_ns.get("p25", 0.0))
        p75_ns = float(time_ns.get("p75", 0.0))
        pmu = item.get("pmu") or {}
        rows.append(
            {
                "algorithm": str(item["algorithm"]),
                "kind": str(item["kind"]),
                "scenario": str(item["scenario"]),
                "n": int(item["n"]),
                "median_ns": median_ns,
                "p25_ns": p25_ns,
                "p75_ns": p75_ns,
                "iqr_ns": p75_ns - p25_ns,
                "median_us": median_ns / 1_000.0,
                "p25_us": p25_ns / 1_000.0,
                "p75_us": p75_ns / 1_000.0,
                "median_ms": median_ns / 1_000_000.0,
                "comparisons": int(item.get("comparisons", 0)),
                "moves": int(item.get("moves", 0)),
                "allocations": int(item.get("allocations", 0)),
                "max_depth": int(item.get("max_depth", 0)),
                "cycles": int(pmu["cycles"]) if "cycles" in pmu else None,
                "instructions": int(pmu["instructions"]) if "instructions" in pmu else None,
                "ipc": float(pmu["ipc"]) if "ipc" in pmu else None,
                "llc_misses": int(pmu["llc_misses"]) if "llc_misses" in pmu else None,
                "branch_misses": int(pmu["branch_misses"]) if "branch_misses" in pmu else None,
            }
        )
    if not rows:
        return pl.DataFrame()
    return pl.DataFrame(rows)


def _model_linear(n: np.ndarray, a: float, b: float) -> np.ndarray:
    return a * n + b


def _model_nlogn(n: np.ndarray, a: float, b: float) -> np.ndarray:
    return a * n * np.log2(np.maximum(n, 2.0)) + b


def _model_quadratic(n: np.ndarray, a: float, b: float, c: float) -> np.ndarray:
    return a * (n**2) + b * n + c


def _model_quadratic_simple(n: np.ndarray, a: float, c: float) -> np.ndarray:
    return a * (n**2) + c


def _model_linear_origin(n: np.ndarray, a: float) -> np.ndarray:
    return a * n


def _model_nlogn_origin(n: np.ndarray, a: float) -> np.ndarray:
    return a * n * np.log2(np.maximum(n, 2.0))


def _model_quadratic_origin(n: np.ndarray, a: float) -> np.ndarray:
    return a * (n**2)


def compute_r_squared(y_true: np.ndarray, y_pred: np.ndarray) -> float:
    """Compute coefficient of determination R^2."""
    ss_res = float(np.sum((y_true - y_pred) ** 2))
    ss_tot = float(np.sum((y_true - np.mean(y_true)) ** 2))
    if ss_tot <= 0.0:
        return 1.0 if ss_res <= 1e-12 else 0.0
    return 1.0 - (ss_res / ss_tot)


def fit_complexity_model(
    n_values: np.ndarray,
    y_values: np.ndarray,
    model: str,
    zero_intercept: bool = False,
) -> CurveFitResult:
    """Fit a theoretical complexity model (`linear`, `nlogn`, `quadratic`) using SciPy."""
    n_arr = np.asarray(n_values, dtype=np.float64)
    y_arr = np.asarray(y_values, dtype=np.float64)
    if n_arr.size < 2:
        raise ValueError("Curve fitting membutuhkan minimal 2 titik data.")

    n_min = float(np.min(n_arr))
    n_max = float(np.max(n_arr))
    if n_min > 0.0 and n_max > n_min:
        n_grid = np.geomspace(n_min, n_max, 160)
    else:
        n_grid = np.linspace(n_min, n_max, 160)

    with warnings.catch_warnings():
        warnings.simplefilter("ignore", OptimizeWarning)
        if model == "linear":
            if zero_intercept:
                popt, _ = curve_fit(_model_linear_origin, n_arr, y_arr, maxfev=10_000)
                y_pred = _model_linear_origin(n_arr, *popt)
                y_grid = _model_linear_origin(n_grid, *popt)
                formula = f"{popt[0]:.3e}·n"
            else:
                popt, _ = curve_fit(_model_linear, n_arr, y_arr, maxfev=10_000)
                y_pred = _model_linear(n_arr, *popt)
                y_grid = _model_linear(n_grid, *popt)
                formula = f"{popt[0]:.3e}·n + {popt[1]:.3e}"
        elif model == "nlogn":
            if zero_intercept:
                popt, _ = curve_fit(_model_nlogn_origin, n_arr, y_arr, maxfev=10_000)
                y_pred = _model_nlogn_origin(n_arr, *popt)
                y_grid = _model_nlogn_origin(n_grid, *popt)
                formula = f"{popt[0]:.3e}·n·log₂(n)"
            else:
                popt, _ = curve_fit(_model_nlogn, n_arr, y_arr, maxfev=10_000)
                y_pred = _model_nlogn(n_arr, *popt)
                y_grid = _model_nlogn(n_grid, *popt)
                formula = f"{popt[0]:.3e}·n·log₂(n) + {popt[1]:.3e}"
        elif model == "quadratic":
            if zero_intercept:
                popt, _ = curve_fit(_model_quadratic_origin, n_arr, y_arr, maxfev=10_000)
                y_pred = _model_quadratic_origin(n_arr, *popt)
                y_grid = _model_quadratic_origin(n_grid, *popt)
                formula = f"{popt[0]:.3e}·n²"
            elif n_arr.size >= 3:
                popt, _ = curve_fit(_model_quadratic, n_arr, y_arr, maxfev=10_000)
                y_pred = _model_quadratic(n_arr, *popt)
                y_grid = _model_quadratic(n_grid, *popt)
                formula = f"{popt[0]:.3e}·n² + {popt[1]:.3e}·n + {popt[2]:.3e}"
            else:
                popt, _ = curve_fit(_model_quadratic_simple, n_arr, y_arr, maxfev=10_000)
                y_pred = _model_quadratic_simple(n_arr, *popt)
                y_grid = _model_quadratic_simple(n_grid, *popt)
                formula = f"{popt[0]:.3e}·n² + {popt[1]:.3e}"
        else:
            raise ValueError(f"Model kompleksitas tidak dikenal: {model}")

    r2 = compute_r_squared(y_arr, y_pred)
    return CurveFitResult(
        model_name=model,
        formula=formula,
        params=tuple(float(p) for p in popt),
        r_squared=r2,
        n_grid=n_grid,
        y_grid=y_grid,
    )


def expected_model_for(algorithm: str, scenario: str) -> str:
    """Return the primary theoretical complexity model for an (algorithm, scenario) pair."""
    if algorithm == "insertion":
        if scenario in ("best", "incremental"):
            return "linear"
        return "quadratic"
    return "nlogn"


def fit_all_curves(df: pl.DataFrame, metric_col: str = "median_ns") -> list[dict[str, Any]]:
    """Run theoretical curve fits across all (algorithm, scenario) groups in `df`."""
    if df.is_empty():
        return []

    rows: list[dict[str, Any]] = []
    algos = df["algorithm"].unique(maintain_order=True).to_list()
    scenarios = df["scenario"].unique(maintain_order=True).to_list()

    for scenario in scenarios:
        for algo in algos:
            sub = df.filter((pl.col("algorithm") == algo) & (pl.col("scenario") == scenario))
            if sub.height < 2:
                continue
            n_vals = sub["n"].to_numpy()
            y_vals = sub[metric_col].to_numpy()
            primary = expected_model_for(algo, scenario)
            primary_fit = fit_complexity_model(n_vals, y_vals, primary)

            alt_model = "nlogn" if primary != "nlogn" else "quadratic"
            alt_fit = fit_complexity_model(n_vals, y_vals, alt_model)

            rows.append(
                {
                    "algorithm": algo,
                    "scenario": scenario,
                    "expected_model": primary,
                    "r2_expected": primary_fit.r_squared,
                    "formula_expected": primary_fit.formula,
                    "alt_model": alt_model,
                    "r2_alt": alt_fit.r_squared,
                }
            )
    return rows


def find_crossover_point(
    df: pl.DataFrame,
    scenario: str,
    metric_col: str = "median_ns",
) -> CrossoverResult:
    """Detect crossover point n* where Insertion Sort becomes slower than Merge Sort."""
    if df.is_empty():
        return CrossoverResult(scenario, None, "no_data", False, "Data benchmark kosong.")

    ins = df.filter((pl.col("algorithm") == "insertion") & (pl.col("scenario") == scenario))
    mrg = df.filter((pl.col("algorithm") == "merge") & (pl.col("scenario") == scenario))
    joined = ins.select(["n", pl.col(metric_col).alias("y_ins")]).join(
        mrg.select(["n", pl.col(metric_col).alias("y_mrg")]),
        on="n",
        how="inner",
    )
    if joined.is_empty():
        return CrossoverResult(
            scenario,
            None,
            "insufficient_data",
            False,
            f"Tidak ada titik `n` bersama untuk skenario '{scenario}'.",
        )

    n_arr = joined["n"].to_numpy().astype(np.float64)
    y_ins = joined["y_ins"].to_numpy().astype(np.float64)
    y_mrg = joined["y_mrg"].to_numpy().astype(np.float64)

    # Order strictly by n using NumPy argsort on benchmark metadata sizes (not Game records).
    order = np.argsort(n_arr)
    n_arr = n_arr[order]
    y_ins = y_ins[order]
    y_mrg = y_mrg[order]
    diff = y_ins - y_mrg

    for i in range(len(n_arr) - 1):
        if diff[i] <= 0.0 < diff[i + 1]:
            denom = diff[i + 1] - diff[i]
            n_star = float(n_arr[i] + (-diff[i] / denom) * (n_arr[i + 1] - n_arr[i]))
            return CrossoverResult(
                scenario=scenario,
                crossover_n=n_star,
                method="empirical_interpolation",
                insertion_faster_below=True,
                note=(
                    f"Insertion Sort lebih cepat hingga n ≈ {n_star:.1f}; "
                    f"di atas titik ini Merge Sort lebih unggul."
                ),
            )

    if bool(np.all(diff <= 0.0)):
        return CrossoverResult(
            scenario=scenario,
            crossover_n=None,
            method="insertion_always_faster",
            insertion_faster_below=True,
            note=(
                f"Insertion Sort lebih cepat di seluruh rentang terukur "
                f"(n = {int(n_arr[0])}..{int(n_arr[-1])})."
            ),
        )

    return CrossoverResult(
        scenario=scenario,
        crossover_n=float(n_arr[0]),
        method="merge_faster_in_measured_range",
        insertion_faster_below=False,
        note=(
            f"Merge Sort sudah lebih cepat sejak ukuran terkecil terukur "
            f"(n = {int(n_arr[0])}); crossover terjadi di n < {int(n_arr[0])}."
        ),
    )


def build_time_vs_n_figure(
    df: pl.DataFrame,
    scenarios: list[str] | None = None,
    log_scale: bool = False,
) -> go.Figure:
    """Create median execution time (+ IQR band) vs n subplot chart across scenarios."""
    avail = df["scenario"].unique(maintain_order=True).to_list() if not df.is_empty() else []
    selected = [s for s in (scenarios or avail) if s in avail]
    if not selected:
        return go.Figure()

    fig = make_subplots(
        rows=1,
        cols=len(selected),
        subplot_titles=[SCENARIO_LABELS.get(s, s) for s in selected],
        shared_yaxes=False,
    )

    for col_idx, scenario in enumerate(selected, start=1):
        for algo in ("insertion", "merge"):
            sub = df.filter((pl.col("algorithm") == algo) & (pl.col("scenario") == scenario))
            if sub.is_empty():
                continue
            n_vals = sub["n"].to_list()
            med_us = sub["median_us"].to_list()
            p25_us = sub["p25_us"].to_list()
            p75_us = sub["p75_us"].to_list()
            color = ALGO_COLORS.get(algo, "#333333")
            fill = ALGO_FILL_COLORS.get(algo, "rgba(100,100,100,0.15)")

            # Shaded IQR band (p25..p75).
            fig.add_trace(
                go.Scatter(
                    x=n_vals + list(reversed(n_vals)),
                    y=p75_us + list(reversed(p25_us)),
                    fill="toself",
                    fillcolor=fill,
                    line={"color": "rgba(255,255,255,0)"},
                    hoverinfo="skip",
                    showlegend=False,
                    name=f"{algo} IQR",
                ),
                row=1,
                col=col_idx,
            )
            fig.add_trace(
                go.Scatter(
                    x=n_vals,
                    y=med_us,
                    mode="lines+markers",
                    name=f"{algo.title()} Sort",
                    legendgroup=algo,
                    showlegend=(col_idx == 1),
                    line={"color": color, "width": 2.5},
                    marker={"size": 7},
                ),
                row=1,
                col=col_idx,
            )

        fig.update_xaxes(
            title_text="Ukuran Input (n)",
            type="log" if log_scale else "linear",
            row=1,
            col=col_idx,
        )
        fig.update_yaxes(
            title_text="Waktu Median (µs)" if col_idx == 1 else "",
            type="log" if log_scale else "linear",
            row=1,
            col=col_idx,
        )

    fig.update_layout(
        title="Waktu Eksekusi Median (+ Pita IQR p25–p75) vs Ukuran Input (n)",
        template="plotly_white",
        legend={"orientation": "h", "yanchor": "bottom", "y": 1.06, "xanchor": "right", "x": 1},
        margin={"l": 60, "r": 25, "t": 90, "b": 55},
        height=460,
    )
    return fig


def build_comparisons_vs_n_figure(
    df: pl.DataFrame,
    scenarios: list[str] | None = None,
) -> go.Figure:
    """Create key comparisons vs n subplot chart across scenarios."""
    avail = df["scenario"].unique(maintain_order=True).to_list() if not df.is_empty() else []
    selected = [s for s in (scenarios or avail) if s in avail]
    if not selected:
        return go.Figure()

    fig = make_subplots(
        rows=1,
        cols=len(selected),
        subplot_titles=[SCENARIO_LABELS.get(s, s) for s in selected],
        shared_yaxes=False,
    )

    for col_idx, scenario in enumerate(selected, start=1):
        for algo in ("insertion", "merge"):
            sub = df.filter((pl.col("algorithm") == algo) & (pl.col("scenario") == scenario))
            if sub.is_empty():
                continue
            fig.add_trace(
                go.Scatter(
                    x=sub["n"].to_list(),
                    y=sub["comparisons"].to_list(),
                    mode="lines+markers",
                    name=f"{algo.title()} Sort",
                    legendgroup=algo,
                    showlegend=(col_idx == 1),
                    line={"color": ALGO_COLORS.get(algo, "#333333"), "width": 2.5},
                    marker={"size": 7},
                ),
                row=1,
                col=col_idx,
            )
        fig.update_xaxes(title_text="Ukuran Input (n)", row=1, col=col_idx)
        fig.update_yaxes(
            title_text="Jumlah Perbandingan" if col_idx == 1 else "",
            row=1,
            col=col_idx,
        )

    fig.update_layout(
        title="Jumlah Perbandingan Kunci (Global_Sales) vs Ukuran Input (n)",
        template="plotly_white",
        legend={"orientation": "h", "yanchor": "bottom", "y": 1.06, "xanchor": "right", "x": 1},
        margin={"l": 65, "r": 25, "t": 90, "b": 55},
        height=450,
    )
    return fig


def build_loglog_fit_figure(df: pl.DataFrame, scenario: str = "average") -> go.Figure:
    """Build log-log empirical scatter plot with SciPy theoretical curve fits and R^2."""
    fig = go.Figure()
    if df.is_empty():
        return fig

    for algo in ("insertion", "merge"):
        sub = df.filter((pl.col("algorithm") == algo) & (pl.col("scenario") == scenario))
        if sub.height < 2:
            continue
        n_vals = sub["n"].to_numpy().astype(np.float64)
        y_us = sub["median_us"].to_numpy().astype(np.float64)
        color = ALGO_COLORS.get(algo, "#333333")

        fig.add_trace(
            go.Scatter(
                x=n_vals,
                y=y_us,
                mode="markers",
                name=f"{algo.title()} (empiris)",
                marker={"color": color, "size": 9},
            )
        )

        model = expected_model_for(algo, scenario)
        model_label = {"linear": "a·n", "nlogn": "a·n·log₂(n)", "quadratic": "a·n²"}[model]
        fit = fit_complexity_model(n_vals, y_us, model, zero_intercept=True)
        mask = fit.y_grid > 0
        fig.add_trace(
            go.Scatter(
                x=fit.n_grid[mask],
                y=fit.y_grid[mask],
                mode="lines",
                name=f"{algo.title()} fit {model_label} (R²={fit.r_squared:.4f})",
                line={"color": color, "width": 2.2, "dash": "dash"},
            )
        )

    fig.update_layout(
        title=f"Skala Log-Log & Curve Fit Teoretis — {SCENARIO_LABELS.get(scenario, scenario)}",
        xaxis={"title": "Ukuran Input (n)", "type": "log"},
        yaxis={"title": "Waktu Median (µs)", "type": "log"},
        template="plotly_white",
        legend={"orientation": "h", "yanchor": "bottom", "y": 1.02, "xanchor": "right", "x": 1},
        margin={"l": 65, "r": 25, "t": 85, "b": 55},
        height=470,
    )
    return fig


def build_hardware_profile_figure(df: pl.DataFrame, scenario: str = "average") -> go.Figure:
    """Build 3-panel hardware PMU figure: IPC, LLC Misses, and Branch Misses vs n."""
    fig = make_subplots(
        rows=1,
        cols=3,
        subplot_titles=[
            "IPC (Instructions / Cycle)",
            "LLC / Cache Misses",
            "Branch Misses",
        ],
    )
    if df.is_empty():
        return fig

    metrics = [("ipc", 1), ("llc_misses", 2), ("branch_misses", 3)]
    for algo in ("insertion", "merge"):
        sub = df.filter(
            (pl.col("algorithm") == algo)
            & (pl.col("scenario") == scenario)
            & pl.col("ipc").is_not_null()
        )
        if sub.is_empty():
            continue
        color = ALGO_COLORS.get(algo, "#333333")
        n_vals = sub["n"].to_list()
        for col_name, col_idx in metrics:
            fig.add_trace(
                go.Scatter(
                    x=n_vals,
                    y=sub[col_name].to_list(),
                    mode="lines+markers",
                    name=f"{algo.title()} Sort",
                    legendgroup=algo,
                    showlegend=(col_idx == 1),
                    line={"color": color, "width": 2.5},
                    marker={"size": 7},
                ),
                row=1,
                col=col_idx,
            )

    for col_idx in (1, 2, 3):
        fig.update_xaxes(title_text="Ukuran Input (n)", row=1, col=col_idx)
    fig.update_yaxes(title_text="IPC", row=1, col=1)
    fig.update_yaxes(title_text="Misses (count)", row=1, col=2)
    fig.update_yaxes(title_text="Misses (count)", row=1, col=3)

    fig.update_layout(
        title=f"Profil Hardware PMU Linux — {SCENARIO_LABELS.get(scenario, scenario)}",
        template="plotly_white",
        legend={"orientation": "h", "yanchor": "bottom", "y": 1.06, "xanchor": "right", "x": 1},
        margin={"l": 60, "r": 25, "t": 90, "b": 55},
        height=440,
    )
    return fig


def build_crossover_figure(
    df: pl.DataFrame,
    scenarios: list[str] | None = None,
    annotate_crossovers: bool = True,
) -> go.Figure:
    """Plot speedup ratio (t_insertion / t_merge) vs n to highlight crossover threshold (y = 1)."""
    fig = go.Figure()
    if df.is_empty():
        return fig

    avail = df["scenario"].unique(maintain_order=True).to_list()
    selected = [s for s in (scenarios or avail) if s in avail]

    all_n: list[float] = []
    for scenario in selected:
        ins = df.filter((pl.col("algorithm") == "insertion") & (pl.col("scenario") == scenario))
        mrg = df.filter((pl.col("algorithm") == "merge") & (pl.col("scenario") == scenario))
        joined = ins.select(["n", pl.col("median_ns").alias("ins_ns")]).join(
            mrg.select(["n", pl.col("median_ns").alias("mrg_ns")]),
            on="n",
            how="inner",
        )
        if joined.is_empty():
            continue
        n_vals = joined["n"].to_numpy().astype(np.float64)
        ratio = joined["ins_ns"].to_numpy() / np.maximum(joined["mrg_ns"].to_numpy(), 1.0)
        order = np.argsort(n_vals)
        ordered_n = n_vals[order].tolist()
        all_n.extend(ordered_n)
        color = SCENARIO_COLORS.get(scenario)
        fig.add_trace(
            go.Scatter(
                x=ordered_n,
                y=ratio[order].tolist(),
                mode="lines+markers",
                name=SCENARIO_LABELS.get(scenario, scenario),
                line={"width": 2.5, **({"color": color} if color else {})},
                marker={"size": 7},
            )
        )

    # Horizontal break-even line at y = 1.0 (note: log-axis annotations use log10 coordinates).
    fig.add_shape(
        type="line",
        x0=0.0,
        x1=1.0,
        y0=1.0,
        y1=1.0,
        xref="paper",
        yref="y",
        line={"dash": "dot", "color": "#222222", "width": 1.6},
    )
    fig.add_annotation(
        x=0.99,
        y=0.0,  # log10(1.0) == 0.0 on Plotly log y-axis
        xref="paper",
        yref="y",
        text="Batas Impas (Insertion = Merge)",
        showarrow=False,
        xanchor="right",
        yanchor="bottom",
        yshift=6,
        font={"size": 12, "color": "#222222"},
    )

    if annotate_crossovers:
        y_positions = {"average": 0.94, "worst": 0.84}
        for scenario in selected:
            cx = find_crossover_point(df, scenario)
            if (
                cx.crossover_n is None
                or cx.crossover_n <= 0.0
                or cx.method != "empirical_interpolation"
            ):
                continue
            color = SCENARIO_COLORS.get(scenario, "#444444")
            fig.add_shape(
                type="line",
                x0=cx.crossover_n,
                x1=cx.crossover_n,
                y0=0.0,
                y1=1.0,
                xref="x",
                yref="paper",
                line={"dash": "dash", "color": color, "width": 1.5},
            )
            fig.add_annotation(
                x=math.log10(cx.crossover_n),
                y=y_positions.get(scenario, 0.74),
                xref="x",
                yref="paper",
                text=f"Crossover {scenario.title()} n* ≈ {cx.crossover_n:.1f}",
                showarrow=False,
                xanchor="left",
                xshift=6,
                font={"size": 12, "color": color},
                bgcolor="rgba(255,255,255,0.85)",
                bordercolor=color,
                borderwidth=1,
                borderpad=3,
            )

    xaxis_cfg: dict[str, Any] = {"title": "Ukuran Input (n)", "type": "log"}
    if all_n:
        min_n = min(all_n)
        max_n = max(all_n)
        if min_n > 0.0 and max_n > min_n:
            xaxis_cfg["range"] = [math.log10(min_n * 0.8), math.log10(max_n * 1.25)]

    fig.update_layout(
        title=(
            "Rasio Waktu Eksekusi (t_Insertion / t_Merge) — Nilai < 1 berarti Insertion Lebih Cepat"
        ),
        xaxis=xaxis_cfg,
        yaxis={"title": "Rasio t_Insertion / t_Merge (skala log)", "type": "log"},
        template="plotly_white",
        legend={"orientation": "h", "yanchor": "bottom", "y": 1.02, "xanchor": "right", "x": 1},
        margin={"l": 65, "r": 25, "t": 95, "b": 55},
        height=470,
    )
    return fig


def export_figure_png(
    fig: go.Figure,
    output_path: Path,
    width: int = 1200,
    height: int = 700,
    scale: int = 2,
) -> Path:
    """Export a Plotly figure to high-resolution PNG via Kaleido."""
    output_path.parent.mkdir(parents=True, exist_ok=True)
    fig.write_image(str(output_path), format="png", width=width, height=height, scale=scale)
    return output_path
