/* benchmarks/simple.c
 * Dense arithmetic designed to exercise all three IR passes:
 *
 *  alg_opt (Sethi-Ullman):
 *    The right-deep chain  a + (b + (c + d))  compiles to:
 *      %u1 = add %c, %d        SU reg_need = 1
 *      %u2 = add %b, %u1       SU reg_need = 2  (l==r → l+1)
 *      %u3 = add %a, %u2       left(%a)=1 < right(%u2)=2 → SWAP
 *    Each intermediate is single-use so the tree builder expands it fully.
 *
 *  irc_coalesce (George-Appel):
 *    The ternary  (e > f) ? (e - f) : (f - e)  compiles to a phi node
 *    after mem2reg.  The phi result is coalescable with one of its inputs.
 *
 *  cb_alloc (Chaitin-Briggs):
 *    p, q, r, s, t, u, v are all live simultaneously → spill pressure
 *    at small k (k=8 for ARMv7).
 */
#include <stdio.h>

static volatile long sink;

long compute(long a, long b, long c, long d, long e, long f) {
    /* original dense arithmetic */
    long p = a + b;
    long q = c - d;
    long r = p * q;
    long s = (b * c) + (d - a);
    long t = (r + s) * (e - f);

    /* right-deep chain → alg_opt swaps the outermost add */
    long u = a + (b + (c + d));

    /* conditional → phi node for IRC coalescer */
    long v = (e > f) ? (e - f) : (f - e);

    return t + u + v;
}

int main(void) {
    long result = 0;
    for (int i = 0; i < 10000000; i++) {
        result += compute(i, i + 1, i + 2, i + 3, i + 4, i + 5);
    }
    sink = result;
    printf("result = %ld\n", result);
    return 0;
}
