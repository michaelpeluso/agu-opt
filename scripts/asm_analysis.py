"""
asm_analysis.py — static assembly analysis for x86-64 and ARMv7.
"""

import re
from pathlib import Path


def extract_function_asm(asm_text: str, func_name: str) -> str:
    """
    Extract lines belonging to func_name.
    Handles both @function (x86 ELF) and %function (ARM ELF) markers.
    """
    lines = asm_text.splitlines()
    collecting = False
    out = []
    type_marker = re.compile(rf'\.type\s+{re.escape(func_name)}\s*,\s*[@%]function')
    size_marker = re.compile(rf'\.size\s+{re.escape(func_name)}\b')

    for line in lines:
        stripped = line.strip()
        if type_marker.search(stripped):
            collecting = True
            continue
        if collecting and size_marker.search(stripped):
            break
        if collecting:
            out.append(line)

    return "\n".join(out)


def analyze_asm_x86(func_asm: str) -> dict:
    """Count spills/fills/moves in x86-64 AT&T assembly."""
    total_instr  = 0
    stack_stores = 0
    stack_loads  = 0
    reg_moves    = 0

    STACK_OP = re.compile(r'-?\d+\(%r[bs]p\)')
    REG_OP   = re.compile(r'%[re][a-zA-Z0-9]+')
    MOV_RE   = re.compile(r'^\s*(mov[bwlq]?)\s+(.+)', re.IGNORECASE)
    PUSH_RE  = re.compile(r'^\s*push[ql]?\s+', re.IGNORECASE)
    POP_RE   = re.compile(r'^\s*pop[ql]?\s+',  re.IGNORECASE)
    SKIP_RE  = re.compile(r'^\s*($|\.|\S+:)')

    for line in func_asm.splitlines():
        if SKIP_RE.match(line):
            continue
        total_instr += 1

        if PUSH_RE.match(line):
            stack_stores += 1
            continue
        if POP_RE.match(line):
            stack_loads += 1
            continue

        m = MOV_RE.match(line)
        if not m:
            continue

        parts = [p.strip() for p in m.group(2).split(",", 1)]
        if len(parts) != 2:
            continue
        src, dst = parts

        src_stack = bool(STACK_OP.search(src))
        dst_stack = bool(STACK_OP.search(dst))
        src_reg   = bool(REG_OP.match(src))
        dst_reg   = bool(REG_OP.match(dst))

        if dst_stack and src_reg:
            stack_stores += 1
        elif src_stack and dst_reg:
            stack_loads  += 1
        elif src_reg and dst_reg:
            # Exclude frame-pointer prologue/epilogue setup (movq %rsp, %rbp
            # and its inverse): every -fno-omit-frame-pointer function has
            # exactly one, and -O2 omits the frame pointer entirely, so
            # counting them skews allocator comparisons by a constant per
            # function rather than measuring allocator-inserted copies.
            sp_fp = {"%rsp", "%esp", "%rbp", "%ebp"}
            if not (src.split()[0] in sp_fp and dst.split()[0] in sp_fp):
                reg_moves += 1

    return {"instructions": total_instr, "stack_stores": stack_stores,
            "stack_loads": stack_loads,  "reg_moves": reg_moves}


def analyze_asm_arm(func_asm: str) -> dict:
    """Count spills/fills/moves in ARMv7 GNU assembly."""
    total_instr  = 0
    stack_stores = 0
    stack_loads  = 0
    reg_moves    = 0

    STACK_OP = re.compile(r'\[(sp|fp)\s*(?:,\s*#-?\d+)?\]', re.IGNORECASE)
    STR_RE   = re.compile(r'^\s*str[bh]?\s+', re.IGNORECASE)
    LDR_RE   = re.compile(r'^\s*ldr[bh]?\s+', re.IGNORECASE)
    PUSH_RE  = re.compile(r'^\s*push\s*\{',   re.IGNORECASE)
    POP_RE   = re.compile(r'^\s*pop\s*\{',    re.IGNORECASE)
    MOV_RE   = re.compile(r'^\s*mov\s+(r\d+|sp|lr)\s*,\s*(r\d+|sp|lr)\b', re.IGNORECASE)
    SKIP_RE  = re.compile(r'^\s*($|\.|\S+:)')

    for line in func_asm.splitlines():
        if SKIP_RE.match(line):
            continue
        total_instr += 1

        if PUSH_RE.match(line):
            regs = re.findall(r'r\d+', line, re.IGNORECASE)
            stack_stores += len(regs) if regs else 1
            continue
        if POP_RE.match(line):
            regs = re.findall(r'r\d+', line, re.IGNORECASE)
            stack_loads += len(regs) if regs else 1
            continue

        if STR_RE.match(line) and STACK_OP.search(line):
            stack_stores += 1
            continue
        if LDR_RE.match(line) and STACK_OP.search(line):
            stack_loads += 1
            continue
        m = MOV_RE.match(line)
        if m:
            # Exclude frame-pointer setup/teardown (mov r11, sp / mov sp, r11)
            # for the same reason as the x86 counter: it is prologue
            # bookkeeping present once per function under
            # -fno-omit-frame-pointer, not an allocator-inserted copy.
            ops = {m.group(1).lower(), m.group(2).lower()}
            if "sp" not in ops:
                reg_moves += 1

    return {"instructions": total_instr, "stack_stores": stack_stores,
            "stack_loads": stack_loads,  "reg_moves": reg_moves}


