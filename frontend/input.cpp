/*
    This file is part of the Iris PlayStation 2 emulator project.
    Hosted at https://github.com/allkern/iris

    MIT License

    Copyright (c) 2026 Allkern/Lycoder (Lisandro Alarcón)

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.
*/

#include <filesystem>
#include <string>

#include "iris.hpp"
#include "imgui.hpp"
#include "ee/vu_def.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "ps2.hpp"
#include "kp2/p2io.hpp"
#include "kp1/p1io.hpp"

constexpr unsigned char g_gamecontrollerdb_data[] = {
#embed "../deps/SDL_GameControllerDB/gamecontrollerdb.txt"
};
constexpr unsigned int g_gamecontrollerdb_size = sizeof(g_gamecontrollerdb_data);

namespace iris {

void KeyboardDevice::handle_event(Instance* iris, SDL_Event* event) {
    auto ievent = input::sdl_event_to_input_event(event);
    auto action = input::get_input_action(iris, m_slot, ievent.u64);

    if (!action)
        return;

    input::execute_action(iris, *action, m_slot, event->type == SDL_EVENT_KEY_DOWN ? 1.0f : 0.0f);
}

void GamepadDevice::handle_event(Instance* iris, SDL_Event* event) {
    auto ievent = input::sdl_event_to_input_event(event);
    auto action = input::get_input_action(iris, m_slot, ievent.u64);

    if (!action)
        return;

    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        input::execute_action(iris, *action, m_slot, 1.0f);
    } else if (event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        input::execute_action(iris, *action, m_slot, 0.0f);
    } else if (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        // Convert from -32768->32767 to -1.0->1.0 and take absolute value
        float value = fabs(event->gaxis.value / 32767.0f);

        input::execute_action(iris, *action, m_slot, value);
    }
}

}

namespace iris::input {

void load_db_default(Instance* iris) {
    SDL_IOStream* ios = SDL_IOFromConstMem(g_gamecontrollerdb_data, g_gamecontrollerdb_size);

    SDL_AddGamepadMappingsFromIO(ios, true);
}

bool load_db_from_file(Instance* iris, const char* path) {
    if (SDL_AddGamepadMappingsFromFile(path) == -1)
        return false;

    return true;
}

#define IEVENT(event, id, mod) \
    (((uint64_t)event << 32) | (((id & 0xf0000fff) | ((mod & 0xffff) << 12)) & 0xffffffff))

static void build_default_mapping(Mapping& map, int id) {
    if (id == 0) {
        map.name = "Keyboard (default)";

        map.map.clear();

        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_X     , SDL_KMOD_NONE), IRIS_DS_BT_CROSS);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_A     , SDL_KMOD_NONE), IRIS_DS_BT_SQUARE);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_W     , SDL_KMOD_NONE), IRIS_DS_BT_TRIANGLE);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_D     , SDL_KMOD_NONE), IRIS_DS_BT_CIRCLE);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_RETURN, SDL_KMOD_NONE), IRIS_DS_BT_START);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_S     , SDL_KMOD_NONE), IRIS_DS_BT_SELECT);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_UP    , SDL_KMOD_NONE), IRIS_DS_BT_UP);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_DOWN  , SDL_KMOD_NONE), IRIS_DS_BT_DOWN);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_LEFT  , SDL_KMOD_NONE), IRIS_DS_BT_LEFT);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_RIGHT , SDL_KMOD_NONE), IRIS_DS_BT_RIGHT);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_Q     , SDL_KMOD_NONE), IRIS_DS_BT_L1);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_E     , SDL_KMOD_NONE), IRIS_DS_BT_R1);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_1     , SDL_KMOD_NONE), IRIS_DS_BT_L2);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_3     , SDL_KMOD_NONE), IRIS_DS_BT_R2);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_Z     , SDL_KMOD_NONE), IRIS_DS_BT_L3);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_C     , SDL_KMOD_NONE), IRIS_DS_BT_R3);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_I     , SDL_KMOD_NONE), IRIS_DS_AX_LEFTV_POS);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_J     , SDL_KMOD_NONE), IRIS_DS_AX_LEFTH_NEG);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_K     , SDL_KMOD_NONE), IRIS_DS_AX_LEFTV_NEG);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_L     , SDL_KMOD_NONE), IRIS_DS_AX_LEFTH_POS);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_T     , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTV_POS);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_F     , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTH_NEG);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_G     , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTV_NEG);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_H     , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTH_POS);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_MINUS , SDL_KMOD_NONE), IRIS_S14X_SW_SERVICE);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_0     , SDL_KMOD_NONE), IRIS_S14X_SW_TEST);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_9     , SDL_KMOD_NONE), IRIS_S14X_SW_ENTER);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_8     , SDL_KMOD_NONE), IRIS_S14X_SW_UP);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_7     , SDL_KMOD_NONE), IRIS_S14X_SW_DOWN);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_1     , SDL_KMOD_LSHIFT), IRIS_S14X_SW_P1_START);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_2     , SDL_KMOD_LSHIFT), IRIS_S14X_SW_P2_START);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_3     , SDL_KMOD_LSHIFT), IRIS_S14X_SW_P3_START);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_4     , SDL_KMOD_LSHIFT), IRIS_S14X_SW_P4_START);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_5     , SDL_KMOD_NONE), IRIS_S2X6_SW_COIN1);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_6     , SDL_KMOD_NONE), IRIS_S2X6_SW_COIN2);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_2     , SDL_KMOD_NONE), IRIS_S2X6_SW_TEST);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_P     , SDL_KMOD_NONE), IRIS_P2IO_SW_CARD1);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_O     , SDL_KMOD_NONE), IRIS_P2IO_SW_CARD2);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_1       , SDL_KMOD_NONE), IRIS_RM_DIGIT_1);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_2       , SDL_KMOD_NONE), IRIS_RM_DIGIT_2);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_3       , SDL_KMOD_NONE), IRIS_RM_DIGIT_3);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_4       , SDL_KMOD_NONE), IRIS_RM_DIGIT_4);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_5       , SDL_KMOD_NONE), IRIS_RM_DIGIT_5);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_6       , SDL_KMOD_NONE), IRIS_RM_DIGIT_6);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_7       , SDL_KMOD_NONE), IRIS_RM_DIGIT_7);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_8       , SDL_KMOD_NONE), IRIS_RM_DIGIT_8);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_9       , SDL_KMOD_NONE), IRIS_RM_DIGIT_9);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_0       , SDL_KMOD_NONE), IRIS_RM_DIGIT_0);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_ENTER   , SDL_KMOD_NONE), IRIS_RM_ENTER);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_PLUS    , SDL_KMOD_NONE), IRIS_RM_PLAY);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_MINUS   , SDL_KMOD_NONE), IRIS_RM_STOP);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_MULTIPLY, SDL_KMOD_NONE), IRIS_RM_PAUSE);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_DIVIDE  , SDL_KMOD_NONE), IRIS_RM_DISPLAY);
        map.map.insert(IEVENT(EventType::KEYBOARD, SDLK_KP_PERIOD  , SDL_KMOD_NONE), IRIS_RM_RETURN);
    } else {
        map.name = "Gamepad (default)";

        map.map.clear();

        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_SOUTH         , SDL_KMOD_NONE), IRIS_DS_BT_CROSS);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_WEST          , SDL_KMOD_NONE), IRIS_DS_BT_SQUARE);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_NORTH         , SDL_KMOD_NONE), IRIS_DS_BT_TRIANGLE);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_EAST          , SDL_KMOD_NONE), IRIS_DS_BT_CIRCLE);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_START         , SDL_KMOD_NONE), IRIS_DS_BT_START);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_BACK          , SDL_KMOD_NONE), IRIS_DS_BT_SELECT);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_DPAD_UP       , SDL_KMOD_NONE), IRIS_DS_BT_UP);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_DPAD_DOWN     , SDL_KMOD_NONE), IRIS_DS_BT_DOWN);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_DPAD_LEFT     , SDL_KMOD_NONE), IRIS_DS_BT_LEFT);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_DPAD_RIGHT    , SDL_KMOD_NONE), IRIS_DS_BT_RIGHT);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_LEFT_SHOULDER , SDL_KMOD_NONE), IRIS_DS_BT_L1);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_KMOD_NONE), IRIS_DS_BT_R1);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_LEFT_STICK    , SDL_KMOD_NONE), IRIS_DS_BT_L3);
        map.map.insert(IEVENT(EventType::GAMEPAD_BUTTON  , SDL_GAMEPAD_BUTTON_RIGHT_STICK   , SDL_KMOD_NONE), IRIS_DS_BT_R3);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_POS, SDL_GAMEPAD_AXIS_LEFT_TRIGGER    , SDL_KMOD_NONE), IRIS_DS_BT_L2);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_POS, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER   , SDL_KMOD_NONE), IRIS_DS_BT_R2);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_POS, SDL_GAMEPAD_AXIS_LEFTY           , SDL_KMOD_NONE), IRIS_DS_AX_LEFTV_POS);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_NEG, SDL_GAMEPAD_AXIS_LEFTY           , SDL_KMOD_NONE), IRIS_DS_AX_LEFTV_NEG);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_POS, SDL_GAMEPAD_AXIS_LEFTX           , SDL_KMOD_NONE), IRIS_DS_AX_LEFTH_POS);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_NEG, SDL_GAMEPAD_AXIS_LEFTX           , SDL_KMOD_NONE), IRIS_DS_AX_LEFTH_NEG);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_POS, SDL_GAMEPAD_AXIS_RIGHTY          , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTV_POS);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_NEG, SDL_GAMEPAD_AXIS_RIGHTY          , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTV_NEG);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_POS, SDL_GAMEPAD_AXIS_RIGHTX          , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTH_POS);
        map.map.insert(IEVENT(EventType::GAMEPAD_AXIS_NEG, SDL_GAMEPAD_AXIS_RIGHTX          , SDL_KMOD_NONE), IRIS_DS_AX_RIGHTH_NEG);
    }
}

