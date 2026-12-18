/* Main processor startup. The scheduler runs cooperatively after boot. */
void board_init(void);
void devices_init(void);
void status_init(void);
void services_init(void);
void wait_for_startup(void);
void scheduler_run(void);

int main(void)
{
    board_init();
    devices_init();
    status_init();
    services_init();
    wait_for_startup();
    scheduler_run();
    return 0;
}
