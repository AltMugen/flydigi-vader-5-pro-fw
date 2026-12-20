#include "mapping/macros.h"
#include "mapping/activation.h"
#include "mapping/layers.h"

/* MacroPlayer.active. START is the sample on which the macro was started. */
typedef enum { PLAYER_IDLE, PLAYER_START, PLAYER_RUNNING, PLAYER_DELAY } PlayerState;

/* Macro.mode: what happens after the last step, and what a stop request does.
 * ONCE and FINISH_REPEAT play the round to its end, REPEAT and HOLD stop at
 * once. */
typedef enum { MACRO_ONCE, MACRO_REPEAT, MACRO_FINISH_REPEAT, MACRO_HOLD } MacroMode;

/* MacroStep.event */
typedef enum { STEP_PRESS, STEP_RELEASE } StepEvent;

static inline const Macro *find_macro(const MappingLayer *current, uint8_t id)
{
    if (!current)
        return NULL;
    for (int i = 0; i < current->macro_count; ++i) {
        const Macro *macro = current->macro_index[i];
        if (macro && macro->id == id)
            return macro;
    }
    return NULL;
}

static _Bool advance_macro(MappingRuntime *rt, MacroPlayer *player, const MappingLayer *current)
{
    if (!rt || !current || !player->active)
        return 0;
    const Macro *macro = find_macro(current, player->id);
    if (!macro)
        return 0;

    uint16_t duration = 0;
    for (int i = 0; i < macro->count; ++i) {
        uint8_t event = macro->steps[i].event;
        Action action = macro->steps[i].action;
        uint16_t when = macro->steps[i].time;

        if (when > duration)
            duration = when;
        if (when <= player->elapsed && player->next <= i) {
            if (action.type == ACTION_BUTTON) {
                uint8_t button = action.code;
                if (event == STEP_PRESS)
                    player->held |= 1u << button;
                else if (event == STEP_RELEASE)
                    player->held &= ~(1u << button);
            } else {
                if (event == STEP_PRESS)
                    press_macro_action(rt, &action);
                else if (event == STEP_RELEASE)
                    release_macro_action(rt, &action);
            }
            player->next = i + 1;
        }
    }
    return player->elapsed >= duration;
}

static void release_macro(MacroPlayer *player, MappingRuntime *rt, const MappingLayer *current)
{
    if (!player)
        return;
    player->held = 0;
    if (!rt || !current)
        return;
    const Macro *macro = find_macro(current, player->id);
    if (!macro)
        return;
    for (int i = 0; i < macro->count; ++i) {
        Action action = macro->steps[i].action;
        if (action.type != ACTION_BUTTON)
            release_macro_action(rt, &action);
    }
}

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

static inline MacroPlayer *get_player(MappingRuntime *rt, uint8_t id)
{
    if (!rt)
        return NULL;
    for (int i = 0; i < 4; ++i) {
        if (rt->players[i].id == id && rt->players[i].active)
            return &rt->players[i];
    }
    for (int i = 0; i < 4; ++i) {
        if (!rt->players[i].active) {
            rt->players[i].id = id;
            return &rt->players[i];
        }
    }
    return NULL;
}

void start_macro(const MappingConfig *config, MappingRuntime *rt, uint8_t id, uint8_t source)
{
    if (!config || !rt)
        return;
    const MappingLayer *current = active_layer(config, rt);
    if (!current || !find_macro(current, id))
        return;

    MacroPlayer *player = get_player(rt, id);
    if (!player)
        return;

    /* XMUL v10 allows multiple sources to share a running sequence. */
    if (config->version >= 10 && source < OWNER_LIMIT) {
        uint64_t owner = UINT64_C(1) << source;
        if (player->active) {
            player->owners |= owner;
            player->stopping = 0;
            return;
        }
        player->owners = owner;
    }
    player->source = source;
    player->active = PLAYER_START;
    player->elapsed = 0;
    player->stopping = 0;
    player->held = 0;
    player->next = 0;
}

