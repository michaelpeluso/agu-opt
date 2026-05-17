"""
utils.py — subprocess helpers, WSL dispatch, tool detection, and project root.
"""

import os
import platform
import subprocess
import sys
from pathlib import Path

# Project root is the parent of the scripts/ directory.
CPP_PORT_ROOT = Path(__file__).resolve().parent.parent

ON_WINDOWS = platform.system() == "Windows" or os.name == "nt"


def _win_path_to_wsl(p: str | Path) -> str:
    """Convert a Windows absolute path to a /mnt/... WSL path."""
    p = str(p).replace("\\", "/")
    if len(p) >= 2 and p[1] == ":":
        p = "/mnt/" + p[0].lower() + p[2:]
    return p


def wsl_cmd(cmd: list[str]) -> list[str]:
    """Wrap a command list for WSL dispatch on Windows."""
    if not ON_WINDOWS:
        return cmd
    translated = []
    for token in cmd:
        if len(token) >= 3 and token[1] == ":" and (token[2] == "/" or token[2] == "\\"):
            translated.append(_win_path_to_wsl(token))
        else:
            translated.append(token)
    return ["wsl", "-d", "Ubuntu", "--"] + translated


def run(cmd: list[str], check: bool = True, capture: bool = False) -> subprocess.CompletedProcess:
    kwargs: dict = {"check": check}
    if capture:
        kwargs.update({"capture_output": True, "text": True})
    return subprocess.run(wsl_cmd(cmd), **kwargs)


def find_tool(names: list[str]) -> str | None:
    """Return the first name that resolves to an executable, or None."""
    for name in names:
        result = subprocess.run(wsl_cmd(["which", name]), capture_output=True, text=True)
        if result.returncode == 0:
            return name
    return None


def require_tool(names: list[str], hint: str = "") -> str:
    """Like find_tool but exits with an error if nothing is found."""
    tool = find_tool(names)
    if tool is None:
        print(f"ERROR: none of {names} found on PATH.")
        if hint:
            print(f"  Hint: {hint}")
        sys.exit(1)
    return tool
