"""
runtime.py — binary execution and dynamic instruction counting.
"""

import os
import re
import subprocess
import tempfile
from pathlib import Path

from utils import ON_WINDOWS, _win_path_to_wsl, wsl_cmd


def time_binary(binary: Path, perf_bin: str | None, valgrind_bin: str | None) -> dict:
    """Run binary and collect wall time + dynamic instruction count."""
    result: dict = {"wall_s": None, "instr_count": None, "cycles": None, "source": "none"}

    # Wall clock via /usr/bin/time -v. GNU time isn't installed by default
    # on Raspberry Pi OS Lite / minimal WSL images; running natively there
    # raises FileNotFoundError (on Windows wsl.exe always exists, so a
    # missing tool inside WSL just returns nonzero). wall_s stays None.
    try:
        t = subprocess.run(wsl_cmd(["/usr/bin/time", "-v", str(binary)]),
                           capture_output=True, text=True)
        result["wall_s"] = _parse_wall_time(t.stderr)
    except FileNotFoundError:
        pass

    # perf first
    if perf_bin:
        p = subprocess.run(wsl_cmd([perf_bin, "stat", "-e", "instructions,cycles", str(binary)]),
                           capture_output=True, text=True)
        for line in (p.stdout + p.stderr).splitlines():
            line = line.strip().replace(",", "")
            if "instructions" in line:
                m = re.search(r'(\d+)\s+instructions', line)
                if m:
                    result["instr_count"] = int(m.group(1))
                    result["source"] = "perf"
            if "cycles" in line and result["source"] == "perf":
                m = re.search(r'(\d+)\s+cycles', line)
                if m:
                    result["cycles"] = int(m.group(1))

    # valgrind fallback (WSL2: perf binary present but no HW counters)
    if result["instr_count"] is None and valgrind_bin:
        with tempfile.NamedTemporaryFile(suffix=".out", delete=False) as tf:
            vg_out = tf.name
        # --callgrind-out-file=<path> is one token, so wsl_cmd's path
        # translation never sees it; translate explicitly or valgrind
        # inside WSL writes a literal "C:Users..." file into the cwd.
        vg_arg = _win_path_to_wsl(vg_out) if ON_WINDOWS else vg_out
        subprocess.run(wsl_cmd([valgrind_bin, "--tool=callgrind",
                        f"--callgrind-out-file={vg_arg}", "--quiet", str(binary)]),
                       capture_output=True)
        try:
            for line in Path(vg_out).read_text().splitlines():
                if line.startswith("summary:"):
                    result["instr_count"] = int(line.split()[1])
                    result["source"] = "valgrind"
                    break
        except (FileNotFoundError, ValueError, IndexError):
            pass
        os.unlink(vg_out)

    return result


def _parse_wall_time(stderr: str) -> float | None:
    """Parse wall time from /usr/bin/time -v output."""
    for line in stderr.splitlines():
        if "Elapsed (wall clock)" in line:
            raw = line.split(":")[-1].strip()
            parts = raw.split(":")
            try:
                if len(parts) == 3:
                    return int(parts[0])*3600 + int(parts[1])*60 + float(parts[2])
                elif len(parts) == 2:
                    return int(parts[0])*60 + float(parts[1])
                else:
                    return float(parts[0])
            except ValueError:
                pass
    return None


def time_binary_remote(binary: Path, remote_host: str, bench_name: str) -> dict:
    """
    Transfer *binary* to *remote_host* via scp and run it there.

    remote_host — SSH target, e.g. "pi@192.168.1.109"
    bench_name  — used as the remote temp filename to avoid collisions

    Returns the same dict shape as time_binary().
    Requires passwordless SSH (key-based auth) to remote_host.
    """
    result: dict = {"wall_s": None, "instr_count": None, "cycles": None, "source": "none"}
    remote_path = f"/tmp/bench_{bench_name}"

    SSH = ["ssh", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no",
           "-o", "ConnectTimeout=10", remote_host]
    SCP = ["scp", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no",
           "-o", "ConnectTimeout=10"]

    # 1. Upload binary
    up = subprocess.run(
        wsl_cmd([*SCP, str(binary), f"{remote_host}:{remote_path}"]),
        capture_output=True, text=True)
    if up.returncode != 0:
        print(f"  [remote] scp failed: {up.stderr.strip()}")
        return result

    # 2. Make executable + wall time via /usr/bin/time -v
    t = subprocess.run(
        wsl_cmd([*SSH, f"chmod +x {remote_path} && /usr/bin/time -v {remote_path} 2>&1"]),
        capture_output=True, text=True)
    result["wall_s"] = _parse_wall_time(t.stdout + t.stderr)

    # 3. perf stat on the Pi (real HW counters available on bare metal)
    p = subprocess.run(
        wsl_cmd([*SSH, f"perf stat -e instructions,cycles {remote_path} 2>&1"]),
        capture_output=True, text=True)
    perf_out = p.stdout + p.stderr
    for line in perf_out.splitlines():
        clean = line.strip().replace(",", "")
        m = re.search(r'(\d+)\s+instructions', clean)
        if m:
            result["instr_count"] = int(m.group(1))
            result["source"] = "perf"
        m = re.search(r'(\d+)\s+cycles', clean)
        if m and result["source"] == "perf":
            result["cycles"] = int(m.group(1))

    # 4. valgrind fallback if perf unavailable on the Pi
    if result["instr_count"] is None:
        vg_remote = f"/tmp/bench_{bench_name}.cg"
        vg = subprocess.run(
            wsl_cmd([*SSH,
                     f"valgrind --tool=callgrind --callgrind-out-file={vg_remote} "
                     f"--quiet {remote_path} 2>/dev/null && "
                     f"grep '^summary:' {vg_remote}; rm -f {vg_remote}"]),
            capture_output=True, text=True)
        for line in (vg.stdout + vg.stderr).splitlines():
            if line.startswith("summary:"):
                try:
                    result["instr_count"] = int(line.split()[1])
                    result["source"] = "valgrind-remote"
                except (IndexError, ValueError):
                    pass

    # 5. Cleanup
    subprocess.run(wsl_cmd([*SSH, f"rm -f {remote_path}"]),
                   capture_output=True)

    return result