void init_default_mapping(Instance* iris, int id) {
    build_default_mapping(iris->input.input_maps[id], id);
}

bool init(Instance* iris) {
    if (!iris->paths.gcdb_path.size()) {
        iris_info(&iris->log.input, "Adding default database");

        load_db_default(iris);
    } else {
        iris_info(&iris->log.input, "Adding database from file \'{}\'", iris->paths.gcdb_path.c_str());

        load_db_from_file(iris, iris->paths.gcdb_path.c_str());
    }

    iris->input.input_devices[0] = new KeyboardDevice();

    if (iris->input.input_maps.size() == 0) {
        Mapping keyboard, gamepad;

        build_default_mapping(keyboard, 0);
        build_default_mapping(gamepad, 1);

        iris->input.input_maps.push_back(keyboard);
        iris->input.input_maps.push_back(gamepad);
    }

#undef IEVENT

    // Ensure default mappings are in the correct order
    if (iris->input.input_maps[0].name == "Gamepad (default)") {
        auto map = iris->input.input_maps[0];

        iris->input.input_maps[0] = iris->input.input_maps[1];
        iris->input.input_maps[1] = map;
    }

    for (int i = 0; i < 2 && i < (int)iris->input.input_maps.size(); i++) {
        Mapping defaults;

        build_default_mapping(defaults, i);

        Mapping& map = iris->input.input_maps[i];

        int added = 0;

        for (const auto& entry : defaults.map.forward_map()) {
            if (map.map.get_key(entry.second) || map.map.get_value(entry.first))
                continue;

            map.map.insert(entry.first, entry.second);

            added++;
        }

        if (added)
            iris_info(&iris->log.input, "Added {} missing default binding(s) to \"{}\"", added, map.name.c_str());
    }

    // Use keyboard mapping for slot 0 and none for slot 1 by default
    if (iris->input.input_map[0] <= 1) {
        iris->input.input_map[0] = 0;
    }

    if (iris->input.input_map[1] <= 1) {
        iris->input.input_map[1] = -1;
    }

    return true;
}

InputAction* get_input_action(Instance* iris, int slot, uint64_t input) {
    if (iris->input.input_map[slot] == -1)
        return nullptr;

    return iris->input.input_maps[iris->input.input_map[slot]].map.get_value(input);
}

static inline void change_button(Instance* iris, int slot, float value, uint32_t button) {
    if (!iris->input.ds[slot]) return;

    if (value > 0.5f) {
        dev::ds::button_press(iris->input.ds[slot], button);
    } else {
        dev::ds::button_release(iris->input.ds[slot], button);
    }
}

static inline void change_s14x_switch(Instance* iris, float value, uint32_t mask) {
    if (!iris->ps2->s14x_ioboard)
        return;

    if (value > 0.5) {
        s14x::ioboard::press_switch(iris->ps2->s14x_ioboard, mask);
    } else {
        s14x::ioboard::release_switch(iris->ps2->s14x_ioboard, mask);
    }
}

