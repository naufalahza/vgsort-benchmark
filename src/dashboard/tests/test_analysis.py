"""Unit tests for statistical analysis, SciPy curve fitting, crossover detection, and charts."""

from __future__ import annotations

from pathlib import Path

import numpy as np
import plotly.graph_objects as go
import polars as pl
import pytest

from analysis import (
    build_comparisons_vs_n_figure,
    build_crossover_figure,
    build_hardware_profile_figure,
    build_loglog_fit_figure,
    build_time_vs_n_figure,
    find_crossover_point,
    fit_all_curves,
    fit_complexity_model,
    has_pmu_data,
    load_bench_summary,
    summary_to_dataframe,
)
from engine_runner import get_repo_root


def test_load_contract_sample_summary() -> None:
    sample_path = get_repo_root() / "docs" / "contract-samples" / "bench_summary.json"
    summary = load_bench_summary(sample_path)
    assert "meta" in summary
    assert "results" in summary
    df = summary_to_dataframe(summary)
    assert df.height == 12
    assert set(df["algorithm"].unique().to_list()) == {"insertion", "merge"}
    assert set(df["scenario"].unique().to_list()) == {"best", "average", "worst"}


def test_has_pmu_data_handles_enabled_and_fallback() -> None:
    enabled = {
        "meta": {"pmu": True},
        "results": [{"pmu": {"cycles": 100, "instructions": 200, "ipc": 2.0}}],
    }
    disabled_flag = {"meta": {"pmu": False}, "results": [{"pmu": None}]}
    null_entries = {"meta": {"pmu": True}, "results": [{"pmu": None}]}

    assert has_pmu_data(enabled) is True
    assert has_pmu_data(disabled_flag) is False
    assert has_pmu_data(null_entries) is False


def test_curve_fitting_r_squared_accuracy() -> None:
    n = np.array([100, 200, 400, 600, 800, 1000], dtype=np.float64)

    y_quad = 2.5 * (n**2) + 12.0 * n + 50.0
    fit_quad = fit_complexity_model(n, y_quad, "quadratic")
    assert fit_quad.r_squared > 0.99999

    y_nlogn = 18.0 * n * np.log2(n) + 120.0
    fit_nlogn = fit_complexity_model(n, y_nlogn, "nlogn")
    assert fit_nlogn.r_squared > 0.99999

    y_lin = 35.0 * n + 10.0
    fit_lin = fit_complexity_model(n, y_lin, "linear")
    assert fit_lin.r_squared > 0.99999

    # Quadratic data should fit quadratic noticeably better than linear.
    fit_wrong = fit_complexity_model(n, y_quad, "linear")
    assert fit_quad.r_squared > fit_wrong.r_squared

    # Zero-intercept pure leading-term models for log-log asymptotic plotting.
    fit_quad0 = fit_complexity_model(n, 2.5 * (n**2), "quadratic", zero_intercept=True)
    fit_nlogn0 = fit_complexity_model(n, 18.0 * n * np.log2(n), "nlogn", zero_intercept=True)
    fit_lin0 = fit_complexity_model(n, 35.0 * n, "linear", zero_intercept=True)
    assert fit_quad0.r_squared > 0.99999
    assert fit_nlogn0.r_squared > 0.99999
    assert fit_lin0.r_squared > 0.99999
    assert len(fit_quad0.params) == 1


def test_find_crossover_point_empirical_and_edge_cases() -> None:
    # Empirical crossing between n=20 (ins=100 < mrg=200) and n=60 (ins=500 > mrg=300).
    # diff(20) = -100, diff(60) = +200 -> crossing at 20 + (100/300)*40 = 33.333...
    df_cross = pl.DataFrame(
        [
            {"algorithm": "insertion", "scenario": "average", "n": 20, "median_ns": 100.0},
            {"algorithm": "merge", "scenario": "average", "n": 20, "median_ns": 200.0},
            {"algorithm": "insertion", "scenario": "average", "n": 60, "median_ns": 500.0},
            {"algorithm": "merge", "scenario": "average", "n": 60, "median_ns": 300.0},
            # Best case: insertion always faster
            {"algorithm": "insertion", "scenario": "best", "n": 100, "median_ns": 500.0},
            {"algorithm": "merge", "scenario": "best", "n": 100, "median_ns": 2500.0},
            {"algorithm": "insertion", "scenario": "best", "n": 1000, "median_ns": 5000.0},
            {"algorithm": "merge", "scenario": "best", "n": 1000, "median_ns": 35000.0},
        ]
    )

    cx_avg = find_crossover_point(df_cross, "average")
    assert cx_avg.method == "empirical_interpolation"
    assert cx_avg.crossover_n is not None
    assert cx_avg.crossover_n == pytest.approx(33.333333, rel=1e-4)

    cx_best = find_crossover_point(df_cross, "best")
    assert cx_best.method == "insertion_always_faster"
    assert cx_best.crossover_n is None
    assert cx_best.insertion_faster_below is True


def test_plotly_figure_builders_and_fit_all_curves() -> None:
    sample_path = get_repo_root() / "docs" / "contract-samples" / "bench_summary.json"
    summary = load_bench_summary(sample_path)
    df = summary_to_dataframe(summary)

    fits = fit_all_curves(df)
    assert len(fits) == 6  # 2 algos x 3 scenarios

    assert isinstance(build_time_vs_n_figure(df), go.Figure)
    assert isinstance(build_comparisons_vs_n_figure(df), go.Figure)
    assert isinstance(build_loglog_fit_figure(df, scenario="average"), go.Figure)
    assert isinstance(build_hardware_profile_figure(df, scenario="average"), go.Figure)
    assert isinstance(build_crossover_figure(df), go.Figure)


def test_load_bench_summary_rejects_invalid_json(tmp_path: Path) -> None:
    bad = tmp_path / "bad.json"
    bad.write_text('{"only_meta": {}}', encoding="utf-8")
    with pytest.raises(ValueError):
        load_bench_summary(bad)
