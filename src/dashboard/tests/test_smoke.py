"""Phase 0 environment smoke tests for the dashboard Python toolchain."""

import importlib


def test_core_dependencies_importable() -> None:
    for pkg in ("streamlit", "polars", "numpy", "scipy", "plotly", "kaleido"):
        assert importlib.import_module(pkg) is not None