// pacmanbr takes the player sticks from the standalone board, one nibble each,
// so the controller port picks the player
static inline void change_s14x_direction(Instance* iris, int slot, float value, int direction) {
    static const uint16_t players[4][4] = {
        { s14x::ioboard::P1_UP, s14x::ioboard::P1_DOWN, s14x::ioboard::P1_RIGHT, s14x::ioboard::P1_LEFT },
        { s14x::ioboard::P2_UP, s14x::ioboard::P2_DOWN, s14x::ioboard::P2_RIGHT, s14x::ioboard::P2_LEFT },
        { s14x::ioboard::P3_UP, s14x::ioboard::P3_DOWN, s14x::ioboard::P3_RIGHT, s14x::ioboard::P3_LEFT },
        { s14x::ioboard::P4_UP, s14x::ioboard::P4_DOWN, s14x::ioboard::P4_RIGHT, s14x::ioboard::P4_LEFT }
    };

    if (!iris->ps2->s14x_aiboard || slot < 0 || slot > 3)
        return;

    uint16_t mask = players[slot][direction];

    if (value > 0.5) {
        s14x::aiboard::press_button(iris->ps2->s14x_aiboard, mask);
    } else {
        s14x::aiboard::release_button(iris->ps2->s14x_aiboard, mask);
    }
}

static inline void change_s14x_coin(Instance* iris, float value, int slot) {
    if (!iris->ps2->s14x_ioboard)
        return;

    s14x::ioboard::set_coin_switch(iris->ps2->s14x_ioboard, slot, value > 0.5);
}

static uint16_t s2x6_switch(InputAction action) {
    switch (action) {
        case IRIS_DS_BT_UP: return s2x6::acjv::BTN_UP;
        case IRIS_DS_BT_DOWN: return s2x6::acjv::BTN_DOWN;
        case IRIS_DS_BT_LEFT: return s2x6::acjv::BTN_LEFT;
        case IRIS_DS_BT_RIGHT: return s2x6::acjv::BTN_RIGHT;
        case IRIS_DS_BT_START: return s2x6::acjv::BTN_START;
        case IRIS_DS_BT_SELECT: return s2x6::acjv::BTN_SERVICE;
        case IRIS_DS_BT_SQUARE: return s2x6::acjv::BTN_1;
        case IRIS_DS_BT_TRIANGLE: return s2x6::acjv::BTN_2;
        case IRIS_DS_BT_L1: return s2x6::acjv::BTN_3;
        case IRIS_DS_BT_CROSS: return s2x6::acjv::BTN_4;
        case IRIS_DS_BT_CIRCLE: return s2x6::acjv::BTN_5;
        case IRIS_DS_BT_R1: return s2x6::acjv::BTN_6;
        default: return 0;
    }
}

static uint32_t p2io_switch(InputAction action, int slot) {
    if (slot == 0) {
        switch (action) {
            case IRIS_DS_BT_START: return kp2::p2io::JAMMA_P1_START;
            case IRIS_DS_BT_UP: return kp2::p2io::JAMMA_P1_UP;
            case IRIS_DS_BT_DOWN: return kp2::p2io::JAMMA_P1_DOWN;
            case IRIS_DS_BT_LEFT: return kp2::p2io::JAMMA_P1_LEFT;
            case IRIS_DS_BT_RIGHT: return kp2::p2io::JAMMA_P1_RIGHT;
            case IRIS_DS_BT_SQUARE: return kp2::p2io::JAMMA_P1_BUTTON1;
            case IRIS_DS_BT_TRIANGLE: return kp2::p2io::JAMMA_P1_BUTTON2;
            case IRIS_DS_BT_CIRCLE: return kp2::p2io::JAMMA_P1_BUTTON3;
            default: return 0;
        }
    }

    switch (action) {
        case IRIS_DS_BT_START: return kp2::p2io::JAMMA_P2_START;
        case IRIS_DS_BT_UP: return kp2::p2io::JAMMA_P2_UP;
        case IRIS_DS_BT_DOWN: return kp2::p2io::JAMMA_P2_DOWN;
        case IRIS_DS_BT_LEFT: return kp2::p2io::JAMMA_P2_LEFT;
        case IRIS_DS_BT_RIGHT: return kp2::p2io::JAMMA_P2_RIGHT;
        case IRIS_DS_BT_SQUARE: return kp2::p2io::JAMMA_P2_BUTTON1;
        case IRIS_DS_BT_TRIANGLE: return kp2::p2io::JAMMA_P2_BUTTON2;
        case IRIS_DS_BT_CIRCLE: return kp2::p2io::JAMMA_P2_BUTTON3;
        default: return 0;
    }
}

static bool handle_p2io_action(Instance* iris, InputAction action, int slot, float value) {
    if (!iris->ps2->usb)
        return false;

    if (usb::get_port_device(iris->ps2->usb, 0) != usb::USB_DEVICE_P2IO)
        return false;

    kp2::p2io::P2io* p2io = kp2::p2io::from_device(&iris->ps2->usb->device[0]);

    if (!p2io)
        return false;

    bool pressed = value > 0.5f;

    switch (action) {
        case IRIS_DS_AX_LEFTH_NEG: kp2::p2io::set_axis(p2io, kp2::p2io::AXIS_STEER_LEFT, value); return true;
        case IRIS_DS_AX_LEFTH_POS: kp2::p2io::set_axis(p2io, kp2::p2io::AXIS_STEER_RIGHT, value); return true;
        case IRIS_DS_BT_R2: kp2::p2io::set_axis(p2io, kp2::p2io::AXIS_GAS, value); return true;
        case IRIS_DS_BT_L2: kp2::p2io::set_axis(p2io, kp2::p2io::AXIS_BRAKE, value); return true;
        case IRIS_P2IO_SW_CARD1: kp2::icca::set_card_switch(&p2io->icca[0], pressed); return true;
        case IRIS_P2IO_SW_CARD2: kp2::icca::set_card_switch(&p2io->icca[1], pressed); return true;
        default: break;
    }

    uint32_t mask = 0;

    switch (action) {
        case IRIS_S2X6_SW_COIN1: mask = kp2::p2io::JAMMA_COIN1; break;
        case IRIS_S2X6_SW_COIN2: mask = kp2::p2io::JAMMA_COIN2; break;
        case IRIS_S2X6_SW_TEST: mask = kp2::p2io::JAMMA_TEST; break;
        case IRIS_DS_BT_SELECT: mask = kp2::p2io::JAMMA_SERVICE; break;
        default: mask = p2io_switch(action, slot); break;
    }

    if (!mask)
        return false;

    bool was_pressed = (p2io->jamma & mask) != 0;

    if (pressed) {
        kp2::p2io::press_switch(p2io, mask);
    } else {
        kp2::p2io::release_switch(p2io, mask);
    }

    if (pressed && !was_pressed) {
        if (mask == kp2::p2io::JAMMA_COIN1)
            kp2::p2io::insert_coin(p2io, 0);

        if (mask == kp2::p2io::JAMMA_COIN2)
            kp2::p2io::insert_coin(p2io, 1);
    }

    return true;
}

