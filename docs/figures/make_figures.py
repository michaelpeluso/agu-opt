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

pipeline()
offset_assignment()
optimistic_coloring()
sethi_ullman()
coalescing()
print("ok")
