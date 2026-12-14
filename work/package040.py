"""Compatibility entry for the integrated 0.4.1 package."""
import runpy
from pathlib import Path
runpy.run_path(str(Path(__file__).with_name("package041.py")),run_name="__main__")
