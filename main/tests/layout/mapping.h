#include "mapping/layer.h"
#include "mapping/runtime.h"

static inline void layout_mapping(void)
{
    OFFSET(ActionQueue, count);
    SIZE(Activator);
    SIZE(ButtonState);
    OFFSET(ButtonState, down);
    OFFSET(ButtonState, edge);
    OFFSET(ButtonState, gesture);
    OFFSET(ButtonState, latched);
    SIZE(MacroPlayer);
    OFFSET(MacroPlayer, active);
    OFFSET(MacroPlayer, held);
    OFFSET(MacroPlayer, owners);
    OFFSET(MappingConfig, hold_ms);
    OFFSET(MappingConfig, layer_count);
    OFFSET(MappingConfig, version);
    OFFSET(MappingLayer, actions);
    OFFSET(MappingLayer, activator_count);
    OFFSET(MappingLayer, activators);
    OFFSET(MappingLayer, consumed);
    OFFSET(MappingLayer, features);
    OFFSET(MappingLayer, keys);
    OFFSET(MappingLayer, macro_count);
    OFFSET(MappingLayer, macro_index);
    OFFSET(MappingLayer, macros);
    OFFSET(MappingLayer, mapped);
    OFFSET(MappingLayer, shift_key);
    OFFSET(MappingLayer, sticks);
    OFFSET(MappingLayer, triggers);
    SIZE(MappingLayer);
    SIZE(StickZones);
    SIZE(TriggerZones);
    OFFSET(MappingResult, has_keyboard);
    OFFSET(MappingResult, keyboard);
    OFFSET(MappingResult, keyboard.count);
    OFFSET(MappingResult, lt);
    OFFSET(MappingResult, media);
    OFFSET(MappingRuntime, buttons);
    OFFSET(MappingRuntime, events);
    OFFSET(MappingRuntime, events.count);
    OFFSET(MappingRuntime, held);
    OFFSET(MappingRuntime, holds);
    OFFSET(MappingRuntime, keys[0].down);
    OFFSET(MappingRuntime, mouse_x);
    OFFSET(MappingRuntime, pending);
    OFFSET(MappingRuntime, players);
    OFFSET(MappingRuntime, players[0].active);
    OFFSET(MappingRuntime, players[0].held);
    OFFSET(MappingRuntime, players[0].stopping);
    OFFSET(MappingRuntime, players[1].held);
    OFFSET(MappingRuntime, result);
    OFFSET(MappingRuntime, result.analog.move_x);
    OFFSET(MappingRuntime, result.has_analog);
    OFFSET(MappingRuntime, result.has_keyboard);
    OFFSET(MappingRuntime, time);
    OFFSET(MappingRuntime, trigger_down);
    OFFSET(MappingRuntime, turbo[0].owners);
    OFFSET(MappingRuntime, turbo[0].phase);
    OFFSET(MappingRuntime, turbo[1].phase);
    OFFSET(MappingRuntime, zones.stick_active);
    OFFSET(MappingRuntime, zones.trigger_active);
}
