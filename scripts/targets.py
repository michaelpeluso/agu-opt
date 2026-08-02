"""
targets.py — target architecture configurations and compiler flag sets.
"""

# ---------------------------------------------------------------------------
# Target configurations
# ---------------------------------------------------------------------------
# "machines" lists platform.machine() values (lowercased) on which this
# target's binaries run natively — pipeline.py derives runnability and the
# default --target from it, so the same command works on Windows/WSL
# (x86_64/amd64) and on a Raspberry Pi (armv7l/aarch64) without flags.
TARGETS: dict[str, dict] = {
    "x86_64": {
        "triple":      None,                        # native — no --target flag
        "extra_flags": [],
        "k_default":   32,
        "asm_arch":    "x86_64",
        "machines":    ("x86_64", "amd64"),
    },
    "armv7": {
        "triple":      "arm-linux-gnueabihf",
        "extra_flags": ["-march=armv7-a", "-mfpu=neon", "-mfloat-abi=hard",
                        "--gcc-toolchain=/usr"],
        "k_default":   8,
        "asm_arch":    "arm",
        "machines":    ("armv7l", "armv6l", "aarch64", "arm64"),
    },
}

# ---------------------------------------------------------------------------
# Compiler flag sets
# ---------------------------------------------------------------------------
BASE_FLAGS = [
    "-O0",
    "-Xclang", "-disable-O0-optnone",
    "-fno-inline",
    "-fno-optimize-sibling-calls",
    "-fno-unroll-loops",
    "-fno-omit-frame-pointer",
]

REF_FLAGS = ["-O2"]


def target_flags(cfg: dict) -> list[str]:
    """Assemble --target= and architecture flags for clang from a target config dict."""
    flags = []
    if cfg["triple"]:
        flags.append("--target=" + cfg["triple"])
    flags.extend(cfg["extra_flags"])
    return flags
