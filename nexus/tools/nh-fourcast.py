"""Launcher for the installed 4CAST gateway (systemd: nh-fourcast.service).

Runs under `python3 -I`, which never adds the script's directory to sys.path, so the
self-contained nh_nexus copy next to this file is added explicitly.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nh_nexus.fourcast import main  # noqa: E402

main()
