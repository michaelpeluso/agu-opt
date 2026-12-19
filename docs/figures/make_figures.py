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


# ---------------------------------------------------------------- offset assignment
def offset_assignment():
    s = Svg(780, 540)

    # 1. code and access sequence (Junger & Mallach Fig. 1)
    s.rect(16, 16, 230, 220)
    s.text(30, 40, "1. Code to access sequence", weight=700)
    for i, ln in enumerate(["add,  c, a, b,", "sub,  f, g, c,", "sub,  c, c, e,", "mult, d, c, f,"]):
        s.text(44, 72 + 22 * i, ln, size=14, family=MONO)
    s.arrow(131, 160, 131, 182)
    s.text(131, 210, "a b c g c f c e c c f d", size=14, anchor="middle", family=MONO, weight=600)
    s.text(131, 228, "sources read, then result written", size=11, fill=MUTED, anchor="middle")

    # 2. access graph and greedy cover. Edge weights from mwpc::build_access_graph.
    s.rect(262, 16, 502, 220)
    s.text(276, 40, "2. Access graph and greedy path cover", weight=700)
    pos = {"a": (310, 95), "b": (395, 95), "c": (500, 160), "g": (420, 192),
           "e": (580, 192), "f": (600, 95), "d": (700, 95)}
    covered = [("a", "b", 1), ("c", "f", 3), ("c", "g", 2), ("d", "f", 1)]
    rejected = [("b", "c", 1), ("c", "e", 2)]
    for u, v, w in rejected:
        (x1, y1), (x2, y2) = pos[u], pos[v]
        s.line(x1, y1, x2, y2, stroke=LINE, sw=1.5, dash="5 4")
        weight_label(s, (x1 + x2) / 2, (y1 + y2) / 2, w, MUTED)
    for u, v, w in covered:
        (x1, y1), (x2, y2) = pos[u], pos[v]
        s.line(x1, y1, x2, y2, stroke=TEAL, sw=4)
        weight_label(s, (x1 + x2) / 2, (y1 + y2) / 2, w, TEAL)
    for n, (x, y) in pos.items():
        s.node(x, y, n)
    s.line(276, 62, 296, 62, stroke=TEAL, sw=4)
    s.text(302, 66, "accepted, heaviest first", size=11, fill=MUTED)
    s.line(456, 62, 476, 62, stroke=LINE, sw=1.5, dash="5 4")
    s.text(482, 66, "rejected: c already has two neighbors", size=11, fill=MUTED)
    s.text(276, 228, "Edge weight = how often two variables are accessed back to back.", size=11, fill=MUTED)

    # 3. layouts and their cost
    s.rect(16, 252, 748, 272)
    s.text(30, 276, "3. Memory layout and cost (R = 1)", weight=700)
    s.text(30, 294, "Moving to a neighboring slot is free. Any other jump costs one instruction each time it happens.",
           size=11, fill=MUTED)

    def row(y, title, layout, paid, cost, color, note):
        x0, cw = 200, 50
        s.text(30, y + 26, title, size=13, weight=600)
        s.text(30, y + 44, note, size=11, fill=MUTED)
        for i, v in enumerate(layout):
            s.rect(x0 + i * cw, y + 8, cw - 6, 30, fill="#fff", stroke=LINE, rx=4)
            s.text(x0 + i * cw + (cw - 6) / 2, y + 28, v, size=14, anchor="middle", weight=600, family=MONO)
        for u, v, w in paid:
            i, j = sorted((layout.index(u), layout.index(v)))
            xa, xb = x0 + i * cw + 22, x0 + j * cw + 22
            h = 6 + 18 * (j - i)
            s.path(f"M{xa},{y + 6} C{xa},{y + 6 - h} {xb},{y + 6 - h} {xb},{y + 6}", stroke=ORANGE, sw=2)
            weight_label(s, (xa + xb) / 2, y + 6 - h * 0.75, w, ORANGE)
        s.text(570, y + 28, f"cost {cost}", size=16, fill=color, weight=700)

    row(370, "Order of first use", list("abcgfed"), [("c", "e", 2), ("c", "f", 3), ("d", "f", 1)], 6, ORANGE,
        "the unoptimized baseline")
    row(470, "Greedy path cover", list("abgcfde"), [("b", "c", 1), ("c", "e", 2)], 3, GREEN,
        "optimal by brute force, as in the paper")
    s.save("offset_assignment.svg")