static void cancel_player(MacroPlayer *player, MappingRuntime *rt, const MappingLayer *current)
{
    player->active = PLAYER_IDLE;
    player->stopping = 0;
    player->elapsed = 0;
    player->next = 0;
    release_macro(player, rt, current);
}

void stop_macro(const MappingConfig *config, MappingRuntime *rt, uint8_t id)
{
    if (!config || !rt)
        return;
    const MappingLayer *current = active_layer(config, rt);
    if (!current)
        return;
    for (int i = 0; i < 4; ++i) {
        MacroPlayer *player = &rt->players[i];
        if (!player->active || player->id != id)
            continue;
        const Macro *macro = find_macro(current, player->id);
        if (!macro)
            continue;
        if (macro->mode == MACRO_REPEAT || macro->mode == MACRO_HOLD)
            cancel_player(player, rt, current);
        else
            player->stopping = 1;
    }
}

static inline uint16_t macro_duration(const Macro *macro)
{
    uint16_t duration = 0;
    for (int i = 0; i < macro->count; ++i) {
        if (macro->steps[i].time > duration)
            duration = macro->steps[i].time;
    }
    return duration;
}

/* The player has played the last step of its macro. The mode decides whether
 * it stops, waits for the next round or keeps its outputs held. */
static void finish_cycle(MacroPlayer *player, const Macro *macro, MappingRuntime *rt,
                         const MappingLayer *current)
{
    switch (macro->mode) {
        case MACRO_ONCE:
            /* Keep zero-duration actions visible for one sample. */
            if (!player->elapsed && !macro_duration(macro)) {
                player->active = PLAYER_RUNNING;
            } else {
                player->active = PLAYER_IDLE;
                release_macro(player, rt, current);
            }
            break;
        case MACRO_REPEAT:
        case MACRO_FINISH_REPEAT:
            if (player->stopping) {
                player->active = PLAYER_IDLE;
                player->stopping = 0;
            } else {
                player->elapsed = 0;
                player->active = PLAYER_DELAY;
            }
            release_macro(player, rt, current);
            break;
        case MACRO_HOLD:
            player->active = PLAYER_RUNNING;
            break;
        default:
            break;
    }
}

/* The first sample of a macro plays the steps at time zero without advancing
 * the clock. */
static void play_macro(MacroPlayer *player, const Macro *macro, MappingRuntime *rt,
                       const MappingLayer *current, uint32_t elapsed)
{
    if (player->active == PLAYER_RUNNING)
        player->elapsed += elapsed;
    if (advance_macro(rt, player, current))
        finish_cycle(player, macro, rt, current);
    else if (player->active == PLAYER_START)
        player->active = PLAYER_RUNNING;
}

/* Between two rounds of a repeating macro. */
static void wait_macro(MacroPlayer *player, const Macro *macro, MappingRuntime *rt,
                       const MappingLayer *current, uint32_t elapsed)
{
    player->elapsed += elapsed;
    if (player->stopping) {
        player->active = PLAYER_IDLE;
        player->stopping = 0;
    } else if (player->elapsed >= macro->interval) {
        player->elapsed = 0;
        player->next = 0;
        player->active = PLAYER_RUNNING;
        advance_macro(rt, player, current);
    }
}

void run_macros(const MappingConfig *config, MappingRuntime *rt, MappingResult *out,
                uint32_t elapsed)
{
    if (!config || !rt || !out)
        return;
    const MappingLayer *current = active_layer(config, rt);
    if (!current)
        return;

    for (int i = 0; i < 4; ++i) {
        MacroPlayer *player = &rt->players[i];
        if (!player->active)
            continue;
        const Macro *macro = find_macro(current, player->id);
        if (!macro) {
            player->active = PLAYER_IDLE;
            continue;
        }

        if (player->active == PLAYER_START || player->active == PLAYER_RUNNING)
            play_macro(player, macro, rt, current, elapsed);
        else if (player->active == PLAYER_DELAY)
            wait_macro(player, macro, rt, current, elapsed);
    }
}

void remove_macro_owner(const MappingConfig *config, MappingRuntime *rt, uint8_t id, uint8_t source)
{
    if (config->version >= 10 && source < OWNER_LIMIT) {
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
