typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern U ext_198_0(void);
extern B mem_11980[];
extern B mem_11984[];
extern B mem_11988[];
extern B mem_1198c[];
extern B mem_1199c[];
extern B mem_119a0[];
extern B mem_119a4[];
extern B mem_119a8[];
extern B mem_6144[];
__attribute__((noinline,used)) U lift_1e2ee3e(U r0, U r1, U r2) {
    U r3, r4, r5;
    r4 = 0x0u;
    goto L1e2ee50;
L1e2ee44: ;
    r5 = r3 + 0x1u;
    r5 = r0 / r5;
    if (r5 <= r1) goto L1e2ee56;
    r4 = r4 + 0x1u;
L1e2ee50: ;
    r3 = (B)(r4 >> 0);
    if (r3 <= r2) goto L1e2ee44;
L1e2ee56: ;
    r0 = r3;
    return r0;
}
__attribute__((noinline,used)) U lift_1e2ee5a(U r0) {
    U r1, r2;
    r1 = (U)mem_1199c;
    r1 = *(volatile B *)(r1 + 0x0u);
    r1 = r1 * 0x14u;
    r2 = (U)mem_6144;
    r1 = r1 + r2;
    r1 = *(volatile U *)(r1 + 0x4u);
    r2 = 0xffu;
    return lift_1e2ee3e(r0, r1, r2);
}
__attribute__((noinline,used)) U lift_1e2ee74(U r0, U r1) {
    U r2, r4, r5, r6, r7;
    r4 = r1;
    r5 = r0;
    if (r4 != 0x0u) goto L1e2ee80;
    r0 = ext_198_0();
L1e2ee80: ;
    r0 = (U)mem_1199c;
    r0 = *(volatile B *)(r0 + 0x0u);
    r6 = r0 * 0x14u;
    r0 = (U)mem_6144;
    r1 = *(volatile U *)(r6 + r0);
    r6 = r6 + r0;
    r2 = 0x7u;
    r0 = r5;
    r0 = lift_1e2ee3e(r0, r1, r2);
    r1 = (U)mem_11980;
    *(volatile B *)(r1 + 0x0u) = r0;
    r0 = r0 + 0x1u;
    r5 = r5 / r0;
    r1 = *(volatile U *)(r6 + 0xcu);
    r0 = (U)mem_119a0;
    U old_1e2eeb4_0 = r0;
    r0 = r5;
    *(volatile U *)(old_1e2eeb4_0 + 0x0u) = r5;
    r2 = 0xffu;
    r0 = lift_1e2ee3e(r0, r1, r2);
    r1 = (U)mem_11984;
    U old_1e2eec4_1 = r1;
    r1 = r5 / r4;
    *(volatile B *)(old_1e2eec4_1 + 0x0u) = r0;
    r0 = r1 + 0xffu;
    r4 = 0x0u;
    if ((r1 & 0xFF) != 0x0u) {
        r4 = r0;
    }
    r7 = (B)(r4 >> 0);
    r0 = r5;
    r0 = lift_1e2ee5a(r0);
    if (r7 <= r0) {
        r4 = r0;
    }
    r0 = (B)(r4 >> 0);
    r1 = (U)mem_11988;
    *(volatile H *)(r1 + 0x0u) = r0;
    r0 = r0 + 0x1u;
    r4 = r5 / r0;
    r1 = *(volatile U *)(r6 + 0x8u);
    r0 = (U)mem_119a4;
    U old_1e2eef8_0 = r0;
    r0 = r4;
    *(volatile U *)(old_1e2eef8_0 + 0x0u) = r4;
    r2 = 0x7u;
    r0 = lift_1e2ee3e(r0, r1, r2);
    r1 = (U)mem_1198c;
    *(volatile B *)(r1 + 0x0u) = r0;
    r0 = r0 + 0x1u;
    r0 = r4 / r0;
    r1 = (U)mem_119a8;
    *(volatile U *)(r1 + 0x0u) = r0;
    return r0;
}