# ---------------------------------------------------------------- optimistic coloring
def optimistic_coloring():
    # Graph, push order and colors printed by cb::simplify_and_push / select_and_assign, k = 3.
    s = Svg(780, 352)
    BLUE = "#3B7DD8"
    pos = {1: (-55, -65), 2: (25, -65), 5: (-55, 55), 6: (25, 55), 4: (100, -5), 0: (-15, 125), 3: (-100, 125)}
    edges = [(0, 3), (0, 5), (0, 6), (1, 4), (1, 5), (1, 6), (2, 4), (2, 5), (2, 6), (4, 5), (4, 6)]

    def graph(cx, cy, colors=None, ring=None):
        for u, v in edges:
            (x1, y1), (x2, y2) = pos[u], pos[v]
            s.line(cx + x1, cy + y1, cx + x2, cy + y2, stroke=INK, sw=1.3)
        for n, (x, y) in pos.items():
            if colors:
                s.node(cx + x, cy + y, str(n), fill=colors[n], stroke=colors[n], color="#fff")
            else:
                s.node(cx + x, cy + y, str(n), stroke=ORANGE if n == ring else INK)

    s.rect(16, 16, 250, 320)
    s.text(30, 40, "1. Interference graph, k = 3", weight=700)
    graph(148, 135, ring=4)
    s.text(30, 298, "3 has 1 neighbor, then 0 has 2, so both", size=11, fill=MUTED)
    s.text(30, 314, "simplify. Every node left after that", size=11, fill=MUTED)
    s.text(30, 330, "has at least 3 neighbors.", size=11, fill=MUTED)

    s.rect(280, 16, 230, 320)
    s.text(294, 40, "2. Simplify: push order", weight=700)
    stack = [(6, ""), (5, ""), (2, ""), (1, ""), (4, "stuck: pushed anyway"), (0, ""), (3, "")]  # top to bottom
    for i, (n, note) in enumerate(stack):
        y = 56 + i * 32
        cand = bool(note)
        s.rect(296, y, 56, 26, fill="#fff", stroke=ORANGE if cand else LINE, rx=4, sw=2 if cand else 1)
        s.text(324, y + 18, str(n), anchor="middle", weight=600, fill=ORANGE if cand else INK)
        if note:
            s.text(362, y + 18, note, size=11, fill=ORANGE, weight=600)
    s.text(362, 74, "top, popped first", size=11, fill=MUTED)
    s.text(362, 266, "pushed first", size=11, fill=MUTED)
    s.text(294, 298, "Chaitin's allocator would spill 4.", size=11, fill=MUTED)
    s.text(294, 314, "Removing 4 leaves 1, 2, 5, 6 with 2", size=11, fill=MUTED)
    s.text(294, 330, "neighbors each, so they simplify.", size=11, fill=MUTED)

    s.rect(524, 16, 240, 320)
    s.text(538, 40, "3. Select: pop and color", weight=700)
    reg = {0: PURPLE, 1: TEAL, 2: BLUE}
    colors = {0: 1, 1: 1, 2: 1, 3: 0, 4: 2, 5: 0, 6: 0}  # select_and_assign: 1 1 1 0 2 0 0
    graph(641, 135, {n: reg[c] for n, c in colors.items()})
    for i, (c, name) in enumerate([(PURPLE, "r0"), (TEAL, "r1"), (BLUE, "r2")]):
        s.add(f'<circle cx="{544 + 46 * i}" cy="290" r="6" fill="{c}"/>')
        s.text(554 + 46 * i, 294, name, size=11, fill=MUTED)
    s.text(538, 314, "4's neighbors use only 2 registers,", size=11, fill=MUTED)
    s.text(538, 330, "so it gets the third. 0 spills.", size=11, fill=GREEN, weight=700)
    s.save("optimistic_coloring.svg")