static uint32_t p1io_switch(InputAction action, int slot) {
    if (slot == 0) {
        switch (action) {
            case IRIS_DS_BT_START: return kp1::p1io::JAMMA_P1_START;
            case IRIS_DS_BT_UP: return kp1::p1io::JAMMA_P1_UP;
            case IRIS_DS_BT_DOWN: return kp1::p1io::JAMMA_P1_DOWN;
            case IRIS_DS_BT_LEFT: return kp1::p1io::JAMMA_P1_LEFT;
            case IRIS_DS_BT_RIGHT: return kp1::p1io::JAMMA_P1_RIGHT;
            case IRIS_DS_BT_SQUARE: return kp1::p1io::JAMMA_P1_BUTTON1;
            case IRIS_DS_BT_TRIANGLE: return kp1::p1io::JAMMA_P1_BUTTON2;
            case IRIS_DS_BT_CIRCLE: return kp1::p1io::JAMMA_P1_BUTTON3;
            default: return 0;
        }
    }

    switch (action) {
        case IRIS_DS_BT_START: return kp1::p1io::JAMMA_P2_START;
        case IRIS_DS_BT_UP: return kp1::p1io::JAMMA_P2_UP;
        case IRIS_DS_BT_DOWN: return kp1::p1io::JAMMA_P2_DOWN;
        case IRIS_DS_BT_LEFT: return kp1::p1io::JAMMA_P2_LEFT;
        case IRIS_DS_BT_RIGHT: return kp1::p1io::JAMMA_P2_RIGHT;
        case IRIS_DS_BT_SQUARE: return kp1::p1io::JAMMA_P2_BUTTON1;
        case IRIS_DS_BT_TRIANGLE: return kp1::p1io::JAMMA_P2_BUTTON2;
        case IRIS_DS_BT_CIRCLE: return kp1::p1io::JAMMA_P2_BUTTON3;
        default: return 0;
    }
}

static bool handle_p1io_action(Instance* iris, InputAction action, int slot, float value) {
    if (!iris->ps2->fw)
        return false;

    if (fw::get_port_device(iris->ps2->fw, 0) != fw::DEVICE_P1IO)
        return false;

    kp1::p1io::P1io* p1io = kp1::p1io::from_device(&iris->ps2->fw->device[0]);

    if (!p1io)
        return false;

    uint32_t mask = 0;

    switch (action) {
        case IRIS_S2X6_SW_COIN1: mask = kp1::p1io::JAMMA_COIN1; break;
        case IRIS_S2X6_SW_COIN2: mask = kp1::p1io::JAMMA_COIN2; break;
        case IRIS_S2X6_SW_TEST: mask = kp1::p1io::JAMMA_TEST; break;
        case IRIS_DS_BT_SELECT: mask = kp1::p1io::JAMMA_SERVICE; break;
        default: mask = p1io_switch(action, slot); break;
    }

    if (!mask)
        return false;

    bool pressed = value > 0.5f;
    bool was_pressed = (p1io->jamma & mask) != 0;

    if (pressed) {
        kp1::p1io::press_switch(p1io, mask);
    } else {
        kp1::p1io::release_switch(p1io, mask);
    }

    if (pressed && !was_pressed) {
        if (mask == kp1::p1io::JAMMA_COIN1)
            kp1::p1io::insert_coin(p1io, 0);

        if (mask == kp1::p1io::JAMMA_COIN2)
            kp1::p1io::insert_coin(p1io, 1);
    }

    return true;
}

static bool handle_s2x6_action(Instance* iris, InputAction action, int slot, float value) {
    s2x6::acjv::Acjv* acjv = iris->ps2->s2x6_acjv;

    if (!acjv)
        return false;

    bool pressed = value > 0.5f;

    switch (action) {
        case IRIS_S2X6_SW_COIN1: s2x6::acjv::set_coin_switch(acjv, 0, pressed); return true;
        case IRIS_S2X6_SW_COIN2: s2x6::acjv::set_coin_switch(acjv, 1, pressed); return true;
        case IRIS_S2X6_SW_TEST: s2x6::acjv::set_test_switch(acjv, pressed); return true;
        default: break;
    }

    switch (action) {
        case IRIS_DS_AX_LEFTH_NEG: s2x6::acjv::set_axis(acjv, s2x6::acjv::AXIS_STEER_LEFT, value); return true;
        case IRIS_DS_AX_LEFTH_POS: s2x6::acjv::set_axis(acjv, s2x6::acjv::AXIS_STEER_RIGHT, value); return true;
        case IRIS_DS_BT_R2: s2x6::acjv::set_axis(acjv, s2x6::acjv::AXIS_GAS, value); return true;
        case IRIS_DS_BT_L2: s2x6::acjv::set_axis(acjv, s2x6::acjv::AXIS_BRAKE, value); return true;
        default: break;
    }

    uint16_t mask = s2x6_switch(action);

    if (!mask)
        return false;

    if (pressed) {
        s2x6::acjv::press_switch(acjv, slot, mask);
    } else {
        s2x6::acjv::release_switch(acjv, slot, mask);
    }

    return true;
}

