#include "board_sdram.h"

void R_BSP_SdramInit(bool init_memory);

static bool g_board_sdram_ready = false;

fsp_err_t board_sdram_init(void)
{
    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;

    if (!g_board_sdram_ready)
    {
        R_BSP_SdramInit(true);
        g_board_sdram_ready = true;
    }

    FSP_CRITICAL_SECTION_EXIT;

    return FSP_SUCCESS;
}

bool board_sdram_is_ready(void)
{
    return g_board_sdram_ready;
}

void board_sdram_mark_ready(void)
{
    g_board_sdram_ready = true;
}
