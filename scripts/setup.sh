#!/usr/bin/env bash
# scripts/setup.sh
# One-time setup for the cpp_port measurement pipeline on Ubuntu 22.04 (WSL2).
# Run once: bash scripts/setup.sh
set -euo pipefail

echo "==> Updating apt..."
sudo apt-get update -q

echo "==> Installing build essentials..."
sudo apt-get install -y -q \
    build-essential \
    cmake \
    ninja-build \
    wget \
    gnupg \
    lsb-release \
    software-properties-common \
    valgrind \
    python3

# ---------------------------------------------------------------------------
# LLVM 17 via official LLVM apt repo
# ---------------------------------------------------------------------------
if command -v clang-17 &>/dev/null; then
    echo "==> clang-17 already installed: $(clang-17 --version | head -1)"
else
    echo "==> Adding LLVM 17 apt repository..."
    wget -qO- https://apt.llvm.org/llvm-snapshot.gpg.key \
        | sudo tee /usr/share/keyrings/llvm-snapshot.gpg.key > /dev/null
    echo "deb [signed-by=/usr/share/keyrings/llvm-snapshot.gpg.key] \
        http://apt.llvm.org/jammy/ llvm-toolchain-jammy-17 main" \
        | sudo tee /etc/apt/sources.list.d/llvm-17.list
    sudo apt-get update -q
    sudo apt-get install -y -q \
        clang-17 \
        llvm-17 \
        lld-17
    # Note: llvm-17-dev (headers + libs) is NOT needed — we use clang/opt as
    # shell tools only, zero link-time dependency on LLVM libraries.
    echo "==> clang-17 installed: $(clang-17 --version | head -1)"
fi

# ---------------------------------------------------------------------------
# perf — optional; WSL2 kernels often lack it, we fall back to valgrind
# ---------------------------------------------------------------------------
KERNEL_VER=$(uname -r)
if command -v perf &>/dev/null; then
    echo "==> perf already available: $(perf --version)"
else
    echo "==> Trying to install perf for kernel ${KERNEL_VER}..."
    sudo apt-get install -y -q "linux-tools-${KERNEL_VER}" 2>/dev/null \
        || sudo apt-get install -y -q linux-tools-generic 2>/dev/null \
        || echo "    WARNING: perf not available — pipeline will fall back to valgrind."
fi

# ---------------------------------------------------------------------------
# Verify
# ---------------------------------------------------------------------------
echo ""
echo "=== Installed tools ==="
clang-17  --version | head -1
llc-17    --version | head -1
opt-17    --version | head -1
cmake     --version | head -1
valgrind  --version | head -1
perf      --version 2>/dev/null || echo "perf: not available (will use valgrind fallback)"
echo "=== Setup complete ==="