# ---------------------------------------------------------------- sethi-ullman
def sethi_ullman():
    s = Svg(780, 290)

    def tree(ox, title, left_leaf_first, root_label, note, color):
        s.rect(ox, 16, 280, 258)
        s.text(ox + 14, 40, title, weight=700)
        rx, ry = ox + 140, 80
        sub = (ox + 78, 150) if not left_leaf_first else (ox + 202, 150)
        leaf = (ox + 78, 150) if left_leaf_first else (ox + 202, 150)
        a, b = (sub[0] - 40, 215), (sub[0] + 40, 215)
        for (x, y) in (sub, leaf):
            s.line(rx, ry, x, y, stroke=INK)
        for (x, y) in (a, b):
            s.line(sub[0], sub[1], x, y, stroke=INK)
        s.node(rx, ry, "+", r=17, size=16)
        s.node(*sub, "+", r=17, size=16)
        s.node(*leaf, "x", r=16, size=14)
        s.node(*a, "a", r=16, size=14)
        s.node(*b, "b", r=16, size=14)
        s.badge(rx + 22, ry - 15, str(root_label), color)
        s.badge(sub[0] + 22, sub[1] - 15, "1", PURPLE)
        s.badge(leaf[0] + 21, leaf[1] - 15, "1" if left_leaf_first else "0", ORANGE)
        s.badge(a[0] + 21, a[1] - 15, "1", PURPLE)
        s.badge(b[0] + 21, b[1] - 15, "0", PURPLE)
        s.text(ox + 14, 262, note, size=12, fill=color, weight=700)

    tree(16, "x + (a + b)", True, 2, "root label 2: needs 2 registers", ORANGE)
    s.arrow(306, 145, 340, 145, sw=2)
    s.text(323, 132, "flip", size=11, fill=MUTED, anchor="middle")
    tree(350, "(a + b) + x", False, 1, "root label 1: needs 1 register", GREEN)
    s.rect(644, 16, 120, 258)
    for i, ln in enumerate(["Label = registers", "the subtree needs.", "", "A right-hand leaf", "is used straight", "from memory, so", "it labels 0."]):
        s.text(704, 90 + 16 * i, ln, size=11, fill=MUTED, anchor="middle")
    s.save("sethi_ullman.svg")


