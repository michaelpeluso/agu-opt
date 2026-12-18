/* Junger & Mallach, Fig. 1, as a C function. clang -O0 adds the stores that
 * copy each parameter into its stack slot and the load of d for the return. */
int jm_fig1(int a, int b, int e, int g)
{
    int c, d, f;
    c = a + b;
    f = g - c;
    c = c - e;
    d = c * f;
    return d;
}
