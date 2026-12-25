typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern U ext_198_0(void);
extern U ext_1e0015a_2(U, U);
extern U ext_1e00184_1(U);
extern U ext_d5e_0(void);
extern U ext_d70_0(void);
extern B mem_7310[];
__attribute__((noinline,used)) U lift_1e01f90(U r0) {
    U r1, r4;
    r4 = r0;
    r0 = ext_d5e_0();
    __builtin_pi32v2_csync();
    r0 = 0x0u;
    r0 = ext_1e00184_1(r0);
    r0 = 0x0u;
    r1 = r4;
    r0 = ext_1e0015a_2(r0, r1);
    return ext_d70_0();
}
__attribute__((noinline,used)) U lift_1e01fae(U r0) {
    U r1, r2, r4, r5, r6;
L1e01fae: ;
    r5 = 0x7310u;
    r1 = *(volatile U *)(r5 + 0x19cu);
    r4 = r0;
    r0 = 0x214u;
    r2 = 0x2u;
    *(volatile B *)(r1 + r0) = r2;
    r0 = 0x0u;
    r0 = lift_1e01f90(r0);
    r0 = 0x1e1800u;
    *(volatile U *)(r0 + 0x0u) |= 0x100000u;
    *(volatile U *)(r0 + 0x0u) |= 0x200000u;
    *(volatile U *)(r0 + 0x0u) |= 0x400000u;
    *(volatile U *)(r0 + 0x0u) |= 0x800000u;
    r0 = *(volatile U *)(r5 + 0x19cu);
    if (r0 == 0x0u) goto L1e02000;
    r6 = 0x8du;
    goto L1e01ffc;
L1e01fea: ;
    r0 = *(volatile U *)(r5 + 0x19cu);
    r2 = *(volatile U *)(r0 + (r6 << 2));
    if (r2 == 0x0u) goto L1e01ffa;
    r1 = 0xffffffffu;
    r0 = r4;
    r0 = ((U (*)(U, U))(U)r2)(r0, r1);
L1e01ffa: ;
    r6 = r6 + 0x1u;
L1e01ffc: ;
    if (r6 != 0x92u) goto L1e01fea;
L1e02000: ;
    return r0;
}
__attribute__((noinline,used)) U lift_1e02002(void) {
    U r0 = 0;
    return ext_198_0();
}
__attribute__((noinline,used)) U lift_1e02006(void) {
    U r0 = 0, r1, r2, r4;
    r0 = 0x1e1800u;
    *(volatile U *)(r0 + 0x0u) |= 0x1u;
    r0 = r0 + 0x3900u;
    *(volatile U *)(r0 + 0x0u) &= 0xfffff6ffu;
    r4 = (U)mem_7310;
    r0 = *(volatile U *)(r4 + 0x19cu);
    r1 = 0x200u;
    r0 = *(volatile B *)(r0 + r1);
    r0 = lift_1e01f90(r0);
    r0 = *(volatile U *)(r4 + 0x19cu);
    r1 = 0x214u;
    r2 = 0x3u;
    *(volatile B *)(r0 + r1) = r2;
    return r0;
}