# ---------------------------------------------------------------- coalescing
def coalescing():
    s = Svg(780, 300)
    # 0 and 1 joined by a copy; each touches 2, 3, 4; each of those touches 5. k = 2.
    mid = [(0, -60), (0, 0), (0, 60)]

    def before(cx, cy):
        p0, p1, p5 = (cx - 85, cy), (cx + 85, cy), (cx, cy + 110)
        for i, (dx, dy) in enumerate(mid):
            m = (cx + dx, cy + dy)
            s.line(*p0, *m, stroke=INK)
            s.line(*p1, *m, stroke=INK)
        s.path(f"M{p0[0]},{p0[1] - 16} C{p0[0] + 20},{cy - 110} {p1[0] - 20},{cy - 110} {p1[0]},{p1[1] - 16}",
               stroke=PURPLE, sw=2, dash="6 4")
        for i, (dx, dy) in enumerate(mid):
            s.node(cx + dx, cy + dy, str(2 + i), r=14)
        s.node(*p0, "0", fill=PURPLE, stroke=PURPLE, color="#fff")
        s.node(*p1, "1", fill=PURPLE, stroke=PURPLE, color="#fff")
        return p5

    s.rect(16, 16, 250, 268)
    s.text(30, 40, "1. Copy between 0 and 1, k = 2", weight=700)
    before(141, 150)
    s.line(30, 240, 52, 240, stroke=PURPLE, sw=2, dash="6 4")
    s.text(58, 244, "copy instruction  0 = 1", size=11, fill=PURPLE, weight=600)
    s.text(30, 266, "Nodes 2, 3, 4 each also interfere with 5.", size=11, fill=MUTED)

    s.rect(280, 16, 220, 268)
    s.text(294, 40, "2. Is merging safe?", weight=700)
    s.text(294, 74, "Briggs's test", size=13, weight=600)
    s.text(294, 94, "Merged node would have 3", size=11, fill=MUTED)
    s.text(294, 110, "neighbors with degree ≥ k.", size=11, fill=MUTED)
    s.text(294, 132, "3 ≥ k: refuse", size=13, fill=ORANGE, weight=700)
    s.text(294, 174, "George's test", size=13, weight=600)
    s.text(294, 194, "Every neighbor of 0 with degree", size=11, fill=MUTED)
    s.text(294, 210, "≥ k already interferes with 1.", size=11, fill=MUTED)
    s.text(294, 232, "No new conflicts: merge", size=13, fill=GREEN, weight=700)

    s.rect(514, 16, 250, 268)
    s.text(528, 40, "3. After merging", weight=700)
    cx, cy = 639, 150
    m0 = (cx - 70, cy)
    for i, (dx, dy) in enumerate(mid):
        s.line(*m0, cx + 40 + dx, cy + dy, stroke=INK)
    for i, (dx, dy) in enumerate(mid):
        s.node(cx + 40 + dx, cy + dy, str(2 + i), r=14)
    s.node(*m0, "0+1", fill=PURPLE, stroke=PURPLE, color="#fff", r=20, size=12)
    s.text(528, 246, "One register serves both, and the", size=11, fill=MUTED)
    s.text(528, 262, "copy instruction disappears.", size=11, fill=MUTED)
    s.save("coalescing.svg")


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


def ring(cx, cy, r, names):
    pos = {}
    for k, name in enumerate(names):
        a = -math.pi / 2 + 2 * math.pi * k / len(names)
        pos[name] = (cx + r * math.cos(a), cy + r * math.sin(a))
    return pos


def walk_blocks():
    s = Svg(560, 440)
    heading(s, "1. Basic blocks", "A block starts at the entry, at a label, or after a branch.")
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
    s.save("walk_01_blocks.svg")


def walk_cfg():
    s = Svg(560, 520)
    heading(s, "2. Control-flow graph", "An edge for every way control can leave a block.")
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
    s.save("walk_02_cfg.svg")


def walk_liveness():
    names = "abcditup"
    s = Svg(540, 470)
    heading(s, "3. Liveness", "Variables live on entry to each line, solved to a fixed point.")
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
    s.save("walk_03_liveness.svg")


def walk_webs():
    s = Svg(560, 400)
    heading(s, "4. Webs", "A web joins the definitions and uses of a variable that reach each other.")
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
    s.save("walk_04_webs.svg")


def walk_interference():
    s = Svg(620, 390)
    heading(s, "5. Interference", "Two webs interfere when they are live in the same IN or OUT set.")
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
    s.save("walk_05_interference.svg")


