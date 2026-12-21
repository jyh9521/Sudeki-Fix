#!/usr/bin/env python3
"""Sudeki 模组工具 / Sudeki mod tool. See docs/MODDING.md."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sudeki_modtool.cli import main  # noqa: E402

sys.exit(main())
