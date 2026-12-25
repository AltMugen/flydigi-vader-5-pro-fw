typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
extern U ext_1e0cf38_3(U, U, U);
void lift_1e29844(U r0, U r1, U r2) {
    U r4, r5, r6, r7, r8;
    r4 = r2;
    r5 = r1;
    r8 = r0;
    r0 = 0x20u;
    goto L1e2986e;
L1e29850: ;
    r6 = r7;
    if (r7 >= 0x20u) {
        r6 = 0x20u;
    }
    r0 = r4 >> 0x2u;
    r0 = r0 ^ r8;
    r0 = (H)(r0 >> 0);
    r1 = r5;
    r2 = r6;
    r0 = ext_1e0cf38_3(r0, r1, r2);
    r0 = r7 - r6;
    r4 = r4 + r6;
    r5 = r5 + r6;
L1e2986e: ;
    r7 = (H)(r0 >> 0);
    if (r7 != 0x0u) goto L1e29850;
    return;
}
