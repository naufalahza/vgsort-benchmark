"""Unit and integration tests for `engine_runner.py` subprocess contracts."""

from __future__ import annotations

from pathlib import Path

import pytest

from engine_runner import (
    EngineError,
    find_sortbench_binary,
    get_repo_root,
    load_filter_choices,
    run_info,
    run_sort,
)


def test_find_sortbench_binary_and_run_info() -> None:
    binary = find_sortbench_binary()
    assert binary.is_file()

    info = run_info(binary=binary)
    assert "cpu" in info
    assert "compiler" in info
    assert "pmu_available" in info
    algo_names = {a["name"] for a in info["algorithms"]}
    assert algo_names == {"insertion", "merge"}


def test_run_sort_returns_descending_validated_games_and_metrics() -> None:
    data_path = get_repo_root() / "data" / "vgsales.csv"
    res = run_sort(
        data_path=data_path,
        algo="merge",
        n=200,
        scenario="average",
        genre="Action",
        seed=42,
        top=15,
        pmu="off",
    )
    assert res["meta"]["algorithm"] == "merge"
    assert res["meta"]["kind"] == "recursive"
    assert res["meta"]["genre_filter"] == "Action"
    assert res["meta"]["validated_sorted"] is True
    assert res["metrics"]["elapsed_ns"] > 0
    assert res["metrics"]["comparisons"] > 0
    assert res["metrics"]["pmu"] is None

    top_games = res["top_games"]
    assert len(top_games) == 15
    sales = [g["global_sales"] for g in top_games]
    for i in range(1, len(sales)):
        assert sales[i - 1] >= sales[i]
        assert top_games[i]["genre"] == "Action"


def test_run_sort_invalid_algorithm_raises_engine_error() -> None:
    data_path = get_repo_root() / "data" / "vgsales.csv"
    with pytest.raises(EngineError):
        run_sort(data_path=data_path, algo="quicksort", n=50, scenario="average", pmu="off")


def test_load_filter_choices_preserves_dataset_categories() -> None:
    data_path = get_repo_root() / "data" / "vgsales.csv"
    genres, publishers = load_filter_choices(data_path)
    assert len(genres) == 12
    assert "Action" in genres
    assert len(publishers) == 579
    assert "Nintendo" in publishers
    assert "N/A" in publishers


def test_find_sortbench_binary_resolves_windows_exe_paths(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.delenv("SORTBENCH_BIN", raising=False)
    monkeypatch.setattr("engine_runner.sys.platform", "win32")

    # Visual Studio multi-config Release layout
    vs_exe = tmp_path / "build" / "vs" / "Release" / "sortbench.exe"
    vs_exe.parent.mkdir(parents=True)
    vs_exe.write_bytes(b"MZ")
    assert find_sortbench_binary(tmp_path) == vs_exe

    # MinGW Release layout takes precedence over VS layout
    mingw_exe = tmp_path / "build" / "mingw-release" / "sortbench.exe"
    mingw_exe.parent.mkdir(parents=True)
    mingw_exe.write_bytes(b"MZ")
    assert find_sortbench_binary(tmp_path) == mingw_exe

    # Ninja Release layout takes precedence over MinGW and VS layout
    ninja_exe = tmp_path / "build" / "release" / "sortbench.exe"
    ninja_exe.parent.mkdir(parents=True)
    ninja_exe.write_bytes(b"MZ")
    assert find_sortbench_binary(tmp_path) == ninja_exe

    # SORTBENCH_BIN without .exe suffix still resolves .exe on Windows
    monkeypatch.setenv("SORTBENCH_BIN", str(tmp_path / "build" / "vs" / "Release" / "sortbench"))
    assert find_sortbench_binary(tmp_path) == vs_exe
