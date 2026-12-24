/* Scoped select/pair command semantics; update-boot (select group3 with
 * flag128) is deliberately excluded. External storage, delay, event and
 * reset functions are explicit offline fixture boundaries, not executed. */
#include <stdint.h>
extern uint8_t stock_game[],stock_mode_record[];
extern const uint8_t stock_event_channel[];
extern unsigned board_checksum_native(const uint8_t *);
extern void stock_reply_status(unsigned,unsigned);
extern void stock_disconnect(void);
extern void stock_delay(unsigned);
extern void stock_reset(void);
extern int stock_config_write(unsigned,const void *,unsigned);
extern void stock_event_post(const void *,unsigned,unsigned,unsigned);

int save_mode_native(unsigned action) {
    stock_mode_record[0]=0x53;
    stock_mode_record[1]=stock_game[92];
    stock_mode_record[3]=(uint8_t)action;
    return stock_config_write(121,stock_mode_record,4);
}
static inline __attribute__((always_inline)) void reset_mode(void) {
    if (stock_game[440]) {
        stock_disconnect();
        stock_delay(1);
    }
    (void)save_mode_native(1);
    stock_reset();
}
void select_mode_native(unsigned group,unsigned action) {
    stock_game[61]=0;
    if (*(uint32_t *)(stock_game+500)) {
        if (!stock_game[348] || (stock_game[224]&1)) return;
    }
    if (group==4) {
        stock_game[92]=20;
        stock_game[1326]=stock_game[1327]=1;
        stock_game[97]=1;
        stock_game[512]=1;
        *(uint32_t *)(stock_game+500)=1;
        stock_event_post(stock_event_channel,0x400004,0,0);
    } else if (group==1 || group==2) {
        stock_game[92]=(uint8_t)(group==1?18:19);
        stock_game[61]=1;
        if (action==1) reset_mode();
        else if (action==3) {
            *(uint32_t *)(stock_game+360)|=0x10000;
            stock_game[97]=17;
            stock_game[512]=1;
            *(uint32_t *)(stock_game+500)=3;
            stock_event_post(stock_event_channel,0x400007,0,0);
        }
    }
}
void select_pair_native(const uint8_t *frame,unsigned length) {
    if (!frame || length!=32 || frame[0]!=0x5a || frame[1]!=0xa5 ||
        frame[3]!=32 || board_checksum_native(frame+2)!=frame[31]) return;
    unsigned command=frame[2];
    if (command==0x22) {
        stock_reply_status(command,1);
        if (frame[4]==2) reset_mode();
    } else if (command==0x20) {
        stock_reply_status(command,1);
        unsigned group=frame[4],action=frame[5];
        if ((group==1 || group==2 || group==4) && (action==1 || action==2))
            select_mode_native(group,action==1?3:1);
        else if (group==5 && stock_game[348]) stock_game[496]=1;
        /* group3 active boot/reset cannot be executed by this scoped model. */
    }
}