static dev::rm::Key remote_key(uint32_t action, bool desr) {
    if (desr) {
        switch (action) {
            case IRIS_RM_DIGIT_1: return { dev::rm::DESR_ONE };
            case IRIS_RM_DIGIT_2: return { dev::rm::DESR_TWO };
            case IRIS_RM_DIGIT_3: return { dev::rm::DESR_THREE };
            case IRIS_RM_DIGIT_4: return { dev::rm::DESR_FOUR };
            case IRIS_RM_DIGIT_5: return { dev::rm::DESR_FIVE };
            case IRIS_RM_DIGIT_6: return { dev::rm::DESR_SIX };
            case IRIS_RM_DIGIT_7: return { dev::rm::DESR_SEVEN };
            case IRIS_RM_DIGIT_8: return { dev::rm::DESR_EIGHT };
            case IRIS_RM_DIGIT_9: return { dev::rm::DESR_NINE };
            case IRIS_RM_DIGIT_0: return { dev::rm::DESR_TEN };
            case IRIS_RM_ENTER: return { dev::rm::DESR_ENTER };
            case IRIS_RM_CLEAR: return { dev::rm::DESR_CLEAR };
            case IRIS_RM_RETURN: return { dev::rm::DESR_RETURN };
            case IRIS_RM_TITLE: return { dev::rm::DESR_TOP_MENU };
            case IRIS_RM_MENU: return { dev::rm::DESR_MENU };
            case IRIS_RM_PROGRAM: return { dev::rm::DESR_PROGRAM };
            case IRIS_RM_DISPLAY: return { dev::rm::DESR_DISPLAY };
            case IRIS_RM_PREV: return { dev::rm::DESR_L1_PREV };
            case IRIS_RM_NEXT: return { dev::rm::DESR_R1_NEXT };
            case IRIS_RM_SCAN_BACK: return { dev::rm::DESR_L2_SCAN_BACK };
            case IRIS_RM_SCAN_FORW: return { dev::rm::DESR_R2_SCAN_FORW };
            case IRIS_RM_PLAY: return { dev::rm::DESR_PLAY };
            case IRIS_RM_STOP: return { dev::rm::DESR_STOP };
            case IRIS_RM_PAUSE: return { dev::rm::DESR_PAUSE };
            case IRIS_RM_UP: return { dev::rm::DESR_UP };
            case IRIS_RM_DOWN: return { dev::rm::DESR_DOWN };
            case IRIS_RM_LEFT: return { dev::rm::DESR_LEFT };
            case IRIS_RM_RIGHT: return { dev::rm::DESR_RIGHT };
            case IRIS_RM_SELECT: return { dev::rm::DESR_SELECT };
            case IRIS_RM_START: return { dev::rm::DESR_START };
            case IRIS_RM_L1: return { dev::rm::DESR_L1_PREV };
            case IRIS_RM_R1: return { dev::rm::DESR_R1_NEXT };
            case IRIS_RM_L2: return { dev::rm::DESR_L2_SCAN_BACK };
            case IRIS_RM_R2: return { dev::rm::DESR_R2_SCAN_FORW };
            case IRIS_RM_L3: return { dev::rm::DESR_L3 };
            case IRIS_RM_R3: return { dev::rm::DESR_R3 };
            case IRIS_RM_TRIANGLE: return { dev::rm::DESR_TRIANGLE };
            case IRIS_RM_CIRCLE: return { dev::rm::DESR_CIRCLE };
            case IRIS_RM_CROSS: return { dev::rm::DESR_CROSS };
            case IRIS_RM_SQUARE: return { dev::rm::DESR_SQUARE };
            case IRIS_RM_EJECT: return { dev::rm::DESR_EJECT };
            case IRIS_RM_POWER: return { dev::rm::DESR_POWER };
            default: break;
        }
    }

    switch (action) {
        case IRIS_RM_DIGIT_1: return { dev::rm::DVD_ONE };
        case IRIS_RM_DIGIT_2: return { dev::rm::DVD_TWO };
        case IRIS_RM_DIGIT_3: return { dev::rm::DVD_THREE };
        case IRIS_RM_DIGIT_4: return { dev::rm::DVD_FOUR };
        case IRIS_RM_DIGIT_5: return { dev::rm::DVD_FIVE };
        case IRIS_RM_DIGIT_6: return { dev::rm::DVD_SIX };
        case IRIS_RM_DIGIT_7: return { dev::rm::DVD_SEVEN };
        case IRIS_RM_DIGIT_8: return { dev::rm::DVD_EIGHT };
        case IRIS_RM_DIGIT_9: return { dev::rm::DVD_NINE };
        case IRIS_RM_DIGIT_0: return { dev::rm::DVD_ZERO };
        case IRIS_RM_ENTER: return { dev::rm::DVD_ENTER };
        case IRIS_RM_CLEAR: return { dev::rm::DVD_CLEAR };
        case IRIS_RM_RETURN: return { dev::rm::DVD_RETURN };
        case IRIS_RM_TITLE: return { dev::rm::DVD_TITLE };
        case IRIS_RM_MENU: return { dev::rm::DVD_MENU };
        case IRIS_RM_TIME: return { dev::rm::DVD_TIME };
        case IRIS_RM_ATOB: return { dev::rm::DVD_ATOB };
        case IRIS_RM_REPEAT: return { dev::rm::DVD_REPEAT };
        case IRIS_RM_SHUFFLE: return { dev::rm::DVD_SHUFFLE };
        case IRIS_RM_PROGRAM: return { dev::rm::DVD_PROGRAM };
        case IRIS_RM_PREV: return { dev::rm::DVD_PREV };
        case IRIS_RM_NEXT: return { dev::rm::DVD_NEXT };
        case IRIS_RM_PLAY: return { dev::rm::DVD_PLAY };
        case IRIS_RM_SCAN_BACK: return { dev::rm::DVD_SCAN_BACK };
        case IRIS_RM_SCAN_FORW: return { dev::rm::DVD_SCAN_FORW };
        case IRIS_RM_STOP: return { dev::rm::DVD_STOP };
        case IRIS_RM_PAUSE: return { dev::rm::DVD_PAUSE };
        case IRIS_RM_DISPLAY: return { dev::rm::DVD_DISPLAY };
        case IRIS_RM_SLOW_BACK: return { dev::rm::DVD_SLOW_BACK };
        case IRIS_RM_SLOW_FORW: return { dev::rm::DVD_SLOW_FORW };
        case IRIS_RM_SUBTITLE: return { dev::rm::DVD_SUBTITLE };
        case IRIS_RM_AUDIO: return { dev::rm::DVD_AUDIO };
        case IRIS_RM_ANGLE: return { dev::rm::DVD_ANGLE };
        case IRIS_RM_UP: return { dev::rm::DVD_UP, dev::rm::PS2_UP };
        case IRIS_RM_DOWN: return { dev::rm::DVD_DOWN, dev::rm::PS2_DOWN };
        case IRIS_RM_LEFT: return { dev::rm::DVD_LEFT, dev::rm::PS2_LEFT };
        case IRIS_RM_RIGHT: return { dev::rm::DVD_RIGHT, dev::rm::PS2_RIGHT };
        case IRIS_RM_SELECT: return { dev::rm::PS2_SELECT };
        case IRIS_RM_START: return { dev::rm::PS2_START };
        case IRIS_RM_L1: return { dev::rm::PS2_L1 };
        case IRIS_RM_R1: return { dev::rm::PS2_R1 };
        case IRIS_RM_L2: return { dev::rm::PS2_L2 };
        case IRIS_RM_R2: return { dev::rm::PS2_R2 };
        case IRIS_RM_L3: return { dev::rm::PS2_L3 };
        case IRIS_RM_R3: return { dev::rm::PS2_R3 };
        case IRIS_RM_TRIANGLE: return { dev::rm::PS2_TRIANGLE };
        case IRIS_RM_CIRCLE: return { dev::rm::PS2_CIRCLE };
        case IRIS_RM_CROSS: return { dev::rm::PS2_CROSS };
        case IRIS_RM_SQUARE: return { dev::rm::PS2_SQUARE };
        case IRIS_RM_EJECT: return { dev::rm::PS2_EJECT };
        case IRIS_RM_RESET: return { dev::rm::PS2_RESET };
        case IRIS_RM_POWER: return { dev::rm::PS2_POWER };
        case IRIS_RM_HOME: return { dev::rm::DESR_HOME };
        case IRIS_RM_G_GUIDE: return { dev::rm::DESR_G_GUIDE };
        case IRIS_RM_QUIT_GAME: return { dev::rm::DESR_QUIT_GAME };
        case IRIS_RM_REC_MODE: return { dev::rm::DESR_REC_MODE };
        case IRIS_RM_REC_START: return { dev::rm::DESR_REC_START };
        case IRIS_RM_REC_PAUSE: return { dev::rm::DESR_REC_PAUSE };
        case IRIS_RM_REC_STOP: return { dev::rm::DESR_REC_STOP };
        case IRIS_RM_DELETE: return { dev::rm::DESR_DELETE };
        default: return {};
    }
}

