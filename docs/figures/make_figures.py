# Generates the README figures: python make_figures.py <output folder>. Every value drawn was printed by running src/.
import math, os, sys

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)

INK, MUTED, PANEL, LINE = "#222", "#666", "#F7F8F9", "#9AA0A6"
PURPLE, TEAL, ORANGE, GREEN = "#7B5EA7", "#1E9E95", "#E8762C", "#3FA34D"
FONT = "Inter,Helvetica,Arial,sans-serif"
MONO = "Consolas,Menlo,monospace"


class Svg:
    def __init__(self, w, h):
        self.w, self.h, self.parts = w, h, []

    def add(self, s):
        self.parts.append(s)

    def rect(self, x, y, w, h, fill=PANEL, stroke="none", rx=6, sw=1):
        self.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')

    def text(self, x, y, s, size=13, fill=INK, anchor="start", weight=400, family=None):
        fam = f' font-family="{family}"' if family else ""
        s = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        self.add(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" font-weight="{weight}"{fam}>{s}</text>')

    def line(self, x1, y1, x2, y2, stroke=LINE, sw=1.5, dash=None):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{stroke}" stroke-width="{sw}"{d} stroke-linecap="round"/>')

    def path(self, d, stroke=LINE, sw=1.5, fill="none", dash=None, marker=False):
        ds = f' stroke-dasharray="{dash}"' if dash else ""
        mk = ' marker-end="url(#arrow)"' if marker else ""
        self.add(f'<path d="{d}" stroke="{stroke}" stroke-width="{sw}" fill="{fill}"{ds}{mk}/>')

    def node(self, x, y, label, fill="#fff", stroke=INK, r=15, color=INK, size=13):
        self.add(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{fill}" stroke="{stroke}" stroke-width="1.5"/>')
        self.text(x, y + size * 0.36, label, size=size, fill=color, anchor="middle", weight=600)

    def badge(self, x, y, label, fill):
        self.add(f'<circle cx="{x}" cy="{y}" r="9" fill="{fill}"/>')
        self.text(x, y + 4, label, size=11, fill="#fff", anchor="middle", weight=700)

    def arrow(self, x1, y1, x2, y2, stroke=INK, sw=1.5):
        self.add(f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{stroke}" stroke-width="{sw}" marker-end="url(#arrow)"/>')

    def save(self, name):
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.w} {self.h}" '
                f'width="{self.w}" height="{self.h}" font-family="{FONT}">'
                '<defs><marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" '
                'markerHeight="7" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#222"/>'
                '</marker></defs>'
                f'<rect width="{self.w}" height="{self.h}" fill="#fff"/>')
        with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(head + "\n" + "\n".join(self.parts) + "\n</svg>\n")


def weight_label(s, x, y, w, color):
    s.add(f'<rect x="{x - 9}" y="{y - 10}" width="18" height="17" rx="3" fill="#fff"/>')
    s.text(x, y + 3, str(w), size=12, fill=color, anchor="middle", weight=700)


# ---------------------------------------------------------------- optimistic coloring
def optimistic_coloring():
    # Graph, push order and colors printed by cb::simplify_and_push / select_and_assign, k = 3.
    s = Svg(680, 490)
    heading(s, "Optimistic coloring, a case where it helps", "Briggs optimistic coloring with k = 3 colors.")
    in_out(s, "7 nodes, 3 registers", "a register for every node, no spills")
    pos = {1: (-55, -65), 2: (25, -65), 5: (-55, 55), 6: (25, 55), 4: (100, -5), 0: (-15, 125), 3: (-100, 125)}
    edges = [(0, 3), (0, 5), (0, 6), (1, 4), (1, 5), (1, 6), (2, 4), (2, 5), (2, 6), (4, 5), (4, 6)]
    colors = {0: 1, 1: 1, 2: 1, 3: 0, 4: 2, 5: 0, 6: 0}  # select_and_assign: 1 1 1 0 2 0 0
    cx, cy = 190, 190

    x = 20
    for c in range(3):
        s.add(f'<circle cx="{x + 6}" cy="76" r="6" fill="{REG[c]}"/>')
        s.text(x + 16, 80, f"r{c}", size=12, fill=MUTED)
        x += 50
    for u, v in edges:
        (x1, y1), (x2, y2) = pos[u], pos[v]
        s.line(cx + x1, cy + y1, cx + x2, cy + y2, stroke=INK, sw=1.3)
    x4, y4 = cx + pos[4][0], cy + pos[4][1]
    s.add(f'<circle cx="{x4}" cy="{y4}" r="22" fill="none" stroke="{ORANGE}" stroke-width="2.5"/>')
    for n, (x, y) in pos.items():
        c = REG[colors[n]]
        s.node(cx + x, cy + y, str(n), fill=c, stroke=c, color="#fff")
    s.text(x4 - 30, y4 + 44, "pushed optimistically,", size=11, fill=ORANGE, weight=600)
    s.text(x4 - 30, y4 + 60, "still got r2", size=11, fill=ORANGE, weight=600)

    s.text(400, 138, "Push order", size=13, weight=700)
    stack = [(6, ""), (5, ""), (2, ""), (1, ""), (4, "stuck: pushed anyway"), (0, ""), (3, "")]  # top to bottom
    for i, (n, note) in enumerate(stack):
        y = 150 + i * 30
        cand = bool(note)
        s.rect(400, y, 50, 24, fill="#fff", stroke=ORANGE if cand else LINE, rx=4, sw=2 if cand else 1)
        s.text(425, y + 17, str(n), anchor="middle", weight=600, fill=ORANGE if cand else INK)
        if note:
            s.text(460, y + 17, note, size=11, fill=ORANGE, weight=600)
    s.text(460, 167, "top, popped first", size=11, fill=MUTED)
    s.text(460, 347, "pushed first", size=11, fill=MUTED)

    s.text(20, 400, "3 has 1 neighbor and then 0 has 2, so both simplify. Every node left has at least 3, so Chaitin's", size=12)
    s.text(20, 418, "allocator would spill 4. Briggs pushes it anyway, and 1, 2, 5, 6 then simplify. When 4 is popped,", size=12)
    s.text(20, 436, "its neighbors use only 2 registers, so it gets the third.", size=12)
    s.text(20, 460, "Every node gets a register. Nothing spills.", size=12, weight=700, fill=GREEN)
    end_shift(s)
    s.save("optimistic_coloring.svg")


# ---------------------------------------------------------------- agu comparison
def agu_comparison():
    # The walkthrough's loop body (B2) on three kinds of address hardware.
    seq = "cdbabbdb"
    first, greedy = "abcd", "abdc"

    def moves(layout):
        pos = {v: k for k, v in enumerate(layout)}
        return [pos[seq[k + 1]] - pos[seq[k]] for k in range(len(seq) - 1)]

    def dsp(layout):
        # One access per line; a one-slot step rides along, a longer one needs ADAR or SBAR.
        out, d = [("setup", f"LDAR AR, &{seq[0]}")], moves(layout) + [0]
        for k, v in enumerate(seq):
            out.append(("acc", v, "*(AR)" + {1: "+", -1: "-"}.get(d[k], "")))
            if abs(d[k]) > 1:
                out.append(("fix", f"{'ADAR' if d[k] > 0 else 'SBAR'} AR, {abs(d[k])}"))
        return out

    def classical(layout):
        # No post-modify: every change of address is its own instruction.
        out, d = [("setup", f"LDAR AR, &{seq[0]}")], moves(layout) + [0]
        for k, v in enumerate(seq):
            out.append(("acc", v, "*(AR)"))
            if d[k]:
                out.append(("fix", f"{'ADAR' if d[k] > 0 else 'SBAR'} AR, {abs(d[k])}"))
        return out

    def running(cost_of_move, layout):
        total, out = 0, [0]
        for m in moves(layout):
            total += cost_of_move(m)
            out.append(total)
        return out

    run_classical = running(lambda m: m != 0, greedy)
    run_first = running(lambda m: abs(m) > 1, first)
    run_greedy = running(lambda m: abs(m) > 1, greedy)
    assert run_classical[-1] == 6 and run_classical == running(lambda m: m != 0, first)  # layout does not matter
    assert run_first[-1] == 3 and run_greedy[-1] == 0  # the B2 share of walkthrough figure 13

    pos_greedy = {v: k for k, v in enumerate(greedy)}
    columns = [
        ("Workstation CPU", "offset inside each instruction", [("acc", v, f"[SP+{pos_greedy[v]}]") for v in seq],
         "0 extra, any layout", GREEN),
        ("Classical address register", "no auto-increment", classical(greedy), "6 extra, any layout", PURPLE),
        ("DSP with auto-increment", "first use: a b c d", dsp(first), "3 extra", ORANGE),
        ("DSP with auto-increment", "greedy: a b d c", dsp(greedy), "0 extra", TEAL),
    ]

    s = Svg(900, 700)
    heading(s, "Reaching memory on three kinds of hardware",
            "The walkthrough's loop body, accesses c d b a b b d b. Highlighted lines are extra address instructions.")
    pw, lh, top = 205, 16, 70
    for i, (title, sub, lines, total, color) in enumerate(columns):
        x = 20 + i * (pw + 10)
        s.rect(x, top, pw, 330)
        s.rect(x, top, pw, 4, fill=color, rx=2)
        s.text(x + 12, top + 24, title, size=13, weight=700)
        s.text(x + 12, top + 42, sub, size=11, fill=MUTED)
        for k, line in enumerate(lines):
            y = top + 66 + k * lh
            if line[0] == "setup":
                s.text(x + 12, y, line[1], size=11, fill=MUTED, family=MONO)
            elif line[0] == "fix":
                s.rect(x + 30, y - 12, 92, 15, fill="#FDEBDD", rx=3)
                s.text(x + 34, y, line[1], size=11, fill=ORANGE, weight=700, family=MONO)
            else:
                s.text(x + 18, y, line[1], size=11, fill=ORANGE, weight=700, family=MONO)
                s.text(x + 34, y, line[2], size=11, family=MONO)
        s.text(x + 12, top + 316, total, size=13, weight=700)

    # Running total of extra address instructions, one step per access.
    cx0, cx1, cy0, cy1 = 120, 560, 470, 610  # plot box; y grows down
    s.text(20, 440, "Extra address instructions so far", size=13, weight=700)
    xs = [cx0 + k * (cx1 - cx0) / (len(seq) - 1) for k in range(len(seq))]
    ys = lambda v: cy1 - v * (cy1 - cy0) / 6
    for v in (0, 2, 4, 6):
        s.line(cx0, ys(v), cx1, ys(v), stroke="#E3E5E8", sw=1)
        s.text(cx0 - 10, ys(v) + 4, str(v), size=11, fill=MUTED, anchor="end")
    for k, v in enumerate(seq):
        s.text(xs[k], cy1 + 20, v, size=12, fill=ORANGE, weight=700, anchor="middle", family=MONO)
    s.text(cx0 - 24, cy1 + 20, "access", size=11, fill=MUTED, anchor="end")

    def step_line(run, color):
        d = f"M{xs[0]},{ys(run[0])}"
        for k in range(1, len(run)):
            d += f" H{xs[k]} V{ys(run[k])}"
        s.path(d, stroke=color, sw=2)

    step_line(run_classical, PURPLE)
    step_line(run_first, ORANGE)
    step_line(run_greedy, TEAL)
    s.line(xs[0], ys(0) + 5, xs[-1], ys(0) + 5, stroke=GREEN, sw=2, dash="6 4")  # workstation, also 0
    lx = cx1 + 18
    labels = [(ys(6), PURPLE, "6", "classical address register"), (ys(3), ORANGE, "3", "DSP, first-use layout"),
              (ys(0) - 9, TEAL, "0", "DSP, greedy layout"), (ys(0) + 11, GREEN, "0", "workstation CPU, any layout")]
    for y, color, n, text in labels:
        s.line(lx, y, lx + 14, y, stroke=color, sw=3)
        s.text(lx + 22, y + 4, n, size=12, weight=700)
        s.text(lx + 36, y + 4, text, size=12)

    s.text(20, 662, "One pass of the loop body. Over its 8 passes that is 48, 24 and 0 extra instructions, not counting the jump", size=12, fill=MUTED)
    s.text(20, 680, "back to the loop head (walkthrough step 13). The workstation CPU needs none, but every access carries an offset.", size=12, fill=MUTED)
    s.save("agu_comparison.svg")


# ---------------------------------------------------------------- pipeline
def pipeline():
    s = Svg(840, 440)
    layers = [("src/ir", PURPLE), ("src/algorithms", TEAL), ("src/model", ORANGE), ("src/pipeline", MUTED)]
    x = 20
    for name, color in layers:
        s.rect(x, 16, 12, 12, fill=color, rx=2)
        s.text(x + 18, 27, name, size=12, fill=MUTED, family=MONO)
        x += 18 + 7.2 * len(name) + 36

    W, H, GAP, X0 = 186, 84, 24, 20
    rows = [
        [("1", "Read", "ir::read_*", ".c via clang -O0, or .ir", PURPLE),
         ("2", "Basic blocks, CFG", "ir::basic_blocks", "blocks and their edges", PURPLE),
         ("3", "Liveness", "ir::liveness", "live in and out, per line", PURPLE),
         ("4", "Webs, interference", "ir::webs", "which webs live together", PURPLE)],
        [("5", "Coalescing", "irc::coalesce_pairs", "merge copy-related webs", TEAL),
         ("6", "Register allocation", "cb::select_and_assign", "Briggs coloring, k = G", TEAL),
         ("7", "Access sequence", "pipeline::run", "per block, memory vars", MUTED),
         ("8", "Access graph", "mwpc::build_access_graph", "weight = adjacent accesses", TEAL)],
        [("9", "Greedy path cover", "mwpc::solve", "Liao, L&M tie-break", TEAL),
         ("10", "Cost and check", "agu::soa_cost", "vs brute-force optimum", ORANGE)],
    ]
    ys = [52, 182, 312]
    for r, row in enumerate(rows):
        y = ys[r]
        for c, (num, title, fn, out, color) in enumerate(row):
            x = X0 + c * (W + GAP)
            s.rect(x, y, W, H, fill=PANEL)
            s.rect(x, y, 5, H, fill=color, rx=2)
            s.badge(x + 22, y + 20, num, color)
            s.text(x + 38, y + 25, title, size=13, weight=700)
            s.text(x + 16, y + 50, fn, size=11, fill=INK, family=MONO)
            s.text(x + 16, y + 70, out, size=11, fill=MUTED)
            if c + 1 < len(row):
                s.arrow(x + W + 3, y + H / 2, x + W + GAP - 4, y + H / 2)
        if r + 1 < len(rows):
            # carry the flow from the end of this row to the start of the next
            xe = X0 + (len(row) - 1) * (W + GAP) + W / 2
            xs = X0 + W / 2
            y1, y2 = y + H + 4, ys[r + 1] - 4
            ym = (y1 + y2) / 2
            s.path(f"M{xe},{y1} L{xe},{ym} L{xs},{ym} L{xs},{y2}", stroke=INK, marker=True)

    # Sethi-Ullman sits beside the flow: implemented and tested, but not a stage.
    x, y = X0 + 2 * (W + GAP) + 20, ys[2]
    s.rect(x, y, 2 * W + GAP - 20, H, fill="#fff", stroke="none")
    s.add(f'<rect x="{x}" y="{y}" width="{2 * W + GAP - 20}" height="{H}" rx="6" fill="none" stroke="{LINE}" stroke-width="1.5" stroke-dasharray="5 4"/>')
    s.text(x + 16, y + 25, "Sethi-Ullman ordering", size=13, weight=700, fill=MUTED)
    s.text(x + 16, y + 50, "su::su_label, su::flip_commutative", size=11, fill=MUTED, family=MONO)
    s.text(x + 16, y + 70, "implemented and tested, not run (see below)", size=11, fill=MUTED)
    s.text(X0, 424, "Steps 5 and 6 run only when G > 0. With G = 0, every variable stays in memory.",
           size=11, fill=MUTED)
    s.save("pipeline.svg")

# ---------------------------------------------------------------- walkthrough
# examples/walkthrough.ir at G = 3, one figure per stage. Values come from
# agu-opt -G 3 and from a scratch program calling src/ directly;
# tests/test_pipeline.cpp and tests/test_sethi_ullman.cpp pin them.
PROGRAM = ["assign, a, 1,", "assign, b, 2,", "assign, c, 3,", "assign, d, 4,", "assign, i, 0,", "Loop:",
           "mult, t, c, d,", "assign, u, t,", "add, p, b, a,", "mult, d, b, b,", "mult, b, u, p,",
           "add, i, i, 1,", "brlt, i, 8, Loop,", "return, , ,"]
SPANS = {1: (0, 4), 2: (6, 12), 3: (13, 13)}  # block: first and last line
LIVE_IN = ["", "a", "ab", "abc", "abcd", "", "abcdi", "abcit", "abciu", "abcipu", "acdipu", "abcdi", "abcdi", ""]
WEBS = [("a1", [0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12]), ("b1", [1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12]),
        ("c1", [2, 3, 4, 6, 7, 8, 9, 10, 11, 12]), ("d1", [3, 4, 6, 9, 10, 11, 12]),
        ("i1", [4, 6, 7, 8, 9, 10, 11, 12]), ("t1", [6, 7]), ("u1", [7, 8, 9, 10]), ("p1", [8, 9, 10])]
DEFS = {"a1": [0], "b1": [1, 10], "c1": [2], "d1": [3, 9], "i1": [4, 11], "t1": [6], "u1": [7], "p1": [8]}
INTERFERENCE = ("a1-b1 a1-c1 a1-d1 a1-i1 a1-p1 a1-t1 a1-u1 b1-c1 b1-d1 b1-i1 b1-p1 b1-t1 b1-u1 c1-d1 "
                "c1-i1 c1-p1 c1-t1 c1-u1 d1-i1 d1-p1 d1-u1 i1-p1 i1-t1 i1-u1 p1-u1").split()
REG = [TEAL, PURPLE, GREEN]  # r0, r1, r2
REG_OF = {"i": 2, "t": 1, "u": 1, "p": 0}  # variables kept in registers
MEMORY = "abcd"
ACCESS_GRAPH = [("a", "b", 3), ("b", "d", 3), ("c", "d", 2), ("b", "c", 1)]
LH = 22
CW = 7.2  # width of one monospace character at size 13


def heading(s, title, sub):
    s.text(20, 32, title, size=15, weight=700)
    s.text(20, 52, sub, size=12, fill=MUTED)


def in_out(s, text_in, text_out):
    # Names what the step consumes and produces, then shifts the body down to make room.
    s.text(20, 76, "In", size=12, weight=700, fill=PURPLE)
    s.text(40, 76, text_in, size=12)
    x = 40 + 5.8 * len(text_in) + 28
    s.text(x, 76, "Out", size=12, weight=700, fill=GREEN)
    s.text(x + 28, 76, text_out, size=12)
    s.add('<g transform="translate(0,26)">')


def end_shift(s):
    s.add("</g>")


def frame(s, y, h, sub_before="", sub_after="", gap=44):
    # Two panels, Before and After, with an arrow between them.
    pw = (s.w - 40 - gap) / 2
    xb, xa = 20, 20 + pw + gap
    for x, title, sub, color in ((xb, "Before", sub_before, MUTED), (xa, "After", sub_after, GREEN)):
        s.rect(x, y, pw, h)
        s.text(x + 14, y + 24, title, size=14, weight=700, fill=color)
        if sub:
            s.text(x + 14 + 9 * len(title) + 14, y + 24, sub, size=12, fill=MUTED)
    s.arrow(xb + pw + 8, y + h / 2, xa - 8, y + h / 2, sw=2)
    return xb, xa, pw


def changed(s, y, text):
    s.text(20, y, "What changed:", size=12, weight=700, fill=GREEN)
    s.text(112, y, text, size=12)


def ring(cx, cy, r, names):
    pos = {}
    for k, name in enumerate(names):
        a = -math.pi / 2 + 2 * math.pi * k / len(names)
        pos[name] = (cx + r * math.cos(a), cy + r * math.sin(a))
    return pos


def walk_blocks():
    s = Svg(560, 466)
    heading(s, "1. Basic blocks", "A block starts at the entry, at a label, or after a branch.")
    in_out(s, "three-address code", "3 basic blocks")
    y0 = 92
    notes = {1: ["Starts at the entry."], 2: ["Starts at the label Loop", "and ends at the branch."],
             3: ["Starts after the branch."]}
    for b, (lo, hi) in SPANS.items():
        top = y0 + lo * LH - 16
        h = (hi - lo + 1) * LH + 2
        s.rect(64, top, 230, h, fill=PANEL)
        s.rect(64, top, 5, h, fill=PURPLE, rx=2)
        mid = top + h / 2
        s.text(28, mid + 5, f"B{b}", size=13, fill=PURPLE, weight=700)
        for k, note in enumerate(notes[b]):
            s.text(316, mid + 4 + 16 * k - 8 * (len(notes[b]) - 1), note, size=12, fill=MUTED)
    for k, line in enumerate(PROGRAM):
        y = y0 + k * LH
        s.text(98, y, str(k), size=12, fill=MUTED, anchor="end", family=MONO)
        s.text(110, y, line, size=13, fill=MUTED if line.endswith(":") else INK, family=MONO)
    s.text(20, 424, "Line numbers are the ones agu-opt prints, counting from 0.", size=11, fill=MUTED)
    end_shift(s)
    s.save("walk_01_blocks.svg")


def walk_cfg():
    s = Svg(560, 546)
    heading(s, "2. Control-flow graph", "An edge for every way control can leave a block.")
    in_out(s, "the 3 blocks", "3 control-flow edges")
    bx, bw, step = 120, 220, 17
    tops, y = {}, 78
    for b, (lo, hi) in SPANS.items():
        h = 34 + (hi - lo + 1) * step
        tops[b] = (y, h)
        s.rect(bx, y, bw, h, fill=PANEL)
        s.rect(bx, y, 5, h, fill=PURPLE, rx=2)
        s.text(bx + 16, y + 22, f"B{b}", size=13, fill=PURPLE, weight=700)
        for k in range(lo, hi + 1):
            s.text(bx + 16, y + 42 + (k - lo) * step, PROGRAM[k], size=12, family=MONO)
        y += h + 48
    cx = bx + bw / 2
    for b, label in ((1, "falls through"), (2, "brlt not taken")):
        y1 = tops[b][0] + tops[b][1]
        y2 = tops[b + 1][0]
        s.arrow(cx, y1 + 3, cx, y2 - 4)
        s.text(cx + 12, (y1 + y2) / 2 + 4, label, size=12, fill=MUTED)
    y2, h2 = tops[2]
    x = bx + bw
    s.path(f"M{x + 2},{y2 + h2 - 24} C{x + 80},{y2 + h2 - 24} {x + 80},{y2 + 24} {x + 4},{y2 + 24}",
           stroke=INK, marker=True)
    s.text(x + 66, y2 + h2 / 2 - 4, "brlt taken", size=12, fill=MUTED)
    s.text(x + 66, y2 + h2 / 2 + 12, "(i < 8)", size=12, fill=MUTED)
    end_shift(s)
    s.save("walk_02_cfg.svg")


def walk_liveness():
    names = "abcditup"
    s = Svg(540, 496)
    heading(s, "3. Liveness", "Variables live on entry to each line, solved to a fixed point.")
    in_out(s, "the control-flow graph", "IN and OUT sets for every line")
    x0, y0, cw = 206, 104, 30
    for j, v in enumerate(names):
        s.text(x0 + j * cw, 82, v, size=13, weight=700, anchor="middle", family=MONO)
    s.text(x0 + 8 * cw + 18, 82, "live", size=12, weight=700, anchor="middle")
    for k, line in enumerate(PROGRAM):
        y = y0 + k * LH
        live = LIVE_IN[k]
        if len(live) == 6:
            s.rect(20, y - 15, 500, LH, fill="#FDEBDD", rx=3)
        s.text(38, y, str(k), size=12, fill=MUTED, anchor="end", family=MONO)
        s.text(48, y, line, size=12, fill=MUTED if line.endswith(":") else INK, family=MONO)
        for j, v in enumerate(names):
            if v in live:
                s.add(f'<circle cx="{x0 + j * cw}" cy="{y - 4}" r="6" fill="{PURPLE}"/>')
        if not line.endswith(":"):
            s.text(x0 + 8 * cw + 18, y, str(len(live)), size=12, anchor="middle", weight=700 if len(live) == 6 else 400)
    s.text(20, 434, "Six variables are live on entry to lines 9 and 10, twice the G = 3 registers,", size=12, fill=MUTED)
    s.text(20, 452, "so some must live in memory.", size=12, fill=MUTED)
    end_shift(s)
    s.save("walk_03_liveness.svg")


def walk_webs():
    s = Svg(560, 426)
    heading(s, "4. Webs", "A web joins the definitions and uses of a variable that reach each other.")
    in_out(s, "the live sets", "8 webs")
    x0, y0, cw, rh = 70, 104, 32, 28
    s.rect(x0 + 5 * cw, 70, cw, y0 + len(WEBS) * rh - 74, fill=PANEL, rx=0)
    for k in range(14):
        s.text(x0 + k * cw + cw / 2, 86, "L" if k == 5 else str(k), size=11, fill=MUTED, anchor="middle", family=MONO)
    for r, (name, lines) in enumerate(WEBS):
        y = y0 + r * rh
        s.text(x0 - 12, y + 12, name, size=13, weight=700, anchor="end", family=MONO)
        for k in lines:
            fill = PURPLE if k in DEFS[name] else "#D9CFEA"
            s.rect(x0 + k * cw, y, cw, 16, fill=fill, rx=0)
    y = y0 + len(WEBS) * rh + 12
    s.rect(x0, y, 14, 12, fill=PURPLE, rx=0)
    s.text(x0 + 20, y + 11, "defined", size=12, fill=MUTED)
    s.rect(x0 + 90, y, 14, 12, fill="#D9CFEA", rx=0)
    s.text(x0 + 110, y + 11, "live", size=12, fill=MUTED)
    s.text(x0 + 160, y + 11, "L = the label line, never live", size=12, fill=MUTED)
    s.text(20, y + 40, "b, d and i are each defined twice. Both definitions reach the same uses around", size=12, fill=MUTED)
    s.text(20, y + 58, "the loop, so each variable forms one web.", size=12, fill=MUTED)
    end_shift(s)
    s.save("walk_04_webs.svg")


def walk_interference():
    s = Svg(620, 416)
    heading(s, "5. Interference", "Two webs interfere when they are live in the same IN or OUT set.")
    in_out(s, "the 8 webs", "25 interference edges")
    pos = ring(190, 222, 120, [w for w, _ in WEBS])
    for e in INTERFERENCE:
        u, v = e.split("-")
        s.line(*pos[u], *pos[v], stroke=LINE, sw=1.2)
    for name, (x, y) in pos.items():
        s.node(x, y, name, r=17, size=12)
    x = 360
    s.text(x, 140, "25 edges among 8 webs.", size=13, weight=700)
    s.text(x, 170, "Only three pairs never meet:", size=12, fill=MUTED)
    s.text(x, 190, "t1-d1, t1-u1, t1-p1", size=12, family=MONO)
    s.text(x, 222, "t1 and u1 never live together,", size=12, fill=MUTED)
    s.text(x, 240, "so the copy u = t can be merged.", size=12, fill=MUTED)
    end_shift(s)
    s.save("walk_05_interference.svg")


def code_lines(s, x, y, lines, struck=(), size=12, step=20, colors=None):
    # Numbered code; struck lines get a line through them.
    for k, (num, line) in enumerate(lines):
        yy = y + k * step
        s.text(x + 16, yy, str(num), size=11, fill=MUTED, anchor="end", family=MONO)
        if colors:
            xx = x + 24
            for t in [t.strip() for t in line.split(",")][:-1]:
                fill = colors(t) if num not in struck else MUTED
                s.text(xx, yy, t + ",", size=size, fill=fill, weight=700 if fill not in (INK, MUTED) else 400, family=MONO)
                xx += 6.6 * (len(t) + 2)
        else:
            s.text(x + 24, yy, line, size=size, fill=MUTED if num in struck else INK, family=MONO)
        if num in struck:
            s.line(x + 22, yy - 4, x + 26 + 6.6 * len(line), yy - 4, stroke=ORANGE, sw=2)


def walk_coalescing():
    s = Svg(880, 500)
    heading(s, "6. Coalescing", "Merge the two ends of a copy into one node when that cannot cause a spill.")
    xb, xa, pw = frame(s, 70, 300, "8 webs, one copy", "7 nodes, no copy")
    webs = [w for w, _ in WEBS]
    pos = ring(xb + 125, 230, 95, webs)
    for e in INTERFERENCE:
        u, v = e.split("-")
        s.line(*pos[u], *pos[v], stroke=LINE, sw=1)
    s.line(*pos["t1"], *pos["u1"], stroke=PURPLE, sw=2.5, dash="6 4")
    for name, (x, y) in pos.items():
        hot = name in ("t1", "u1")
        s.node(x, y, name, fill=PURPLE if hot else "#fff", stroke=PURPLE if hot else INK,
               color="#fff" if hot else INK, r=16, size=11)
    code_lines(s, xb + 250, 190, [(6, "mult, t, c, d,"), (7, "assign, u, t,"), (8, "add, p, b, a,")])
    s.text(xb + 250, 270, "Line 7 copies t", size=11, fill=PURPLE, weight=600)
    s.text(xb + 250, 286, "into u (dashed).", size=11, fill=PURPLE, weight=600)

    classes = ["a1", "b1", "c1", "d1", "i1", "t1u1", "p1"]
    pos = ring(xa + 125, 230, 95, classes)
    for i, a in enumerate(classes):
        for b in classes[i + 1:]:
            s.line(*pos[a], *pos[b], stroke=LINE, sw=1)
    for name, (x, y) in pos.items():
        hot = name == "t1u1"
        s.node(x, y, name, fill=PURPLE if hot else "#fff", stroke=PURPLE if hot else INK,
               color="#fff" if hot else INK, r=21 if hot else 16, size=11)
    code_lines(s, xa + 250, 190, [(6, "mult, t, c, d,"), (7, "assign, u, t,"), (8, "add, p, b, a,")], struck=(7,))
    s.text(xa + 250, 270, "t and u share one", size=11, fill=PURPLE, weight=600)
    s.text(xa + 250, 286, "register: no copy.", size=11, fill=PURPLE, weight=600)

    s.text(20, 400, "Briggs's test", size=12, weight=700)
    s.text(120, 400, "The merged node would have 6 neighbors of degree ≥ 3; the test allows fewer than 3.", size=12)
    s.text(720, 400, "Refuse", size=12, weight=700, fill=ORANGE)
    s.text(20, 422, "George's test", size=12, weight=700)
    s.text(120, 422, "Every neighbor of t1 (a1 b1 c1 i1) already interferes with u1.", size=12)
    s.text(720, 422, "Merge t1 into u1", size=12, weight=700, fill=GREEN)
    s.text(120, 444, "(Merging the other way fails: d1 and p1 do not touch t1.)", size=12, fill=MUTED)
    changed(s, 478, "t1 and u1 became one node, t1u1, and the copy on line 7 is gone.")
    s.save("walk_06_coalescing.svg")


def rewrite(line):
    # The instruction with every register-allocated variable renamed to its register.
    toks = [t.strip() for t in line.split(",")]
    return ", ".join(f"r{REG_OF[t]}" if t in REG_OF else t for t in toks[:-1]) + ","


def walk_allocation():
    s = Svg(780, 490)
    heading(s, "7. Register allocation", "Briggs optimistic coloring with k = G = 3 colors.")
    in_out(s, "7 nodes, 3 registers", "a register or a memory slot for each")
    classes = ["a1", "b1", "c1", "d1", "i1", "t1u1", "p1"]
    color = {"a1": -1, "b1": -1, "c1": -1, "d1": -1, "i1": 2, "t1u1": 1, "p1": 0}
    x = 20
    for c in range(3):
        s.add(f'<circle cx="{x + 6}" cy="76" r="6" fill="{REG[c]}"/>')
        s.text(x + 16, 80, f"r{c}", size=12, fill=MUTED)
        x += 50
    s.add(f'<circle cx="{x + 6}" cy="76" r="6" fill="#fff" stroke="{ORANGE}" stroke-width="1.5"/>')
    s.text(x + 16, 80, "spilled, stays in memory", size=12, fill=MUTED)

    pos = ring(170, 222, 105, classes)
    for i, a in enumerate(classes):
        for b in classes[i + 1:]:
            s.line(*pos[a], *pos[b], stroke=LINE, sw=1)  # every class touches every other
    for name, (px, py) in pos.items():
        c, r = color[name], 21 if len(name) > 2 else 16
        if c < 0:
            s.node(px, py, name, fill="#fff", stroke=ORANGE, color=ORANGE, r=r, size=11)
        else:
            s.node(px, py, name, fill=REG[c], stroke=REG[c], color="#fff", r=r, size=11)

    renamed = [(k, rewrite(PROGRAM[k])) for k in range(6, 13)]
    assert [l for k, l in renamed if k != 7] == ["mult, r1, c, d,", "add, r0, b, a,", "mult, d, b, b,",
                                                "mult, b, r1, r0,", "add, r2, r2, 1,", "brlt, r2, 8, Loop,"]

    def reg_color(t):
        if t.startswith("r") and t[1:].isdigit():
            return REG[int(t[1:])]
        return ORANGE if t in MEMORY else INK

    s.text(380, 118, "The loop with registers", size=13, weight=700)
    code_lines(s, 380, 146, renamed, struck=(7,), colors=reg_color)
    s.text(404, 300, "Line 7 was removed by coalescing.", size=11, fill=MUTED)

    s.text(20, 372, "Every node touches all 6 others, so none has fewer than 3 neighbors. Briggs pushes a1, b1, c1, d1", size=12)
    s.text(20, 390, "optimistically, and then i1, t1u1 and p1 simplify. Popping colors p1, t1u1 and i1. a1 to d1 find all", size=12)
    s.text(20, 408, "3 registers taken and spill.", size=12)
    s.text(20, 436, "t, u, p and i live in registers. a, b, c and d stay in memory for offset assignment.", size=12, weight=700)
    end_shift(s)
    s.save("walk_07_allocation.svg")


def walk_sethi_ullman():
    s = Svg(640, 450)
    heading(s, "8. Sethi-Ullman ordering (not run by the pipeline)", "b = u * p, where p = b + a is used once and folds into the tree.")

    def tree(cx, left_first):
        root, l, r = (cx, 134), (cx - 70, 204), (cx + 70, 204)
        plus, leaf_u = (l, r) if left_first else (r, l)
        b, a = (plus[0] - 40, 272), (plus[0] + 40, 272)
        for p, q in ((root, l), (root, r), (plus, b), (plus, a)):
            s.line(*p, *q, stroke=INK)
        labels = {True: (1, 1, 1, 0, 0), False: (2, 1, 1, 0, 1)}[left_first]  # *, +, b, a, u
        for (x, y), name, lab in ((root, "*", labels[0]), (plus, "+", labels[1]), (b, "b", labels[2]),
                                  (a, "a", labels[3]), (leaf_u, "u", labels[4])):
            s.node(x, y, name, r=16)
            s.badge(x + 20, y - 14, str(lab), TEAL)

    s.rect(16, 70, 290, 236)
    s.text(30, 92, "Before", size=14, weight=700, fill=MUTED)
    s.text(90, 92, "needs 2 registers", size=12, fill=MUTED)
    tree(161, False)
    s.rect(334, 70, 290, 236)
    s.text(348, 92, "After", size=14, weight=700, fill=GREEN)
    s.text(398, 92, "one swap, needs 1", size=12, fill=MUTED)
    s.arrow(309, 188, 331, 188, sw=2)
    tree(479, True)
    s.text(20, 330, "Badge = label. A leaf is 1 on the left and 0 on the right, where it can be used", size=12, fill=MUTED)
    s.text(20, 348, "from memory. An inner node takes the larger label, or one more on a tie.", size=12, fill=MUTED)
    s.add(f'<rect x="16" y="362" width="608" height="46" rx="6" fill="none" stroke="{LINE}" stroke-width="1.5" stroke-dasharray="5 4"/>')
    s.text(30, 381, "Implemented and tested (tests/test_sethi_ullman.cpp), but agu-opt does not run it:", size=12)
    s.text(30, 399, "the pipeline keeps p as its own web instead of folding it into b's tree.", size=12)
    changed(s, 436, "u and b + a swapped sides, so the tree needs one register instead of two.")
    s.save("walk_08_sethi_ullman.svg")


def accesses(line):
    tok = [t.strip() for t in line.split(",")]
    op = tok[0]
    if op in ("assign", "add", "sub", "mult"):
        dst, srcs = tok[1], tok[2:]
    elif op.startswith("br"):
        dst, srcs = "", tok[1:3]
    else:
        return []
    return [x for x in srcs if x in MEMORY and x] + ([dst] if dst in MEMORY and dst else [])


def walk_sequence():
    s = Svg(600, 546)
    heading(s, "9. Access sequence", "Memory variables in access order: sources first, then the result.")
    in_out(s, "the code and which variables stayed in memory", "an access sequence per block")
    y0, xc = 92, 64
    for k, line in enumerate(PROGRAM):
        y = y0 + k * LH
        s.text(xc - 12, y, str(k), size=12, fill=MUTED, anchor="end", family=MONO)
        if line.endswith(":"):
            s.text(xc, y, line, size=13, fill=MUTED, family=MONO)
            continue
        x = xc
        for t in [t for t in line.split(",")][:-1]:
            t = t.strip()
            if t in MEMORY and t:
                fill, weight = ORANGE, 700
            elif t in REG_OF:
                fill, weight = REG[REG_OF[t]], 700
            else:
                fill, weight = INK, 400
            s.text(x, y, t + ",", size=13, fill=fill, weight=weight, family=MONO)
            x += CW * (len(t) + 2)
        s.text(300, y, " ".join(accesses(line)), size=13, fill=ORANGE, weight=700, family=MONO)
    seq = {b: [v for k in range(lo, hi + 1) for v in accesses(PROGRAM[k])] for b, (lo, hi) in SPANS.items()}
    assert "".join(seq[1]) == "abcd" and "".join(seq[2]) == "cdbabbdb" and not seq[3]
    y = y0 + 14 * LH + 8
    for b in (1, 2):
        s.text(20, y, f"B{b}", size=13, fill=PURPLE, weight=700)
        s.text(64, y, " ".join(seq[b]), size=13, fill=ORANGE, weight=700, family=MONO)
        y += 22
    s.text(20, y + 10, "Orange: in memory (a b c d). Colored: in a register, so not accessed", size=12, fill=MUTED)
    s.text(20, y + 28, "(p r0, t and u r1, i r2). B3 accesses nothing.", size=12, fill=MUTED)
    end_shift(s)
    s.save("walk_09_sequence.svg")


GRAPH_POS = {"a": (110, 120), "b": (290, 120), "c": (110, 290), "d": (290, 290)}


def access_edges(s, style, ox=0, oy=0, scale=1.0, badges=None):
    def at(v):
        x, y = GRAPH_POS[v]
        return ox + (x - 110) * scale + 110, oy + (y - 120) * scale + 120

    for u, v, w in ACCESS_GRAPH:
        (x1, y1), (x2, y2) = at(u), at(v)
        stroke, sw, dash = style(u, v)
        s.line(x1, y1, x2, y2, stroke=stroke, sw=sw, dash=dash)
        weight_label(s, (x1 + x2) / 2, (y1 + y2) / 2, w, INK)
        if badges and (u, v) in badges:
            dx, dy = (0, -20) if y1 == y2 else (24, 0) if x1 == x2 else (-14, -16)
            s.badge((x1 + x2) / 2 + dx, (y1 + y2) / 2 + dy, str(badges[(u, v)][0]), badges[(u, v)][1])
    for name in GRAPH_POS:
        s.node(*at(name), name, fill="#fff", stroke=ORANGE, color=ORANGE, r=18)


def walk_access_graph():
    s = Svg(620, 366)
    heading(s, "10. Access graph", "One node per memory variable.")
    in_out(s, "the access sequences", "a weighted graph on a, b, c, d")
    access_edges(s, lambda u, v: (INK, 1.5, None))
    x = 360
    s.text(x, 140, "Weight: how often two variables", size=12, fill=MUTED)
    s.text(x, 158, "are accessed back to back", size=12, fill=MUTED)
    s.text(x, 176, "within one block.", size=12, fill=MUTED)
    s.text(x, 208, "a-b 3, b-d 3, c-d 2, b-c 1", size=12, family=MONO)
    s.text(x, 240, "b b on line 9 needs no move.", size=12, fill=MUTED)
    end_shift(s)
    s.save("walk_10_access_graph.svg")


def walk_path_cover():
    s = Svg(880, 450)
    heading(s, "11. Greedy path cover", "Keep the heaviest edges that still form paths: no branching, no cycles.")
    xb, xa, pw = frame(s, 70, 270, "every candidate edge", "one path")
    order = {("a", "b"): (1, INK), ("b", "d"): (2, INK), ("c", "d"): (3, INK), ("b", "c"): (4, INK)}
    access_edges(s, lambda u, v: (INK, 1.5, None), ox=xb - 40, oy=10, scale=0.8, badges=order)
    x = xb + 270
    s.text(x, 130, "Tried in order", size=12, weight=700)
    for k, (e, w) in enumerate((("a-b", 3), ("b-d", 3), ("c-d", 2), ("b-c", 1))):
        s.badge(x + 8, 152 + 22 * k - 4, str(k + 1), INK)
        s.text(x + 24, 152 + 22 * k, f"{e}  {w}", size=12, family=MONO)

    kept = {("a", "b"): (1, TEAL), ("b", "d"): (2, TEAL), ("c", "d"): (3, TEAL)}
    access_edges(s, lambda u, v: (TEAL, 4, None) if (u, v) in kept else (LINE, 1.5, "5 4"),
                 ox=xa - 40, oy=10, scale=0.8, badges=kept)
    x = xa + 270
    s.text(x, 130, "Kept 1, 2, 3", size=12, weight=700, fill=TEAL)
    s.text(x, 152, "Skipped 4: b", size=12, fill=MUTED)
    s.text(x, 170, "already has", size=12, fill=MUTED)
    s.text(x, 188, "two neighbors", size=12, fill=MUTED)
    s.text(x, 230, "Path", size=12, weight=700)
    s.text(x, 250, "a-b-d-c", size=14, weight=700, family=MONO, fill=TEAL)

    s.text(20, 372, "a-b and b-d tie at 3. The edge with less weight around it goes first: T(a-b) = 10, T(b-d) = 12", size=12)
    s.text(20, 390, "(Leupers & Marwedel).", size=12)
    changed(s, 424, "4 candidate edges became one path, a-b-d-c, which is the memory layout.")
    s.save("walk_11_path_cover.svg")


def walk_layout_cost():
    s = Svg(880, 420)
    heading(s, "12. Memory order and cost", "One address register, R = 1: a move to the next address is free, a longer one costs an instruction.")
    xb, xa, pw = frame(s, 70, 250, "order of first use", "greedy path")

    def row(x0, layout, cost):
        pos = {v: k for k, v in enumerate(layout)}
        y, step, left = 230, 78, x0 + 60
        for u, v, w in ACCESS_GRAPH:
            a, b = sorted((pos[u], pos[v]))
            far = b - a > 1
            xa_, xb_ = left + a * step, left + b * step
            h = 30 if not far else 30 + 50 * (b - a - 1)  # far arcs rise above the free ones
            s.path(f"M{xa_},{y - 16} C{xa_},{y - 16 - h} {xb_},{y - 16 - h} {xb_},{y - 16}",
                   stroke=ORANGE if far else LINE, sw=2.5 if far else 1.5)
            weight_label(s, (xa_ + xb_) / 2, y - 16 - 0.75 * h, w, ORANGE if far else MUTED)
        s.text(x0 + 14, y + 34, "addr", size=11, fill=MUTED)
        for k, v in enumerate(layout):
            s.rect(left + k * step - 22, y - 14, 44, 30, fill="#fff", stroke=ORANGE, sw=1.5, rx=4)
            s.text(left + k * step, y + 6, v, size=14, fill=ORANGE, weight=700, anchor="middle", family=MONO)
            s.text(left + k * step, y + 34, str(k), size=11, fill=MUTED, anchor="middle", family=MONO)
        s.text(x0 + 14, 304, "cost", size=13, fill=MUTED)
        s.text(x0 + 52, 306, str(cost), size=24, weight=700, fill=ORANGE if cost > 1 else GREEN)

    row(xb, "abcd", 3)
    row(xa, "abdc", 1)
    s.text(20, 346, "Gray arcs join neighbors and are free. Orange arcs are paid, once for each time the pair is accessed back to back.", size=12)
    s.text(20, 366, "Brute force tries all 12 layouts, up to mirror image, and finds nothing below 1.", size=12)
    changed(s, 398, "d moved next to b, so their 3 moves are free. Only b-c (1) is paid.")
    s.save("walk_12_layout_cost.svg")


# The AR walk printed by the scratch program, per layout.
CODE = {
    "first use": ["LDAR AR, &a", "B1:", "a *(AR)+", "b *(AR)+", "c *(AR)+", "d *(AR)-", "B2:", "c *(AR)+",
                  "d *(AR)", "SBAR AR, 2", "b *(AR)-", "a *(AR)+", "b *(AR)", "b *(AR)", "ADAR AR, 2", "d *(AR)",
                  "SBAR AR, 2", "b *(AR)+"],
    "greedy": ["LDAR AR, &a", "B1:", "a *(AR)+", "b *(AR)", "ADAR AR, 2", "c *(AR)-", "d *(AR)+", "B2:",
               "c *(AR)-", "d *(AR)-", "b *(AR)-", "a *(AR)+", "b *(AR)", "b *(AR)+", "d *(AR)-", "b *(AR)",
               "ADAR AR, 2 back edge"],
}


def walk_address_code():
    s = Svg(640, 546)
    heading(s, "13. Address code", "Each access moves the AR by at most 1 for free; a longer move costs an ADAR or SBAR.")
    lh = 19
    for col, (name, layout) in enumerate((("first use", "a b c d"), ("greedy", "a b d c"))):
        x = 30 + col * 310
        s.text(x, 86, ("Before", "After")[col], size=14, weight=700, fill=(MUTED, GREEN)[col])
        s.text(x + 62, 86, name, size=12, fill=MUTED)
        s.text(x + 136, 86, layout, size=13, fill=ORANGE, weight=700, family=MONO)
        for k, line in enumerate(CODE[name]):
            y = 112 + k * lh
            if line.endswith(":"):
                s.text(x, y, line, size=12, fill=PURPLE, weight=700, family=MONO)
            elif line.endswith("back edge"):
                s.add(f'<rect x="{x + 12}" y="{y - 13}" width="100" height="18" rx="3" fill="none" '
                      f'stroke="{MUTED}" stroke-width="1.2" stroke-dasharray="4 3"/>')
                s.text(x + 18, y, "ADAR AR, 2", size=12, fill=MUTED, family=MONO)
                s.text(x + 122, y, "to c at the loop head;", size=11, fill=MUTED)
                s.text(x + 122, y + 15, "the model does not count it", size=11, fill=MUTED)
            elif line.startswith(("ADAR", "SBAR")):
                s.rect(x + 12, y - 13, 100, 18, fill="#FDEBDD", rx=3)
                s.text(x + 18, y, line, size=12, fill=ORANGE, weight=700, family=MONO)
            elif line.startswith("LDAR"):
                s.text(x, y, line, size=12, family=MONO)
            else:
                v, mode = line.split(" ")
                s.text(x + 18, y, v, size=12, fill=ORANGE, weight=700, family=MONO)
                s.text(x + 40, y, mode, size=12, family=MONO)
    s.text(20, 474, "ADAR and SBAR inside blocks: 3 and 1, equal to each layout's cost. With the back edge,", size=12, fill=MUTED)
    s.text(20, 492, "the greedy code has 2 against 3, and each loop iteration runs 1 against 3.", size=12, fill=MUTED)
    changed(s, 530, "the 3 adjustments inside the loop are gone. Greedy pays 1 before the loop and 1 per pass.")
    s.save("walk_13_address_code.svg")


pipeline()
optimistic_coloring()
agu_comparison()
walk_blocks()
walk_cfg()
walk_liveness()
walk_webs()
walk_interference()
walk_coalescing()
walk_allocation()
walk_sethi_ullman()
walk_sequence()
walk_access_graph()
walk_path_cover()
walk_layout_cost()
walk_address_code()
print("ok")
