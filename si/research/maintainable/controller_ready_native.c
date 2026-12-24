/* Controller startup handshake. All allocator/RTOS hooks are observed
 * synthetic boundaries in tests; no task actually created or waited. */
#include <stdint.h>
extern uint32_t stock_controller_callback;
extern const uint8_t stock_controller_task_name[];
extern int stock_task_create(uint32_t,const uint8_t*);
extern void *stock_alloc(unsigned);
extern void stock_free(void*);
extern int stock_sem_create(void*,unsigned),stock_sem_pend(void*,unsigned);
extern int stock_post(const uint8_t*,unsigned,unsigned,void*);
void boot_controller_start_native(void){
    stock_controller_callback=0x1e17be8;
    (void)stock_task_create(0x1e18032,stock_controller_task_name);
}
unsigned controller_ready_native(void){
    void *sem=stock_alloc(80);
    /* Original asserts/spins at null; this diagnostic candidate does not
     * claim equivalence to the deliberately excluded allocation failure. */
    if(!sem)return 0;
    (void)stock_sem_create(sem,0);
    if(stock_post(stock_controller_task_name,0x40000c,1,sem)!=0){
        stock_free(sem);return 0;
    }
    (void)stock_sem_pend(sem,0);stock_free(sem);return 1;
}