static bool is_desr(Instance* iris) {
    return iris->ps2->detected_system == ps2::PSX_DESR;
}

void sync_remote(Instance* iris) {
    dev::rm::Key key = remote_key(iris->input.remote_action, is_desr(iris));

    if (key.code[0]) {
        cdvd::set_remote_key(iris->ps2->cdvd, key);
        speed::dvrp::set_remote_key(iris->ps2->speed->dvrp, key);
    } else {
        cdvd::release_remote_key(iris->ps2->cdvd);
        speed::dvrp::release_remote_key(iris->ps2->speed->dvrp);
    }

    for (int i = 0; i < 2; i++) {
        if (!iris->input.rm[i])
            continue;

        if (key.code[0]) {
            dev::rm::set_key(iris->input.rm[i], key);
        } else {
            dev::rm::release(iris->input.rm[i]);
        }
    }
}

static bool handle_remote_action(Instance* iris, InputAction action, float value) {
    if (!remote_key(action, false).code[0])
        return false;

    if (value > 0.5f) {
        iris->input.remote_action = action;
    } else if (iris->input.remote_action == action) {
        iris->input.remote_action = 0xffffffff;
    } else {
        return true;
    }

    sync_remote(iris);

    return true;
}

static uint8_t wega_key(uint32_t action) {
    using namespace wega::deci2host;

    switch (action) {
        case IRIS_RM_UP: case IRIS_DS_BT_UP: return KEY_UP;
        case IRIS_RM_DOWN: case IRIS_DS_BT_DOWN: return KEY_DOWN;
        case IRIS_RM_LEFT: case IRIS_DS_BT_LEFT: return KEY_LEFT;
        case IRIS_RM_RIGHT: case IRIS_DS_BT_RIGHT: return KEY_RIGHT;
        case IRIS_RM_ENTER: case IRIS_RM_CIRCLE: case IRIS_DS_BT_CIRCLE: return KEY_ENTER;
        case IRIS_RM_RETURN: case IRIS_RM_CROSS: case IRIS_DS_BT_CROSS: return KEY_BACK;
        case IRIS_RM_DISPLAY: case IRIS_RM_TRIANGLE: case IRIS_DS_BT_TRIANGLE: return KEY_OPTIONS;
        case IRIS_RM_HOME: case IRIS_RM_MENU: case IRIS_RM_TITLE: case IRIS_RM_START: case IRIS_DS_BT_START: return KEY_HOME;
        case IRIS_RM_DIGIT_1: case IRIS_RM_DIGIT_2: case IRIS_RM_DIGIT_3:
        case IRIS_RM_DIGIT_4: case IRIS_RM_DIGIT_5: case IRIS_RM_DIGIT_6:
        case IRIS_RM_DIGIT_7: case IRIS_RM_DIGIT_8: case IRIS_RM_DIGIT_9: {
            return KEY_DIGIT_1 + (action - IRIS_RM_DIGIT_1);
        }
        case IRIS_RM_DIGIT_0: return KEY_DIGIT_10;
        default: return KEY_NONE;
    }
}

static bool handle_wega_action(Instance* iris, InputAction action, float value) {
    wega::deci2host::Deci2Host* host = iris->ps2->wega_host;

    if (!host)
        return false;

    uint8_t key = wega_key(action);

    if (key == wega::deci2host::KEY_NONE)
        return false;

    uint64_t bit = 1ull << key;
    bool pressed = value > 0.5f;

    if (pressed == ((iris->input.wega_keys & bit) != 0))
        return true;

    iris->input.wega_keys ^= bit;

    wega::deci2host::send_key(host, key, pressed ? wega::deci2host::KEY_ACTION_PRESS : wega::deci2host::KEY_ACTION_RELEASE);

    return true;
}