def walk_coalescing():
    s = Svg(820, 320)
    heading(s, "6. Coalescing", "The copy u = t on line 7, with k = G = 3 colors.")
    s.rect(16, 70, 250, 234)
    s.text(30, 94, "The copy", weight=700)
    t, u = (80, 160), (200, 160)
    s.path(f"M{t[0]},{t[1] - 18} C{t[0] + 20},{t[1] - 70} {u[0] - 20},{u[1] - 70} {u[0]},{u[1] - 18}",
           stroke=PURPLE, sw=2, dash="6 4")
    s.node(*t, "t1", fill=PURPLE, stroke=PURPLE, color="#fff", r=17, size=12)
    s.node(*u, "u1", fill=PURPLE, stroke=PURPLE, color="#fff", r=17, size=12)
    s.text(30, 216, "t1 touches  a1 b1 c1 i1", size=12, family=MONO)
    s.text(30, 236, "u1 touches  a1 b1 c1 d1 i1 p1", size=12, family=MONO)
    s.text(30, 266, "Every one of those neighbors", size=11, fill=MUTED)
    s.text(30, 282, "has degree 6 or 7.", size=11, fill=MUTED)

    s.rect(280, 70, 260, 234)
    s.text(294, 94, "Is merging safe?", weight=700)
    s.text(294, 124, "Briggs's test", size=13, weight=600)
    s.text(294, 144, "The merged node would have 6", size=11, fill=MUTED)
    s.text(294, 160, "neighbors of degree ≥ 3; it allows < 3.", size=11, fill=MUTED)
    s.text(294, 180, "Refuse", size=13, fill=ORANGE, weight=700)
    s.text(294, 212, "George's test, t1 into u1", size=13, weight=600)
    s.text(294, 232, "Each neighbor of t1 already", size=11, fill=MUTED)
    s.text(294, 248, "interferes with u1.", size=11, fill=MUTED)
    s.text(294, 268, "Merge", size=13, fill=GREEN, weight=700)
    s.text(294, 290, "(u1 into t1 fails: d1 and p1 miss t1.)", size=11, fill=MUTED)

    s.rect(554, 70, 250, 234)
    s.text(568, 94, "After merging", weight=700)
    cx, cy = 679, 178
    around = ring(cx, cy, 62, ["a1", "b1", "c1", "d1", "i1", "p1"])
    for x, y in around.values():
        s.line(cx, cy, x, y, stroke=LINE, sw=1.2)
    for name, (x, y) in around.items():
        s.node(x, y, name, r=14, size=11)
    s.node(cx, cy, "t1u1", fill=PURPLE, stroke=PURPLE, color="#fff", r=21, size=11)
    s.text(568, 270, "One register holds t and u, and", size=11, fill=MUTED)
    s.text(568, 286, "the copy needs no instruction.", size=11, fill=MUTED)
    s.save("walk_06_coalescing.svg")


def walk_allocation():
    s = Svg(700, 420)
    heading(s, "7. Register allocation", "Briggs optimistic coloring of the 7 classes, k = 3.")
    classes = ["a1", "b1", "c1", "d1", "i1", "t1u1", "p1"]
    color = {"a1": -1, "b1": -1, "c1": -1, "d1": -1, "i1": 2, "t1u1": 1, "p1": 0}
    x = 20
    for c in range(3):
        s.add(f'<circle cx="{x + 6}" cy="{76}" r="6" fill="{REG[c]}"/>')
        s.text(x + 16, 80, f"r{c}", size=12, fill=MUTED)
        x += 50
    s.add(f'<circle cx="{x + 6}" cy="{76}" r="6" fill="#fff" stroke="{ORANGE}" stroke-width="1.5"/>')
    s.text(x + 16, 80, "spilled to memory", size=12, fill=MUTED)
    pos = ring(190, 248, 120, classes)
    for i, a in enumerate(classes):
        for b in classes[i + 1:]:
            s.line(*pos[a], *pos[b], stroke=LINE, sw=1.2)  # every class touches every other
    for name, (px, py) in pos.items():
        c = color[name]
        r = 21 if len(name) > 2 else 17
        if c < 0:
            s.node(px, py, name, fill="#fff", stroke=ORANGE, color=ORANGE, r=r, size=11 if r > 17 else 12)
        else:
            s.node(px, py, name, fill=REG[c], stroke=REG[c], color="#fff", r=r, size=11 if r > 17 else 12)
    x = 370
    s.text(x, 120, "Every class touches all 6 others, so", size=12, fill=MUTED)
    s.text(x, 138, "nothing simplifies with 3 colors.", size=12, fill=MUTED)
    s.text(x, 170, "Push order", size=13, weight=700)
    pushes = [("a1", "optimistic"), ("b1", "optimistic"), ("c1", "optimistic"), ("d1", "optimistic"),
              ("i1", "degree 2 < 3"), ("t1u1", "degree 1 < 3"), ("p1", "degree 0 < 3")]
    for k, (name, why) in enumerate(pushes):
        s.text(x, 192 + 18 * k, name, size=12, family=MONO, weight=600)
        s.text(x + 50, 192 + 18 * k, why, size=12, fill=MUTED)
    s.text(x, 336, "Pop and color, last pushed first", size=13, weight=700)
    s.text(x, 358, "p1 r0, t1u1 r1, i1 r2", size=12, family=MONO)
    s.text(x, 378, "d1 c1 b1 a1: no color left, spill", size=12, family=MONO)
    s.save("walk_07_allocation.svg")


