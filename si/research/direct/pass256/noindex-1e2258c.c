typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern B mem_11964[];
extern U ext_1e222d0_1(U);
static __attribute__((noinline,used)) U local_d5e(void) {
    U r0 = 0, r1;
    __builtin_pi32v2_cli();
    r0 = (U)mem_11964;
    r1 = *(volatile U *)(r0 + 0x0u);
    r1 = r1 + 0x1u;
    *(volatile U *)(r0 + 0x0u) = r1;
    return r1;
}
static __attribute__((noinline,used)) U local_d70(void) {
    U r0 = 0, r1;
    r0 = (U)mem_11964;
    r1 = *(volatile U *)(r0 + 0x0u);
    r1 = r1 + 0xffffffffu;
    *(volatile U *)(r0 + 0x0u) = r1;
    if (r1 > 0x0u) goto Ld82;
    __builtin_pi32v2_sti();
Ld82: ;
    return r1;
}
U try_1e2258c_84(U r0) {
    U r1, r2, r4;
    r2 = r0;
    (void)local_d5e();
    r4 = r2 + 0xf0u;
    r0 = *(volatile U *)(r4 + 0x24u);
    if (r0 != 0x0u) goto L1e225a2;
    r0 = r2;
    r0 = ext_1e222d0_1(r0);
L1e225a2: ;
    r0 = *(volatile U *)(r4 + 0x18u);
    r2 = 0x0u;
    if (r0 != 0x0u) goto L1e225be;
    r0 = *(volatile U *)(r4 + 0x1cu);
    if (r0 != 0x0u) goto L1e225be;
    r0 = *(volatile U *)(r4 + 0x0u);
    if (r0 != r4) goto L1e225be;
    r0 = *(volatile U *)(r4 + 0x8u);
    r1 = r4 + 0x8u;
    r2 = 0x1u;
    if (r0 != r1) {
        r2 = 0x0u;
    }
L1e225be: ;
    (void)local_d70();
    r0 = r2;
    return r0;
}
