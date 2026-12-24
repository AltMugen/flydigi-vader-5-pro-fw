/* Scoped Main-to-SI commands 0x31 and 0x33. Other parser commands intentionally
 * excluded. Existing stock checksum, chunk and reply interfaces are retained. */
#include <stdint.h>
extern uint8_t stock_config[];
extern unsigned display_checksum_native(const uint8_t *);
extern unsigned chunk_native(void *,const uint8_t *);
extern void stock_reply_status(unsigned,unsigned);

void chunk_route_native(const uint8_t *frame,unsigned length) {
    if (!frame || length!=32 || frame[0]!=0x5a || frame[1]!=0xa5 ||
        frame[3]!=32 || display_checksum_native(frame+2)!=frame[31]) return;
    unsigned command=frame[2];
    unsigned offset;
    if (command==0x31) offset=60;
    else if (command==0x33) offset=76;
    else return;
    unsigned result=chunk_native(stock_config+offset,frame+4);
    stock_reply_status(command,(result==2 || result==3)?frame[4]:255);
}
