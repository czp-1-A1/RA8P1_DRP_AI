#ifndef BOARD_SDRAM_H_
#define BOARD_SDRAM_H_

#include <stdbool.h>

#include "hal_data.h"

fsp_err_t board_sdram_init(void);
bool board_sdram_is_ready(void);
void board_sdram_mark_ready(void);

#endif /* BOARD_SDRAM_H_ */
