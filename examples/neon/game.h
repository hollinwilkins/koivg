// Lumen Swarm: a twin-stick arena shooter in light, drawn by koivg. The
// game's state and rules (game_update) and its frame (game_draw, inside a
// koivg frame); the window, input and sound are main.c's.
#ifndef NEON_GAME_H
#define NEON_GAME_H

// the arena, in world units (the camera shows all of it)
#define GAME_ARENA_W 1600.0f
#define GAME_ARENA_H 900.0f

typedef struct game game;

typedef enum game_aim
{
    game_aim_none,
    game_aim_point,     // at aim_x, aim_y in the world (a mouse)
    game_aim_direction, // along aim_x, aim_y (a stick)
} game_aim;

typedef struct game_input
{
    float move_x, move_y;   // -1..1 each (longer: kept to 1)
    game_aim aim;
    float aim_x, aim_y;
    int fire;               // held
    int bomb;               // pressed this frame
    int pause;              // pressed this frame
    int start;              // pressed this frame (to begin, or begin again)
} game_input;

game * game_create(unsigned seed);
void game_destroy(game * g);
// the font the game's text is set in (a TrueType file's bytes), added to
// koivg's fonts by main.c; its family's name
const char * game_font_family(void);
void game_update(game * g, const game_input * input, float dt);
// the frame, width x height pixels (inside kvg_begin_frame / end_frame)
void game_draw(game * g, float width, float height);
// a point on the screen (pixels) in the world, as game_draw places it
void game_screen_to_world(const game * g, float width, float height, float x, float y, float * wx, float * wy);
// the autopilot's input (--demo: plays itself)
void game_demo_input(const game * g, game_input * input);
// whether a game's being played (not the title or game over)
int game_playing(const game * g);
int game_score(const game * g);

#endif
