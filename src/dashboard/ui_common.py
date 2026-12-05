"""Shared Streamlit caching, path resolution, and formatting utilities."""

from __future__ import annotations

from pathlib import Path
from typing import Any

import polars as pl
import streamlit as st

from analysis import load_bench_raw, load_bench_summary
from engine_runner import (
    EngineError,
    find_sortbench_binary,
    get_repo_root,
    load_filter_choices,
    run_info,
)


def default_data_path() -> Path:
    return get_repo_root() / "data" / "vgsales.csv"


def default_results_dir() -> Path:
    return get_repo_root() / "results"


def default_sample_summary_path() -> Path:
    return get_repo_root() / "docs" / "contract-samples" / "bench_summary.json"


def format_duration_ns(ns: float) -> str:
    """Format nanoseconds cleanly into ns / µs / ms / s."""
    if ns >= 1_000_000_000:
        return f"{ns / 1_000_000_000:.3f} s"
    if ns >= 1_000_000:
        return f"{ns / 1_000_000:.3f} ms"
    if ns >= 1_000:
        return f"{ns / 1_000:.2f} µs"
    return f"{ns:.0f} ns"


def format_int(val: int | float | None) -> str:
    if val is None:
        return "—"
    return f"{int(val):,}"


@st.cache_data(ttl=60)
def cached_engine_info() -> tuple[dict[str, Any] | None, str | None]:
    """Fetch `sortbench info --json` once per minute with graceful error return."""
    try:
        binary = find_sortbench_binary()
        info = run_info(binary=binary)
        info["binary_path"] = str(binary)
        return info, None
    except EngineError as exc:
        return None, str(exc)


@st.cache_data
def cached_filter_choices(csv_path_str: str) -> tuple[list[str], list[str]]:
    return load_filter_choices(Path(csv_path_str))


@st.cache_data
def cached_bench_summary(summary_path_str: str, mtime: float) -> dict[str, Any]:
    _ = mtime  # invalidates cache automatically whenever the file changes
    return load_bench_summary(Path(summary_path_str))


@st.cache_data
def cached_bench_raw(raw_path_str: str, mtime: float) -> pl.DataFrame:
    _ = mtime
    return load_bench_raw(Path(raw_path_str))


def resolve_summary_source() -> tuple[Path | None, bool]:
    """Return `(summary_path, is_sample)`.

    Prefers `results/bench_summary.json`; falls back to `docs/contract-samples/bench_summary.json`
    so the UI can still preview charts before Phase 6 full experiment is executed.
    """
    primary = default_results_dir() / "bench_summary.json"
    if primary.is_file():
        return primary, False
    sample = default_sample_summary_path()
    if sample.is_file():
        return sample, True
    return None, False
