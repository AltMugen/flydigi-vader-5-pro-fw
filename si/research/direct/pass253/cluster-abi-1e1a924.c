typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern U ext_1e003ac_0(void);
extern U ext_1e0e624_1(U);
extern U ext_1e0e632_2(U,U);
extern U ext_1e19960_3(U, U, U);
extern U ext_1e2aad0_2(U, U);
static __attribute__((noinline,used)) U lift_1e1a900(U r0) {
    U r1, r4;
    r4 = r0;
    r0 = 0xcu;
    r0 = ext_1e0e624_1(r0);
    if (r0 == 0x0u) goto L1e1a91e;
    r1 = 0x1e1aa64u;
    U old_1e1a916_1 = r1;
    r1 = r4 + 0xdcu;
    *(volatile U *)(r0 + 0x8u) = old_1e1a916_1;
    return ext_1e0e632_2(r0,r1);
L1e1a91e: ;
    r0 = ext_1e003ac_0();
L1e1a922: ;
    goto L1e1a922;
}
static __attribute__((noinline,used)) void lift_1e1a924(U r0) {
    U r1, r2, r4;
    r4 = r0;
    r0 = *(volatile U *)(r4 + 0x0u);
    r2 = r4 + 0x12u;
    r1 = 0x7u;
    r0 = ext_1e19960_3(r0, r1, r2);
    r0 = *(volatile U *)(r4 + 0x0u);
    r1 = 0x12u;
    r2 = 0x0u;
    r0 = ext_1e19960_3(r0, r1, r2);
    r0 = *(volatile U *)(r4 + 0x6cu);
    if ((r0 & 0x1) != 0x0u) {
        r0 = r0 & 0xfffffffeu;
        *(volatile U *)(r4 + 0x6cu) = r0;
    }
    r0 = r4;
    r0 = lift_1e1a900(r0);
    r0 = *(volatile U *)(r4 + 0xf8u);
    if (r0 == 0x0u) goto L1e1a962;
    r1 = *(volatile H *)(r4 + 0x20u);
    r0 = (H)(r0 >> 0);
    r1 = r1 * 0xau;
    r0 = ext_1e2aad0_2(r0, r1);
L1e1a962: ;
    return;
}
