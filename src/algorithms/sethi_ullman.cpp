// src/algorithms/sethi_ullman.cpp
// Implements the LABEL and FLIP phases declared in sethi_ullman.h. See
// that file for the algorithm and its source.

#include "algorithms/sethi_ullman.h"

#include <algorithm>

namespace su {

int su_label(int idx, bool is_left, std::vector<Node> &arena)
{
    Node n = arena[idx];
    if (nd_is_leaf(n))
    {
        int rn = is_left ? 1 : 0;  // right-leaf needs no register at all
        arena[idx] = nd_set_reg(n, rn);
        return rn;
    }

    int l = su_label(nd_left(n),  true,  arena);
    int r = su_label(nd_right(n), false, arena);
    int rn = (l == r) ? l + 1 : std::max(l, r);  // a tie forces one more register

    arena[idx] = nd_set_reg(arena[idx], rn);  // re-read: child calls wrote arena[idx]
    return rn;
}

int flip_commutative(int idx, std::vector<Node> &arena)
{
    Node n = arena[idx];
    if (nd_is_leaf(n)) return 0;

    int li = nd_left(n), ri = nd_right(n);
    int count = flip_commutative(li, arena) + flip_commutative(ri, arena);

    n = arena[idx];  // re-read: the recursive calls above may have modified it
    const bool heavier_right = nd_reg(arena[ri]) > nd_reg(arena[li]);
    const bool lone_left_leaf = nd_is_leaf(arena[li]) && !nd_is_leaf(arena[ri]);  // a right leaf needs no register

    if (nd_flag(n) && (heavier_right || lone_left_leaf))
    {
        arena[idx] = nd_set_right(nd_set_left(n, ri), li);
        ++count;
    }
    return count;
}

} // namespace su
