typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern B mem_7310[];
extern U ext_1e0026c_2(U, U);
extern U ext_1e00b50_2(U, U);
__attribute__((noinline,used)) U lift_1e00f40(void) {
    U r0 = 0, r1;
    r0 = 0x1u;
    r1 = 0x10u;
    r0 = ext_1e00b50_2(r0, r1);
    return r0;
}
__attribute__((noinline,used)) U lift_1e00f4c(U r0) {
    U r1, r2, r3;
    r1 = *(volatile B *)(r0 + 0x0u);
    r2 = *(volatile B *)(r0 + 0x1u);
    r3 = *(volatile B *)(r0 + 0x2u);
    r1 = r1 << 0x18u;
    r1 = (r1 & ~(0xffu << 16)) | ((r2 & 0xffu) << 16);
    r0 = *(volatile B *)(r0 + 0x3u);
    r1 = (r1 & ~(0xffu << 8)) | ((r3 & 0xffu) << 8);
    r0 = r0 | r1;
    return r0;
}
__attribute__((noinline,used)) U lift_1e00f62(U r0, U r1) {
    U r2, r4, r5;
    r5 = (U)mem_7310;
    r2 = *(volatile U *)(r5 + 0xe4u);
    r4 = r1;
    r1 = 0x1u;
    *(volatile B *)(r2 + 0x2bu) = r1;
    if (r0 == 0x0u) goto L1e00f82;
    r0 = 0x1u;
    r1 = 0x20u;
    r0 = ext_1e0026c_2(r0, r1);
    goto L1e00f84;
L1e00f82: ;
    r0 = lift_1e00f40();
L1e00f84: ;
    r0 = *(volatile U *)(r5 + 0xe4u);
    r1 = 0x0u;
    r0 = r0 + 0x27u;
    *(volatile B *)(r0 + 0x3u) = r1;
    *(volatile B *)(r0 + 0x2u) = r1;
    *(volatile B *)(r0 + 0x1u) = r1;
    *(volatile B *)(r0 + 0x0u) = r1;
    r1 = 0x1u;
    *(volatile B *)(r0 + 0x4u) = r1;
    *(volatile B *)(r0 + 0x5u) = r4;
    return r0;
}
