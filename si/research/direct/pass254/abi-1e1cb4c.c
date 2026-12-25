typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern U ext_1e2ac18_2(U, U);
extern U ext_2442_2(U, U);

U lift_1e1cb4c(U r0) {
    U r1, r2, r4, r5, r6;
    r4 = r0 + 0x18u;
    r5 = 0xa95cu;
    r6 = 0x114ccu;
    goto L1e1cb64;
L1e1cb5e: ;
    r0 = r6;
    r0 = ext_2442_2(r0, r1);
L1e1cb64: ;
    r0 = r5;
    r1 = r4;
    r0 = ext_1e2ac18_2(r0, r1);
    r1 = 0x0u;
    if (r0 == 0x0u) goto L1e1cb5e;
    *(volatile H *)(r0 + 0xau) = r1;
    *(volatile U *)(r0 + 0x0u) = r1;
    r2 = *(volatile B *)(r0 + 0x5u);
    U old_1e1cb7a_1 = r1;
    r1 = r2 & 0xffffffe0u;
    *(volatile B *)(r0 + 0x4u) = old_1e1cb7a_1;
    *(volatile B *)(r0 + 0x5u) = r1;
    r1 = r0 + 0xcu;
    *(volatile U *)(r0 + 0xcu) = r1;
    *(volatile U *)(r0 + 0x10u) = r1;
    return r0;
}