void execute_action(Instance* iris, InputAction action, int slot, float value) {
    if (handle_wega_action(iris, action, value))
        return;

    if (handle_remote_action(iris, action, value))
        return;

    if (handle_p2io_action(iris, action, slot, value))
        return;

    if (handle_p1io_action(iris, action, slot, value))
        return;

    if (handle_s2x6_action(iris, action, slot, value))
        return;

    if (!iris->input.ds[slot])
        return;

    switch (action) {
        case IRIS_DS_BT_SELECT: change_button(iris, slot, value, dev::ds::SELECT); break;
        case IRIS_DS_BT_L3: change_button(iris, slot, value, dev::ds::L3); break;
        case IRIS_DS_BT_R3: change_button(iris, slot, value, dev::ds::R3); break;
        case IRIS_DS_BT_START: change_button(iris, slot, value, dev::ds::START); break;
        case IRIS_DS_BT_UP: {
            change_button(iris, slot, value, dev::ds::UP);
            change_s14x_direction(iris, slot, value, 0);
        } break;
        case IRIS_DS_BT_RIGHT: {
            change_button(iris, slot, value, dev::ds::RIGHT);
            change_s14x_direction(iris, slot, value, 2);
        } break;
        case IRIS_DS_BT_DOWN: {
            change_button(iris, slot, value, dev::ds::DOWN);
            change_s14x_direction(iris, slot, value, 1);
        } break;
        case IRIS_DS_BT_LEFT: {
            change_button(iris, slot, value, dev::ds::LEFT);
            change_s14x_direction(iris, slot, value, 3);
        } break;
        case IRIS_DS_BT_L2: change_button(iris, slot, value, dev::ds::L2); break;
        case IRIS_DS_BT_R2: change_button(iris, slot, value, dev::ds::R2); break;
        case IRIS_DS_BT_L1: change_button(iris, slot, value, dev::ds::L1); break;
        case IRIS_DS_BT_R1: change_button(iris, slot, value, dev::ds::R1); break;
        case IRIS_DS_BT_TRIANGLE: change_button(iris, slot, value, dev::ds::TRIANGLE); break;
        case IRIS_DS_BT_CIRCLE: change_button(iris, slot, value, dev::ds::CIRCLE); break;
        case IRIS_DS_BT_CROSS: change_button(iris, slot, value, dev::ds::CROSS); break;
        case IRIS_DS_BT_SQUARE: change_button(iris, slot, value, dev::ds::SQUARE); break;
        case IRIS_DS_BT_ANALOG: change_button(iris, slot, value, dev::ds::ANALOG); break;
        case IRIS_DS_AX_RIGHTV_POS: dev::ds::analog_change(iris->input.ds[slot], dev::ds::RIGHT_V, 0x7f + (value * 0x80)); break;
        case IRIS_DS_AX_RIGHTV_NEG: dev::ds::analog_change(iris->input.ds[slot], dev::ds::RIGHT_V, 0x7f - (value * 0x7f)); break;
        case IRIS_DS_AX_RIGHTH_POS: dev::ds::analog_change(iris->input.ds[slot], dev::ds::RIGHT_H, 0x7f + (value * 0x80)); break;
        case IRIS_DS_AX_RIGHTH_NEG: dev::ds::analog_change(iris->input.ds[slot], dev::ds::RIGHT_H, 0x7f - (value * 0x7f)); break;
        case IRIS_DS_AX_LEFTV_POS: dev::ds::analog_change(iris->input.ds[slot], dev::ds::LEFT_V, 0x7f + (value * 0x80)); break;
        case IRIS_DS_AX_LEFTV_NEG: dev::ds::analog_change(iris->input.ds[slot], dev::ds::LEFT_V, 0x7f - (value * 0x7f)); break;
        case IRIS_DS_AX_LEFTH_POS: dev::ds::analog_change(iris->input.ds[slot], dev::ds::LEFT_H, 0x7f + (value * 0x80)); break;
        case IRIS_DS_AX_LEFTH_NEG: dev::ds::analog_change(iris->input.ds[slot], dev::ds::LEFT_H, 0x7f - (value * 0x7f)); break;
        case IRIS_S14X_SW_SERVICE: change_s14x_switch(iris, value, s14x::ioboard::SERVICE); break;
        case IRIS_S14X_SW_TEST: change_s14x_switch(iris, value, s14x::ioboard::TEST); break;
        case IRIS_S14X_SW_ENTER: change_s14x_switch(iris, value, s14x::ioboard::ENTER); break;
        case IRIS_S14X_SW_UP: change_s14x_switch(iris, value, s14x::ioboard::UP); break;
        case IRIS_S14X_SW_DOWN: change_s14x_switch(iris, value, s14x::ioboard::DOWN); break;
        case IRIS_S14X_SW_P1_START: change_s14x_switch(iris, value, s14x::ioboard::P1_START); break;
        case IRIS_S14X_SW_P2_START: change_s14x_switch(iris, value, s14x::ioboard::P2_START); break;
        case IRIS_S14X_SW_P3_START: change_s14x_switch(iris, value, s14x::ioboard::P3_START); break;
        case IRIS_S14X_SW_P4_START: change_s14x_switch(iris, value, s14x::ioboard::P4_START); break;

        case IRIS_S2X6_SW_COIN1: change_s14x_coin(iris, value, 0); break;
        case IRIS_S2X6_SW_COIN2: change_s14x_coin(iris, value, 1); break;

        case IRIS_S2X6_SW_TEST:
        case IRIS_P2IO_SW_CARD1:
        case IRIS_P2IO_SW_CARD2:
        default: break;
    }
}

InputEvent sdl_event_to_input_event(SDL_Event* event) {
    InputEvent ievent = {};

    switch (event->type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            ievent.type = EventType::KEYBOARD;
            ievent.id = event->key.key;

            // Devious hack, we have enough spare bits in the 
            // SDL_Keycode so we can actually do this
            const uint16_t mask =
                SDL_KMOD_LSHIFT | SDL_KMOD_RSHIFT |
                SDL_KMOD_LCTRL  | SDL_KMOD_RCTRL  |
                SDL_KMOD_LALT   | SDL_KMOD_RALT;

            ievent.id |= (event->key.mod & mask) << 12;
        } break;

        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            ievent.type = EventType::GAMEPAD_BUTTON;
            ievent.id = event->gbutton.button;
        } break;

        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            if (event->gaxis.value > 0) {
                ievent.type = EventType::GAMEPAD_AXIS_POS;
            } else {
                ievent.type = EventType::GAMEPAD_AXIS_NEG;
            }

            ievent.id = event->gaxis.axis;
        } break;
    }

    return ievent;
}

std::string get_default_screenshot_filename(Instance* iris) {
    SDL_Time t;
    SDL_DateTime dt;

    SDL_GetCurrentTime(&t);
    SDL_TimeToDateTime(t, &dt, true);

    char buf[512];

    sprintf(buf, "Screenshot-%04d-%02d-%02d_%02d-%02d-%02d-%d",
            dt.year, dt.month, dt.day,
            dt.hour, dt.minute, dt.second,
            iris->screenshot_counter + 1
    );

    std::string str(buf);

    switch (iris->screenshot_format) {
        case render::PNG: str += ".png"; break;
        case render::BMP: str += ".bmp"; break;
        case render::JPG: str += ".jpg"; break;
        case render::TGA: str += ".tga"; break;
    }

    return str;
}