def analyze_asm(asm_path: Path, func_name: str | None, asm_arch: str) -> dict:
    text = asm_path.read_text()
    if func_name:
        func_asm = extract_function_asm(text, func_name)
        if not func_asm.strip():
            func_asm = text   # named function not found — fall back to whole file
    else:
        func_asm = text       # None → whole-file mode
    return analyze_asm_arm(func_asm) if asm_arch == "arm" else analyze_asm_x86(func_asm)


# ---------------------------------------------------------------------------
# IR-level analysis (.ll text files)
# ---------------------------------------------------------------------------

_IR_SKIP_PREFIXES = (
    ";", "!", "}", "source_filename", "target datalayout",
    "target triple", "define ", "declare ", "attributes ",
    "module asm",
)

# Operand patterns for load/store in LLVM IR text format.
# Use [^\s,)]+ to stop at comma/whitespace so trailing ", align N" is excluded.
_LOAD_PTR  = re.compile(r'=\s*load\s+\S.*?,\s*ptr\s+(%[^\s,)]+)')
_STORE_PTR = re.compile(r'^\s*store\s+.*?,\s*ptr\s+(%[^\s,)]+)')
_ALLOCA_NAME = re.compile(r'(%\S+)\s*=\s*alloca\b')


def _count_live_allocas(fn_lines: list[str]) -> tuple[int, int]:
    """Return (total_allocas, live_allocas) for a single function body.

    A live alloca is one whose name appears as a pointer operand in at
    least one load or store within the same function.  Dead allocas are
    kept by cb-alloc to preserve sequential %N numbering, so they still
    appear as instructions but no longer contribute to register pressure.
    """
    allocas: dict[str, bool] = {}   # name → referenced-by-load/store
    refs: set[str] = set()

    for line in fn_lines:
        m = _ALLOCA_NAME.search(line)
        if m:
            allocas.setdefault(m.group(1), False)
            continue
        m2 = _LOAD_PTR.search(line) or _STORE_PTR.search(line)
        if m2:
            refs.add(m2.group(1))

    for name in allocas:
        if name in refs:
            allocas[name] = True

    total = len(allocas)
    live  = sum(v for v in allocas.values())
    return total, live


def analyze_ir_ll(ll_path: "Path | None") -> dict:
    """Count IR-level metrics from a LLVM .ll text file.

    Returns a dict with keys:
        ir_instrs      — total instruction count (indented lines)
        ir_allocas     — total alloca instructions (including dead ones)
        ir_live_slots  — alloca slots with at least one load/store reference
                         (= effective register pressure); cb-alloc reduces this
        ir_loads       — number of load instructions
        ir_stores      — number of store instructions
    All values are None when the file is absent or unreadable.
    """
    empty: dict = {"ir_instrs": None, "ir_allocas": None, "ir_live_slots": None,
                   "ir_loads": None, "ir_stores": None}
    if ll_path is None or not Path(ll_path).exists():
        return empty
    try:
        text = Path(ll_path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return empty

    ir_instrs = ir_allocas = ir_loads = ir_stores = 0
    ir_live_slots = 0

    # Split into per-function chunks for scope-aware live-alloca counting.
    fn_lines: list[str] = []
    in_fn = False

    for line in text.splitlines():
        stripped = line.strip()

        # Track function boundaries.
        if stripped.startswith("define "):
            in_fn = True
            fn_lines = []
            continue
        if stripped == "}" and in_fn:
            total, live = _count_live_allocas(fn_lines)
            ir_allocas    += total
            ir_live_slots += live
            in_fn = False
            fn_lines = []
            continue
        if in_fn:
            fn_lines.append(line)

        # Count all instruction lines (indented, not labels/metadata).
        if not stripped:
            continue
        if stripped.startswith(_IR_SKIP_PREFIXES):
            continue
        if stripped.endswith(":") and " " not in stripped.rstrip(":"):
            continue
        if not (line.startswith(" ") or line.startswith("\t")):
            continue

        ir_instrs += 1
        if "= load " in stripped:
            ir_loads += 1
        elif stripped.startswith("store "):
            ir_stores += 1

    return {"ir_instrs": ir_instrs, "ir_allocas": ir_allocas,
            "ir_live_slots": ir_live_slots,
            "ir_loads": ir_loads, "ir_stores": ir_stores}
