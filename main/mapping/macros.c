#include "layer.h"

enum { PLAYER_IDLE, PLAYER_START, PLAYER_RUNNING, PLAYER_DELAY };

void reset_macros(const MappingConfig *config, MappingRuntime *rt)
{
    if (!config || !rt)
        return;
    for (int i = 0; i < 4; ++i) {
        MacroPlayer *player = &rt->players[i];
        player->owners = 0;
        player->id = 0;
        player->active = PLAYER_IDLE;
        player->elapsed = 0;
        player->stopping = 0;
        player->source = KEY_COUNT;
        player->held = 0;
    }
}

void remove_macro_owner(const MappingConfig *config, MappingRuntime *rt, uint8_t id, uint8_t source)
{
    if (config->version >= 10 && source < 64) {
        for (int i = 0; i < 4; ++i) {
            MacroPlayer *player = &rt->players[i];
            if (player->active && player->id == id) {
                player->owners &= ~(UINT64_C(1) << source);
                if (player->owners)
                    return;
            }
        }
    }
    stop_macro(config, rt, id);
}
