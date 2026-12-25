typedef unsigned int U;
typedef unsigned long long W;
typedef signed long long SW;
typedef signed int S;
typedef unsigned char B;
typedef unsigned short H;
_Static_assert(sizeof(void*)==4 && sizeof(U)==4 && sizeof(H)==2,"target");
B lift_1e0fdc0(U r0) {
    U r1;
    r1 = r0 << 0x1u;
    r0 = (signed char)(r0 >> 0);
    r0 = r0 >> 0x7u;
    r0 = r0 & 0x1bu;
    r0 = r0 ^ r1;
    r0 = (B)(r0 >> 0);
    return r0;
}
