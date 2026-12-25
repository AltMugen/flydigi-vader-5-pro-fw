typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern B mem_119a4[];
extern B mem_119a8[];
extern B mem_119ac[];
extern B mem_1e14570[];
extern B mem_1e14578[];
extern U ext_1127b8_2(U, U);
extern U ext_1e003ac_0(void);
extern U ext_1e003ac_3(U, U, U);
extern U ext_1e016d0_2(U, U);
extern U ext_1e016ee_1(U);
extern U ext_1e0175c_2(U, U);
extern U ext_1e017ae_2(U, U);
extern U ext_1e01800_2(U, U);
extern U ext_1e027aa_2(U, U);
__attribute__((noinline,used)) U lift_1e0274c(U r0) {
    if ((S)r0 < (S)0x3u) {
        r0 = (B)(r0 >> 0);
        return r0;
    }
    r0 = ext_1e003ac_0();
L1e0275a: ;
    goto L1e0275a;
}
__attribute__((noinline,used)) U lift_1e0275c(U r0) {
    U r1, r2;
    r0 = lift_1e0274c(r0);
    r2 = 0x41u;
    if (r0 != 0x2u) {
        r2 = 0xffffffffu;
    }
    r1 = 0x42u;
    if (r0 != 0x1u) {
        r1 = r2;
    }
    r0 = r0 << 0x4u;
    r2 = (U)mem_1e14570;
    r0 = r0 + r2;
    r2 = 0x352u;
    r2 = *(volatile U *)(r0 + (r2 << 2));
    r0 = (B)(r1 >> 0);
    r1 = r0 + 0xffffffbfu;
    if (r1 < r2) {
        return r0;
    }
    r0 = ext_1e003ac_3(r0, r1, r2);
L1e02792: ;
    goto L1e02792;
}
__attribute__((noinline,used)) B lift_1e02794(U r0) {
    U r1;
    r0 = lift_1e0274c(r0);
    r1 = 0xffffffffu;
    if (r0 == 0x2u) {
        r1 = 0x0u;
    }
    if (r0 != 0x1u) {
        r0 = r1;
    }
    r0 = (B)(r0 >> 0);
    return r0;
}
__attribute__((noinline,used)) void lift_1e027aa(U r0, U r1) {
    U r2, r3;
    r2 = r1;
    r3 = r0;
    if (r3 < 0x38u) goto L1e027d6;
    if (r3 < 0x3du) goto L1e027f2;
    r0 = 0x1e5100u;
    *(volatile U *)(r0 + 0x0u) |= 0x900u;
    r0 = 0x1e1800u;
    *(volatile U *)(r0 + 0x0u) &= 0xfffffffeu;
    r0 = r3 + 0xffffffc8u;
    ext_1e016d0_2(r0, r1);
    return;
L1e027d6: ;
    r0 = ext_1e016ee_1(r0);
    if (r0 == 0x0u) goto L1e027f2;
    r1 = r3 & 0xfu;
    r3 = 0x1u;
    r1 = r3 << (r1 & 31u);
    if (r2 == 0x0u) goto L1e027ee;
    *(volatile U *)(r0 + 0x8u) |= r1;
    return;
L1e027ee: ;
    *(volatile U *)(r0 + 0x8u) &= ~r1;
L1e027f2: ;
    return;
}
__attribute__((noinline,used)) void lift_1e027f4(U r0, U r1) {
    U r4;
    r4 = r0;
    if (r4 == 0xffu) goto L1e0281e;
    if (r1 != 0x1u) {
        r1 = 0x0u;
    } else {
        r1 = 0x1u;
    }
    r0 = ext_1e027aa_2(r0, r1);
    r1 = 0x1u;
    r0 = r4;
    r0 = ext_1e01800_2(r0, r1);
    r1 = 0x0u;
    r0 = r4;
    r0 = ext_1e0175c_2(r0, r1);
    r1 = 0x0u;
    r0 = r4;
    r0 = ext_1e017ae_2(r0, r1);
L1e0281e: ;
    return;
}
__attribute__((noinline,used)) U lift_1e02820(U r0, U r1) {
    U r4, r5, r6, r7, r8, r9;
    r4 = r1;
    r0 = lift_1e0274c(r0);
    r8 = r0;
    r6 = (U)mem_1e14578;
    r7 = r6 + 0x48u;
    r1 = r6 + 0x50u;
    r0 = r7;
    r0 = ext_1127b8_2(r0, r1);
    if (r0 == 0x0u) goto L1e028aa;
    r1 = r6 + 0x44u;
    r0 = r7;
    r0 = ext_1127b8_2(r0, r1);
    r5 = (U)mem_119a8;
    if (r0 == 0x0u) goto L1e028b4;
    r1 = r6 + 0xa8u;
    r0 = r7;
    r0 = ext_1127b8_2(r0, r1);
    r9 = (U)mem_119ac;
    if (r0 == 0x0u) goto L1e028b2;
    r1 = r6 + 0xf0u;
    r0 = r7;
    r0 = ext_1127b8_2(r0, r1);
    if (r0 == 0x0u) goto L1e028b2;
    r0 = r7;
    r1 = r6;
    r0 = ext_1127b8_2(r0, r1);
    if (r0 == 0x0u) goto L1e028b4;
    r0 = r7;
    r1 = r7;
    r0 = ext_1127b8_2(r0, r1);
    if (r0 == 0x0u) goto L1e028b4;
    r1 = r6 + 0x4cu;
    r0 = r7;
    r0 = ext_1127b8_2(r0, r1);
    if (r0 == 0x0u) goto L1e028b4;
    r1 = r6 + 0xeau;
    r0 = r7;
    r0 = ext_1127b8_2(r0, r1);
    if (r0 == 0x0u) goto L1e028b4;
    r1 = r6 + 0xadu;
    r0 = r7;
    r0 = ext_1127b8_2(r0, r1);
    if (r0 == 0x0u) goto L1e028b4;
    r1 = 0xffffffeau;
    goto L1e028b6;
L1e028aa: ;
    r5 = (U)mem_119a4;
    goto L1e028b4;
L1e028b2: ;
    r5 = r9;
L1e028b4: ;
    r1 = *(volatile U *)(r5 + 0x0u);
L1e028b6: ;
    r0 = 0xffffffeau;
    if (r1 < r4) goto L1e028ce;
    r0 = r6 + 0x3acu;
    r0 = *(volatile U *)(r0 + (r8 << 2));
    r1 = r1 / r4;
    r1 = r1 + 0xffffffffu;
    *(volatile U *)(r0 + 0x4u) = r1;
    r0 = 0x0u;
L1e028ce: ;
    return r0;
}
