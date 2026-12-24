/* Normal no-profile-gesture service front. Actual Main input map cannot
 * produce internal bit19 in this path. Concurrent gesture injection and
 * the complete task remain outside scope. Local rumble output is genuine
 * stock RTS, not physical motor movement. */
#include <stdint.h>
extern uint8_t stock_game[];
extern void service_link_front_native(void);
extern unsigned rumble_output_noop_native(unsigned,unsigned);
static inline void publish(uint8_t *g) {
    (void)rumble_output_noop_native(g[58],g[59]);
}
static inline void pulse_side(uint8_t *g,unsigned side) {
    unsigned hold=28+side,raw=32+side,aux=39+side,output=58+side;
    unsigned active=304+4*side,limit=35+2*side;
    if (g[hold]) {
        g[aux]=0;
        if (--g[hold]) return;
    } else if (!g[raw]) {
        if (g[aux]<=2) ++g[aux];
        else {g[output]=0;publish(g);g[active]=0;}
        return;
    } else g[aux]=0;
    int min=g[limit],max=g[limit+1];
    g[output]=(uint8_t)(min+(int)g[raw]*(max-min)/255);
    publish(g);
}
void __attribute__((noinline)) service_normal_rumble_native(void) {
    uint8_t *g=stock_game;
    if (!g[444] && !(*(uint32_t *)(g+328)&128u)) {
        g[58]=g[59]=0;
        return;
    }
    if (g[290]&8u) return; /* outside scoped no-chord path */
    g[316]=0;
    if (g[320]) g[320]=0;
    if (!g[30] && (g[312]&1)) g[312]=0;
    pulse_side(g,0);pulse_side(g,1);
    for (unsigned side=0;side<2;side++) {
        unsigned timeout=30+side;
        if (g[timeout] && --g[timeout]==0) {
            g[58+side]=g[32+side]=g[39+side]=0;
            publish(g);
        }
    }
}
static inline void activity(uint8_t *g) {
    *(uint16_t *)(g+138)=0;
    *(uint32_t *)(g+328)|=8;
}
void __attribute__((noinline)) service_activity_native(void) {
    uint8_t *g=stock_game;
    uint32_t buttons=*(uint32_t *)(g+288),axes=0;
    if (buttons!=*(uint32_t *)(g+296)) {
        *(uint32_t *)(g+296)=buttons;activity(g);
    }
    axes=(uint32_t)g[17]|((uint32_t)g[18]<<8)|((uint32_t)g[19]<<16)|((uint32_t)g[20]<<24);
    if (axes!=*(uint32_t *)(g+300)) {
        if (g[24]) {g[24]=0;*(uint32_t *)(g+300)=axes;activity(g);}
        else g[24]=1;
    }
    if (g[12]!=g[25]) {g[25]=g[12];activity(g);}
    if (g[13]!=g[26]) {g[26]=g[13];activity(g);}
    unsigned nibble=((buttons>>15)&1)|((buttons>>13)&2)|((buttons>>11)&4)|((buttons>>9)&8);
    static const uint8_t hat[16]={15,0,2,1,4,15,3,15,6,7,15,15,5,15,15,15};
    g[11]=hat[nibble];
}
void service_normal_front_native(void) {
    service_link_front_native();
    service_normal_rumble_native();
    service_activity_native();
}
