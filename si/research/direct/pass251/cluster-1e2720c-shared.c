typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern U ext_1e1cc72_4(U, U, U, U);
extern U ext_1e2abb4_2(U);
__attribute__((noinline,used)) U lift_1e271dc(U r0) {
    U r1, r2, r3, r4;
    r4 = r0;
    r0 = *(volatile U *)(r4 + 0x74u);
    r1 = *(volatile B *)(r0 + 0x13u);
    r1 = r1 | 0x2u;
    *(volatile B *)(r0 + 0x13u) = r1;
    r0 = *(volatile H *)(r4 + 0xcu);
    if (r0 == 0x0u) goto L1e271fa;
    r0 = ext_1e2abb4_2(r0);
    r0 = 0x0u;
    *(volatile H *)(r4 + 0xcu) = r0;
L1e271fa: ;
    r1 = 0x1e14596u;
    r2 = 0x1eu;
    r3 = 0x1u;
    r0 = r4;
    return ext_1e1cc72_4(r0, r1, r2, r3);
}
__attribute__((noinline,used)) U lift_1e2720c(U r0) {
    U r1, r4;
    r4 = r0;
    r0 = 0x0u;
    *(volatile H *)(r4 + 0xcu) = r0;
    r0 = *(volatile B *)(r4 + 0x4eu);
    if ((r0 & 0x24) != 0x0u) goto L1e27232;
    r0 = r4;
    r0 = lift_1e271dc(r0);
    r1 = 0x27u;
    r0 = r4 + 0x28u;
    *(volatile B *)(r0 + 0x1u) = r1;
    r1 = *(volatile B *)(r0 + 0x2u);
    if (r1 != 0x0u) goto L1e27232;
    r1 = 0x7u;
    *(volatile B *)(r0 + 0x0u) = r1;
L1e27232: ;
    return r0;
}