def walk_sethi_ullman():
    s = Svg(640, 420)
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
    s.text(30, 92, "Before: needs 2 registers", weight=700)
    tree(161, False)
    s.rect(334, 70, 290, 236)
    s.text(348, 92, "After one swap: needs 1", weight=700)
    tree(479, True)
    s.text(20, 330, "Badge = label. A leaf is 1 on the left and 0 on the right, where it can be used", size=12, fill=MUTED)
    s.text(20, 348, "from memory. An inner node takes the larger label, or one more on a tie.", size=12, fill=MUTED)
    s.add(f'<rect x="16" y="362" width="608" height="46" rx="6" fill="none" stroke="{LINE}" stroke-width="1.5" stroke-dasharray="5 4"/>')
    s.text(30, 381, "Implemented and tested (tests/test_sethi_ullman.cpp), but agu-opt does not run it:", size=12)
    s.text(30, 399, "the pipeline keeps p as its own web instead of folding it into b's tree.", size=12)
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
    s = Svg(600, 520)
    heading(s, "9. Access sequence", "Memory variables in access order: sources first, then the result.")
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
    s.save("walk_09_sequence.svg")


GRAPH_POS = {"a": (110, 120), "b": (290, 120), "c": (110, 290), "d": (290, 290)}


def access_edges(s, style):
    for u, v, w in ACCESS_GRAPH:
        (x1, y1), (x2, y2) = GRAPH_POS[u], GRAPH_POS[v]
        stroke, sw, dash = style(u, v)
        s.line(x1, y1, x2, y2, stroke=stroke, sw=sw, dash=dash)
        weight_label(s, (x1 + x2) / 2, (y1 + y2) / 2, w, INK)
    for name, (x, y) in GRAPH_POS.items():
        s.node(x, y, name, fill="#fff", stroke=ORANGE, color=ORANGE, r=18)


def walk_access_graph():
    s = Svg(620, 340)
    heading(s, "10. Access graph", "One node per memory variable.")
    access_edges(s, lambda u, v: (INK, 1.5, None))
    x = 360
    s.text(x, 140, "Weight: how often two variables", size=12, fill=MUTED)
    s.text(x, 158, "are accessed back to back", size=12, fill=MUTED)
    s.text(x, 176, "within one block.", size=12, fill=MUTED)
    s.text(x, 208, "a-b 3, b-d 3, c-d 2, b-c 1", size=12, family=MONO)
    s.text(x, 240, "b b on line 9 needs no move.", size=12, fill=MUTED)
    s.save("walk_10_access_graph.svg")


