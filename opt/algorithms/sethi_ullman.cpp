// opt/algorithms/sethi_ullman.cpp — Sethi-Ullman label and flip phases.

#include "opt/algorithms/sethi_ullman.h"

#include <algorithm>

namespace su {

// LABEL phase — bottom-up register-need labels (Sethi-Ullman 1970, §2).
int su_label(int idx, bool is_left, std::vector<Node> &arena) {
    Node n = arena[idx];
    if (nd_is_leaf(n)) {
        int rn = is_left ? 1 : 0;
        arena[idx] = nd_set_reg(n, rn);
        return rn;
    }
    int l = su_label(nd_left(n),  true,  arena);
    int r = su_label(nd_right(n), false, arena);
    int rn = (l == r) ? l + 1 : std::max(l, r);
    arena[idx] = nd_set_reg(arena[idx], rn); // re-read after child writes
    return rn;
}

// FLIP phase — swap children of commutative nodes where right_label > left_label.
int flip_commutative(int idx, std::vector<Node> &arena) {
    Node n = arena[idx];
    if (nd_is_leaf(n)) return 0;

    int li = nd_left(n), ri = nd_right(n);
    int count = flip_commutative(li, arena) + flip_commutative(ri, arena);

    // Re-read after children may have been modified.
    n = arena[idx];
    if (nd_flag(n) && nd_reg(arena[ri]) > nd_reg(arena[li])) {
        arena[idx] = nd_set_right(nd_set_left(n, ri), li);
        ++count;
    }
    return count;
}

} // namespace su
