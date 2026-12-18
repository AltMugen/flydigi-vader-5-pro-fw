#include "board.h"
#include "driver/spi.h"

static void spi_complete(void)
{
}

void board_spi_init(void)
{
    SpiConfig config;
    config.callback = spi_complete;
    spi_configure(&config);
    spi_init();
}
