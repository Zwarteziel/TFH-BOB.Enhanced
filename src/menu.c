/* BOB Enhanced - its own settings in the settings menu (Ctrl+M;
 * core/host/menu.h). The settings of the core are in the core; the values and
 * their defaults come from ini_read and ini_write in game.c. To add a
 * setting: a line in ini_write and ini_read, and one here. GPL-3.0-or-later. */
#include "bob_menu.h"

const MenuItem bob_menu[] = {
    /* ---- Graphics */
    {"Graphics", "game", "hires_aircraft", "Aircraft and smoke", "0=original|1=sharp|2=smooth edges", .after = "hires", .help =
        "How the high-resolution 3D view draws aircraft, smoke and explosions. original = as the game draws them."},
    {"Graphics", "game", "time_of_day", "Time of day", "0=original|1=mission clock", .after = "hires_aircraft", .help =
        "The light follows the clock of the mission, with dawn, dusk, night and haze. Only in the high-resolution 3D view. Ctrl+T switches it."},
    {"Graphics", "display", "sky_bands", "Bands in the sky", "0=one colour|1=deep blue|2=as in SWOTL|3=subtle", .help =
        "Bands of colour in the sky. one colour = the original. subtle ends in the blue of the game itself. Only with VGA."},
    {"Graphics", "game", "detail", "Ground detail", "0=0 (least)|1=1|2=2 (most)", .flags = MENU_RESTART, .after = "sky_bands", .help =
        "How much there is to see on the ground."},
    {"Graphics", "game", "graphics", "Graphics card", "vga=VGA|ega=EGA", .flags = MENU_RESTART, .after = "detail", .help =
        "The pictures of the game for VGA, or those for EGA: 640 x 200 in 16 colours. The 3D options here need VGA."},
    {"Graphics", "game", "frame_rate", "Frame rate", NULL, 0, 200, 1, " fps", .help =
        "Frames per second in flight. The speed of the game stays the same. 0 = as many as the CPU speed allows. Ctrl+F11 and Ctrl+F12 change it."},

    /* ---- Input; the game has no rudder */
    {"Input", "game", "look_up", "Hat or stick up", "0=looks down|1=looks up", .help =
        "The game has no view up. This adds one, also on keypad 0. looks down = as in the original."},
    {MENU_STICK, "joystick", "axis_rudder", "Rudder", .flags = MENU_HIDE},

    /* ---- Gameplay */
    {"Gameplay", "game", "campaign_hours", "Campaign missions", "0=10:00-17:00|1=5:00-20:00", .help =
        "The hours at which the missions of a campaign start. The long day also has first light and dusk."},
    {0}
};

/* the colours of "custom" in this game: the green and brown of the RAF, with
 * the blue and the red of the roundel; the player can change them in the menu */
const char bob_menu_custom[] =
    "window=#171b12 window_line=#8f8052 title=#f4ead0 title_back=#171b12 panel=#171b12 line=#8f8052 tab=#a99a68 "
    "tab_on=#ffffff tab_back=#1f3f86 text=#c9c09c value=#f4ead0 select=#ffffff select_back=#a8322a head=#f4ead0";

/* what a button can do: the keys of the game */
const char bob_menu_actions[] =
    "joy1=Fire|joy2=Button 2|ENTER=Drop bomb|PLUS=Throttle up|MINUS=Throttle down|"
    "F=Flaps|L=Landing gear|D=Speed brakes|A=Autopilot|"
    "KP2/KP8=Back, held|KP4/KP8=Left, held|KP6/KP8=Right, held|KP5/KP8=Down, held|KP0/KP8=Up, held|"
    "G=To a gunner|B=To bombardier|P=To the pilot|"
    "M=Map and radio|C=Replay camera|T=Faster time|W=Where am I|ALT+P=Pause|J=Bail out|Q=End mission|ESC=Esc|none=nothing";
