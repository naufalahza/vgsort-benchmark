"""Export Plotly PNG charts from `results/bench_summary.json` to `screenshots/`."""

from __future__ import annotations

import argparse
from pathlib import Path

from analysis import (
    build_comparisons_vs_n_figure,
    build_crossover_figure,
    build_hardware_profile_figure,
    build_loglog_fit_figure,
    build_time_vs_n_figure,
    export_figure_png,
    has_pmu_data,
    load_bench_summary,
    summary_to_dataframe,
)
from engine_runner import get_repo_root


def export_all_charts(summary_path: Path, out_dir: Path) -> list[Path]:
    """Generate and export all report PNG figures to `out_dir`."""
    summary = load_bench_summary(summary_path)
    df = summary_to_dataframe(summary)
    if df.is_empty():
        raise ValueError(f"Tidak ada data benchmark di {summary_path}")

    out_dir.mkdir(parents=True, exist_ok=True)
    exported: list[Path] = []

    core_scenarios = ["best", "average", "worst"]

    # 1. Time vs n (best / average / worst) with IQR bands
    fig_time = build_time_vs_n_figure(df, scenarios=core_scenarios, log_scale=False)
    fig_time.update_layout(height=620, width=1350)
    exported.append(
        export_figure_png(fig_time, out_dir / "time_vs_n_scenarios.png", width=1350, height=620)
    )

    # 2. Comparisons vs n (best / average / worst)
    fig_comp = build_comparisons_vs_n_figure(df, scenarios=core_scenarios)
    fig_comp.update_layout(height=620, width=1350)
    exported.append(
        export_figure_png(fig_comp, out_dir / "comparisons_vs_n.png", width=1350, height=620)
    )

    # 3. Log-log scale + SciPy curve fits & R^2 (average scenario)
    fig_loglog = build_loglog_fit_figure(df, scenario="average")
    fig_loglog.update_layout(height=700, width=1200)
    exported.append(
        export_figure_png(fig_loglog, out_dir / "time_vs_n_loglog.png", width=1200, height=700)
    )

    # 4. Crossover point & incremental scenario for ADR
    fig_cross = build_crossover_figure(
        df,
        scenarios=["best", "average", "worst", "incremental"],
        annotate_crossovers=True,
    )
    fig_cross.update_layout(height=700, width=1200)
    exported.append(
        export_figure_png(
            fig_cross, out_dir / "crossover_and_incremental.png", width=1200, height=700
        )
    )

    # 5. Hardware PMU profile (when available)
    if has_pmu_data(summary):
        fig_hw = build_hardware_profile_figure(df, scenario="average")
        fig_hw.update_layout(height=620, width=1350)
        exported.append(
            export_figure_png(fig_hw, out_dir / "hardware_profile.png", width=1350, height=620)
        )

    return exported


def main() -> None:
    root = get_repo_root()
    parser = argparse.ArgumentParser(description="Export sortbench Plotly charts to PNG.")
    parser.add_argument(
        "--summary",
        type=Path,
        default=root / "results" / "bench_summary.json",
        help="Path to bench_summary.json",
    )
    parser.add_argument(
        "--out",
        type=Path,
        default=root / "screenshots",
        help="Output directory for PNG charts",
    )
    args = parser.parse_args()
    files = export_all_charts(args.summary, args.out)
    for f in files:
        print(f"Exported: {f} ({f.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
