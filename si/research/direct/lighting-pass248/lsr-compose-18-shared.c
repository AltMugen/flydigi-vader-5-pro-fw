typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern B mem_7310[];
extern B mem_7b5c[];
extern U ext_1127a8_3(U, U, U);
extern U ext_1127b0_3(U, U, U);
extern U ext_1908_1(U);
extern U ext_1e028d0_1(U);
extern U ext_1e299d2_3(U, U, U);
extern U ext_2424_2(U, U);

extern B mem_1e0492a[];
__attribute__((noinline,used)) U lift_1e02a14(void) {
    U r0 = 0, r1, r2, r3;
    r0 = (U)mem_7310;
    r1 = r0 + 0x1246u;
    r3 = r0 + 0x764u;
    r2 = *(volatile B *)(r1 + 0x2u);
    *(volatile B *)(r3 + 0x0u) = r2;
    r2 = *(volatile B *)(r1 + 0x3u);
    *(volatile B *)(r3 + 0x1u) = r2;
    r2 = *(volatile B *)(r1 + 0x4u);
    r2 = r2 * 0xau;
    *(volatile H *)(r3 + 0x2u) = r2;
    r2 = *(volatile B *)(r1 + 0x5u);
    *(volatile B *)(r3 + 0x4u) = r2;
    r1 = *(volatile B *)(r1 + 0x1u);
    *(volatile B *)(r3 + 0x5u) = r1;
    r1 = 0x0u;
    *(volatile H *)(r0 + 0x86u) = r1;
    return r0;
}
__attribute__((noinline,used)) U lift_1e02a42(U r0, U r1) {
    U r2, r4, r6, r7;
    B r5;
    r5 = r0;
    r0 = (B)(r5 >> 0);
    r4 = r1;
    if (r0 > 0x15u) goto L1e02abe;
    r7 = 0x7310u;
    r0 = *(volatile B *)(r7 + 0x9u);
    r6 = 0x2db9u;
    if (r0 != r5) goto L1e02a72;
    if (r5 != 0x0u) goto L1e02abe;
    r0 = r7 + 0x1245u;
    r2 = 0x140u;
    r1 = r6;
    r0 = ext_1127b0_3(r0, r1, r2);
    if (r0 == 0x0u) goto L1e02abe;
L1e02a72: ;
    r0 = 0x1ebu;
    r0 = *(volatile U *)(r7 + (r0 << 2));
    if (r0 != 0x1u) goto L1e02a8c;
    r0 = 0x118u;
    *(volatile B *)(r7 + 0xau) = r5;
    r1 = 0x1u;
    *(volatile B *)(r7 + r0) = r1;
    return r0;
L1e02a8c: ;
    r0 = r5 * 0x140u;
    *(volatile B *)(r7 + 0x9u) = r5;
    r1 = r0 + r6;
    if (r5 >= 0x16u) {
        r1 = r6;
    }
    r0 = r7 + 0x1245u;
    r2 = 0x140u;
    r0 = ext_1127a8_3(r0, r1, r2);
    r0 = lift_1e02a14();
    r0 = 0x1eau;
    *(volatile U *)(r7 + (r0 << 2)) = r4;
    r0 = r0 + 0x1u;
    if (r4 != 0x1u) {
        r1 = 0x0u;
    } else {
        r1 = 0x1u;
    }
    *(volatile U *)(r7 + (r0 << 2)) = r1;
L1e02abe: ;
    return r0;
}
__attribute__((noinline,used)) U lift_1e02ac0(U r0) {
    U r1;
    r1 = 0x0u;
    return lift_1e02a42(r0, r1);
}
__attribute__((noinline,used)) U lift_1e02ac4(void) {
    U r0 = 0, r1, r2;
    r0 = 0x2u;
    r0 = ext_1e028d0_1(r0);
    r0 = 0x1e1e00u;
    *(volatile U *)(r0 + 0x0u) &= 0xffffefffu;
    *(volatile U *)(r0 + 0x8u) = 0x0u;
    r1 = 0xfff00001u;
L1e02ae0: ;
    r2 = *(volatile U *)(r0 + 0x0u);
    r2 = (signed short)(r2 >> 0);
    if ((S)r2 < (S)0x0u) goto L1e02aee;
    r1 = r1 + 0x1u;
    if (r1 != 0x0u) goto L1e02ae0;
    goto L1e02af2;
L1e02aee: ;
    *(volatile U *)(r0 + 0x0u) |= 0x4000u;
L1e02af2: ;
    r0 = 0x1u;
    r0 = ext_1908_1(r0);
    r2 = (U)mem_1e0492a;
    r0 = 0x2cu;
    r1 = 0x3u;
    r0 = ext_1e299d2_3(r0, r1, r2);
    r0 = (U)mem_7b5c;
    r1 = 0x1u;
    r0 = ext_2424_2(r0, r1);
    r0 = 0x11u;
    return lift_1e02ac0(r0);
}

