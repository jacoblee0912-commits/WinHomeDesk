"""Compatibility entry: service and GUI now build into WinHomeDesk.exe."""
import runpy
from pathlib import Path
runpy.run_path(str(Path(__file__).with_name("build_gui030.py")),run_name="__main__")
