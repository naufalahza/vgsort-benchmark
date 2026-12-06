"""Subprocess wrapper and binary discovery for the C++23 `sortbench` engine."""

from __future__ import annotations

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import polars as pl


class EngineError(RuntimeError):
    """Raised when invoking or parsing output from the `sortbench` binary fails."""


def get_repo_root() -> Path:
    """Return the repository root directory containing `data/`, `results/`, and `build/`."""
    return Path(__file__).resolve().parents[2]


def find_sortbench_binary(repo_root: Path | None = None) -> Path:
    """Locate the compiled `sortbench` executable.

    Resolution order:
    1. `SORTBENCH_BIN` environment variable
    2. `<repo_root>/build/release/sortbench`
    3. `<repo_root>/build/debug/sortbench`
    """
    env_bin = os.environ.get("SORTBENCH_BIN")
    if env_bin:
        candidate = Path(env_bin).expanduser()
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return candidate
        raise EngineError(f"SORTBENCH_BIN points to a missing or non-executable file: {candidate}")

    root = repo_root or get_repo_root()
    candidates = [
        root / "build" / "release" / "sortbench",
        root / "build" / "debug" / "sortbench",
    ]
    for candidate in candidates:
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return candidate

    raise EngineError(
        "Binary `sortbench` belum ditemukan. Bangun engine C++ terlebih dahulu:\n"
        "  git submodule update --init\n"
        "  cmake --preset release && cmake --build --preset release"
    )


def _run_json_command(cmd: list[str], cwd: Path | None = None) -> dict[str, Any]:
    """Execute a `sortbench` command (without shell=True) and parse JSON from stdout."""
    proc = subprocess.run(
        cmd,
        cwd=str(cwd) if cwd is not None else None,
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        err_detail = proc.stderr.strip() or proc.stdout.strip() or "(no output)"
        raise EngineError(
            f"Perintah `{' '.join(cmd)}` gagal (exit code {proc.returncode}): {err_detail}"
        )

    stdout = proc.stdout.strip()
    if not stdout:
        raise EngineError(f"Output JSON kosong dari perintah `{' '.join(cmd)}`.")

    try:
        parsed = json.loads(stdout)
    except json.JSONDecodeError as exc:
        raise EngineError(
            f"Gagal mem-parsing JSON dari `sortbench`: {exc}\nPotongan stdout: {stdout[:300]}"
        ) from exc

    if not isinstance(parsed, dict):
        raise EngineError("Skema JSON tidak valid: objek root bukan dict.")
    return parsed


def run_info(binary: Path | None = None, repo_root: Path | None = None) -> dict[str, Any]:
    """Run `sortbench info --json` and return environment & algorithm metadata."""
    root = repo_root or get_repo_root()
    exe = binary or find_sortbench_binary(root)
    return _run_json_command([str(exe), "info", "--json"], cwd=root)


def run_sort(
    data_path: Path,
    algo: str = "merge",
    n: int = 500,
    scenario: str = "average",
    genre: str | None = None,
    publisher: str | None = None,
    seed: int = 42,
    top: int = 50,
    incremental_k: int = 5,
    pmu: str = "auto",
    binary: Path | None = None,
    repo_root: Path | None = None,
) -> dict[str, Any]:
    """Run `sortbench sort --json` via StrategyRegistry and return metrics + sorted top games."""
    root = repo_root or get_repo_root()
    exe = binary or find_sortbench_binary(root)
    cmd = [
        str(exe),
        "sort",
        "--data",
        str(data_path),
        "--algo",
        algo,
        "--n",
        str(n),
        "--scenario",
        scenario,
        "--seed",
        str(seed),
        "--top",
        str(top),
        "--incremental-k",
        str(incremental_k),
        "--pmu",
        pmu,
        "--json",
    ]
    if genre:
        cmd.extend(["--genre", genre])
    if publisher:
        cmd.extend(["--publisher", publisher])
    return _run_json_command(cmd, cwd=root)


def run_bench(
    data_path: Path,
    sizes: list[int],
    scenarios: list[str],
    out_dir: Path,
    reps: int = 31,
    warmup: int = 3,
    seed: int = 42,
    incremental_k: int = 5,
    pmu: str = "auto",
    binary: Path | None = None,
    repo_root: Path | None = None,
) -> dict[str, Any]:
    """Run `sortbench bench --json`, writing `bench_summary.json` & `bench_raw.csv` to `out_dir`."""
    root = repo_root or get_repo_root()
    exe = binary or find_sortbench_binary(root)
    cmd = [
        str(exe),
        "bench",
        "--data",
        str(data_path),
        "--sizes",
        ",".join(str(s) for s in sizes),
        "--scenarios",
        ",".join(scenarios),
        "--reps",
        str(reps),
        "--warmup",
        str(warmup),
        "--seed",
        str(seed),
        "--incremental-k",
        str(incremental_k),
        "--pmu",
        pmu,
        "--out",
        str(out_dir),
        "--json",
    ]
    return _run_json_command(cmd, cwd=root)


def load_filter_choices(csv_path: Path) -> tuple[list[str], list[str]]:
    """Extract unique Genre and Publisher values from `vgsales.csv` for UI filter dropdowns."""
    if not csv_path.is_file():
        return [], []
    df = pl.read_csv(
        csv_path,
        columns=["Genre", "Publisher"],
        infer_schema_length=0,
        null_values=[],
    )
    genres = [g for g in df["Genre"].unique(maintain_order=True).to_list() if g]
    publishers = [p for p in df["Publisher"].unique(maintain_order=True).to_list() if p]
    return genres, publishers
