"""
targets.py — target architecture configurations and compiler flag sets.
"""

# ---------------------------------------------------------------------------
# Target configurations
# ---------------------------------------------------------------------------
TARGETS: dict[str, dict] = {
    "x86_64": {
        "triple":      None,                        # native — no --target flag
        "extra_flags": [],
        "k_default":   14,
        "asm_arch":    "x86_64",
        "can_run":     True,                        # binary runs on build host
    },
    "armv7": {
        "triple":      "arm-linux-gnueabihf",
        "extra_flags": ["-march=armv7-a", "-mfpu=neon", "-mfloat-abi=hard",
                        "--gcc-toolchain=/usr"],
        "k_default":   8,
        "asm_arch":    "arm",
        "can_run":     False,                       # needs Pi; see --pi-host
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