int get_screenshot_jpg_quality(Instance* iris) {
    switch (iris->screenshot_jpg_quality_mode) {
        case render::MINIMUM: return 1;
        case render::LOW:     return 25;
        case render::MEDIUM:  return 50;
        case render::HIGH:    return 90;
        case render::MAXIMUM: return 100;
        case render::CUSTOM: return iris->screenshot_jpg_quality;
    }

    return 90;
}

bool save_screenshot(Instance* iris, std::string path) {
    std::filesystem::path fn(path);

    std::string directory = iris->paths.snap_path;
    
    if (iris->paths.snap_path.empty()) {
        directory = "snap";
    }

    std::filesystem::path p(directory);
    std::string absolute_path;
    std::string filename;

    if (path.size()) {
        filename = path;
    } else {
        filename = get_default_screenshot_filename(iris);
    }

    if (p.is_absolute()) {
        absolute_path = p.string();
    } else {
        absolute_path = iris->paths.pref_path + p.string();
    }

    absolute_path += "/" + filename;

    if (fn.is_absolute()) {
        absolute_path = fn.string();
    }

    void* ptr = nullptr;
    int width = 0, height = 0, offset = 0;

    if (iris->screenshot_mode == render::INTERNAL) {
        gs::renderer::Image* image = iris->screenshot_shader_processing ? &iris->vk.output_image : &iris->vk.image;

        ptr = vulkan::read_image(iris,
            image->image,
            image->format,
            image->width,
            image->height
        );

        width = image->width;
        height = image->height;
    } else {
        ptr = vulkan::read_image(iris,
            iris->vk.main_window_data.Frames[0].Backbuffer,
            iris->vk.main_window_data.SurfaceFormat.format,
            iris->vk.main_window_data.Width,
            iris->vk.main_window_data.Height
        );

        width = iris->vk.main_window_data.Width;
        height = iris->vk.main_window_data.Height;
        
        offset = get_menubar_inset(iris);
        height -= offset;
    }

    if (!ptr) {
        push_info(iris, "Couldn't save screenshot");

        return false;
    }

    uint32_t* buf = (uint32_t*)malloc((width * 4) * height);

    memcpy(buf, ((uint32_t*)ptr) + offset * width, (width * 4) * height);

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            buf[x + (y * width)] |= 0xff000000;
        }
    }

    int r = 0;

    switch (iris->screenshot_format) {
        case render::PNG:
            r = stbi_write_png(absolute_path.c_str(), width, height, 4, buf, width * 4);
            break;
        case render::BMP:
            r = stbi_write_bmp(absolute_path.c_str(), width, height, 4, buf);
            break;
        case render::JPG:
            r = stbi_write_jpg(absolute_path.c_str(), width, height, 4, buf, get_screenshot_jpg_quality(iris));
            break;
        case render::TGA:
            r = stbi_write_tga(absolute_path.c_str(), width, height, 4, buf);
            break;
    }

    iris_info(&iris->log.input, "Saving screenshot to '{}' ({}x{}, {} bpp): {}",
        absolute_path.c_str(),
        width, height, 32,
        r ? "Success" : "Failure"
    );

    free(ptr);
    free(buf);

    if (!r) {
        push_info(iris, "Couldn't save screenshot");

        return false;
    }

    iris->screenshot_counter++;

    push_info(iris, "Screenshot saved as '" + filename + "'");

    return true;
}

void handle_keydown_event(Instance* iris, SDL_Event* event) {
    SDL_Keycode key = event->key.key;

    bool keyboard_in_use = (!iris->debug.pause) && (iris->input.usb_devices[0] == usb::USB_DEVICE_KEYBOARD || iris->input.usb_devices[1] == usb::USB_DEVICE_KEYBOARD);

    switch (key) {
        case SDLK_SPACE: {
            if (ImGui::GetIO().WantTextInput || keyboard_in_use)
                break;

            iris->debug.pause = !iris->debug.pause;
        } break;

        case SDLK_ESCAPE: {
            if (event->key.repeat || ImGui::GetIO().WantTextInput || is_mapping_input() || keyboard_in_use)
                break;

            if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
                break;

            if (iris->loaded.empty() && iris->arcade_id.empty())
                break;

            request_exit_game(iris);
        } break;

        case SDLK_F9: {
            if (keyboard_in_use)
                break;

            vulkan::wait_idle(iris);

            bool saved = save_screenshot(iris);
        } break;

        case SDLK_F11: {
            if (keyboard_in_use)
                break;

            iris->fullscreen = !iris->fullscreen;

            SDL_SetWindowFullscreen(iris->window, iris->fullscreen ? true : false);
        } break;

        case SDLK_F10: {
            if (keyboard_in_use)
                break;

            toggle_profiling(iris);
        } break;

        case SDLK_F1: {
            if (keyboard_in_use)
                break;

            iris_info(&iris->log.input, "Sending poweroff signal");
            cdvd::power_off(iris->ps2->cdvd);
        } break;

        case SDLK_F2: {
            if (keyboard_in_use)
                break;

            iris->ps2->vu0->disable = !iris->ps2->vu0->disable;
            iris->ps2->vu1->disable = !iris->ps2->vu1->disable;
        } break;

        case SDLK_GRAVE: {
            if (ImGui::GetIO().WantTextInput || keyboard_in_use)
                break;

            bool was_vsync = iris->present_mode == render::VSYNC;

            if (iris->present_mode == render::UNCAPPED) {
                iris->present_mode = iris->capped_present_mode;
            } else {
                iris->capped_present_mode = iris->present_mode;
                iris->present_mode = render::UNCAPPED;
            }

            if (was_vsync != (iris->present_mode == render::VSYNC)) {
                imgui::set_vsync(iris, iris->present_mode == render::VSYNC);

                iris->vk.swapchain_rebuild = true;
            }
        } break;
    }

    iris->input.last_input_event_read = false;
    iris->input.last_input_event_value = 1.0f;
    iris->input.last_input_event = sdl_event_to_input_event(event);

    if ((SDL_GetWindowFlags(iris->window) & SDL_WINDOW_INPUT_FOCUS) && !ImGui::GetIO().WantTextInput) {
        if (iris->input.input_devices[0]) iris->input.input_devices[0]->handle_event(iris, event);
        if (iris->input.input_devices[1]) iris->input.input_devices[1]->handle_event(iris, event);
    }
}

void handle_keyup_event(Instance* iris, SDL_Event* event) {
    // Add special keyup handling here if needed

    if (iris->input.input_devices[0]) iris->input.input_devices[0]->handle_event(iris, event);
    if (iris->input.input_devices[1]) iris->input.input_devices[1]->handle_event(iris, event);
}

}