def walk_path_cover():
    s = Svg(660, 340)
    heading(s, "11. Greedy path cover", "Heaviest edge first; skip one that branches a path or closes a cycle.")
    taken = {("a", "b"): 1, ("b", "d"): 2, ("c", "d"): 3}
    access_edges(s, lambda u, v: (TEAL, 4, None) if (u, v) in taken else (LINE, 1.5, "5 4"))
    for (u, v), k in taken.items():
        (x1, y1), (x2, y2) = GRAPH_POS[u], GRAPH_POS[v]
        dx, dy = (0, -22) if y1 == y2 else (30, 0)
        s.badge((x1 + x2) / 2 + dx, (y1 + y2) / 2 + dy, str(k), TEAL)
    x = 360
    steps = [("1", "a-b 3", "take", TEAL), ("2", "b-d 3", "take", TEAL), ("3", "c-d 2", "take", TEAL),
             ("4", "b-c 1", "skip: b already has two", MUTED)]
    for k, (n, e, what, c) in enumerate(steps):
        y = 110 + 24 * k
        s.badge(x + 9, y - 4, n, c)
        s.text(x + 26, y, e, size=12, family=MONO, weight=600)
        s.text(x + 86, y, what, size=12, fill=c if c == MUTED else INK)
    s.text(x, 222, "a-b and b-d tie at 3. The edge with less", size=12, fill=MUTED)
    s.text(x, 240, "weight around it goes first: T(a-b) = 10,", size=12, fill=MUTED)
    s.text(x, 258, "T(b-d) = 12 (Leupers & Marwedel).", size=12, fill=MUTED)
    s.text(x, 290, "Path a-b-d-c, layout a b d c.", size=13, weight=700)
    s.save("walk_11_path_cover.svg")


def walk_layout_cost():
    s = Svg(640, 380)
    heading(s, "12. Layout and cost", "One address register, R = 1: neighbors are free, farther pairs pay their weight.")

    def row(y, label, layout, cost):
        pos = {v: k for k, v in enumerate(layout)}
        x0, step = 160, 80
        s.text(20, y + 5, label, size=13, weight=700)
        for u, v, w in ACCESS_GRAPH:
            a, b = sorted((pos[u], pos[v]))
            far = b - a > 1
            xa, xb = x0 + a * step, x0 + b * step
            h = 30 if not far else 30 + 50 * (b - a - 1)  # far arcs rise above the free ones
            s.path(f"M{xa},{y - 16} C{xa},{y - 16 - h} {xb},{y - 16 - h} {xb},{y - 16}",
                   stroke=ORANGE if far else LINE, sw=2.5 if far else 1.5)
            weight_label(s, (xa + xb) / 2, y - 16 - 0.75 * h, w, ORANGE if far else MUTED)
        for k, v in enumerate(layout):
            s.rect(x0 + k * step - 22, y - 14, 44, 30, fill="#fff", stroke=ORANGE, sw=1.5, rx=4)
            s.text(x0 + k * step, y + 6, v, size=14, fill=ORANGE, weight=700, anchor="middle", family=MONO)
        s.text(500, y + 5, f"cost {cost}", size=14, weight=700, fill=ORANGE if cost > 1 else GREEN)

    row(180, "First use", "abcd", 3)
    row(310, "Greedy", "abdc", 1)
    s.text(20, 358, "Brute force over all 24 layouts finds nothing below 1, so greedy is optimal here.",
           size=12, fill=MUTED)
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
    s = Svg(640, 520)
    heading(s, "13. Address code", "Each access moves the AR by at most 1 for free; a longer move costs an ADAR or SBAR.")
    lh = 19
    for col, (name, layout) in enumerate((("first use", "a b c d"), ("greedy", "a b d c"))):
        x = 30 + col * 310
        s.text(x, 86, name, size=13, weight=700)
        s.text(x + 80, 86, layout, size=13, fill=ORANGE, weight=700, family=MONO)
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
    s.save("walk_13_address_code.svg")


pipeline()
offset_assignment()
optimistic_coloring()
sethi_ullman()
coalescing()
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
