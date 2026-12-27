/* AppRecipes.ThinFences.asi 1.5.0: makes jumps at fences and roofs and short drops work with Dynamic Locomotion, in GTA San Andreas 1.0 US.
 *
 * - The collision of some fences, for example around the trailer park in Angel Pine, is a sheet without thickness. Dynamic Locomotion
 *   finds the face of an obstacle, and then looks straight down at five places behind the face for its top. A sheet has no top. When
 *   nothing is found 4 cm behind the face, we follow the sheet upwards to its edge and use that.
 * - The game returns the same normal for both sides of a sheet, and Dynamic Locomotion ignores a face with a normal that points away
 *   from CJ. We turn that normal around, so both sides work.
 *   The same for a floor or roof with a normal that points down, which some models of the game have too.
 * - A jump that is pressed early waits until the obstacle is within reach, but the obstacle was only looked for up to 0.4 m past that.
 *   We look as far as he can run in the time that a jump may wait.
 * - When he is stuck in a jump, Dynamic Locomotion gives him more speed in every frame, up to 35 m/s. The game hurts someone who lands
 *   with more than 12.5 m/s. We limit the speed over the ground in a jump. The speed upwards has a limit for the same reason: when his
 *   legs were stuck at the edge of a roof, the jump threw him 2 m into the air as soon as they came free.
 * - A climb at an angle carries him sideways. Next to a corner he ended up beside the obstacle, holding on to nothing. We work out where
 *   the climb ends, and without a floor there he only jumps.
 * - When he held on to a car that drove away, he stayed behind, holding on to nothing. Now he moves with the car. From 10 m/s it throws him
 *   off, with the speed of the car.
 * - With a gap between him and a wall, he walked through the air to the wall and climbed. Now he jumps over the gap and grabs the edge.
 * - In the air he only grabs an edge with room on top. The low rim around a flat roof counts as a thin wall without room, even when
 *   the roof is just behind it. We mark such an edge as one with room, for a climb from the ground too.
 * - Indoors, the floor of an attic counted as the top of the wall, and he climbed through the ceiling. An edge counts only when there is a
 *   free way to it.
 * - When he walks off something low, he had the animation of a real fall. He has the one of a hop down now.
 *
 * Dynamic Locomotion has messages about its decisions that it sends nowhere. We put them in our log. */

#include <windows.h>
#include "plugin_log.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define GAME_PROCESS_CALL 0x53E981u /* in Idle: call CGame::Process */
#define MOVEMENT "DynamicLocomotion.asi"
#define MOVEMENT_BUILD 0x6B126B4Fu
#define TOP_CALL 0x57FBu            /* in SAWorld::FindLedge: call CWorld::ProcessVerticalLine */
#define TOP_FUNCTION 0x29B40u
#define FRAME_DIRECTION_X (-0x3E0)  /* locals of FindLedge: the level direction into the face */
#define FRAME_DIRECTION_Y (-0x3E8)
#define FLAT 0.7f
#define LINE_FUNCTION 0x29F30u      /* CWorld::ProcessLineOfSight, called by the mod */
#define LOOK_AHEAD_LOAD 0x4F05u     /* in FindLedge: movss xmm0, [how far to look past the reach] */
#define JUMP_BUFFER 0x6433Cu        /* float, seconds that a jump may wait */
#define JUMP_STATE 0x634DCu         /* int, 0 when he does not jump, climb or land */
#define SPEED_CALL 0xC209u          /* in OnPlayerAnimUpdated: call CVector::CVector with the speed in a jump */
#define SPEED_FUNCTION 0x2A500u
#define PLAYER (*(uint8_t **)0xB7CD98u)
#define FIND_GRAB_ENTRY 0x65970u    /* in the virtual table of SAWorld */
#define FIND_GRAB 0x68D0u
#define FALL 0x1FFD0u               /* bool __thiscall dl::Traversal::Fall(Locomotion &, const PedState &) */
#define MESSAGES 0x634F8u           /* void (__cdecl *)(void *, const char *), and then its first argument */
#define RIM_MAX_DROP 0.9f           /* metres from the rim down to the roof */
#define SHORT_FALL 2.5f             /* metres */
#define HOP_FRAMES 12
/* The highest speed upwards: 3.5 m/s from a walk, which is enough to get over a rim of half a metre, and 5 m/s from a sprint. */
#define MOST_UP(start_speed) (3.2f * PER_STEP + 0.2f * (start_speed))
#define VEHICLE_POOL (*(uint32_t **)0xB74494u) /* CPool<CVehicle>: objects, flags, count */
#define VEHICLE_SIZE 0xA18u
#define CAR_MOVES (1 * PER_STEP)
#define CAR_THROWS (10 * PER_STEP)
#define CAR_REACH 1.2f              /* metres: from farther away he has to jump to a moving car */
#define POSITION_CALL 0xC166u       /* in OnPlayerAnimUpdated, for climbing and holding on: call CPlaceable::SetPosn */
#define POSITION_FUNCTION 0x2A160u
#define HEADING_CALL 0xC17Du        /* and CPlaceable::SetHeading */
#define HEADING_FUNCTION 0x2A190u
#define ARM_LENGTH 0.9f             /* metres from the wall: closer than this he can climb without a jump */
#define ABOVE_EDGE 0.3f             /* metres, for his way over an edge */
#define HEAD_ROOM 1.0f              /* metres above the edge, before the wall, for his upper body */
#define PLACE_IN_WORLD 8            /* dl::SAWorld has his position at + 8 and the height of his feet at + 0x28 */
#define SHUT_IN_SIZE 100            /* steps of 0.5 m */
#define SHUT_IN_PLACES 1500
#define SHUT_IN_LEAST 40            /* 10 square metres: a smaller space is part of a room, for example a bathroom */
#define GAP_DEPTH 0.6f              /* metres below his feet */
#define GRAB_HEIGHT 2.2f            /* metres above his feet: he cannot grab a higher edge in a jump */
#define GAP_LIFT (2.5f * PER_STEP)
#define FIND_LEDGE_ENTRY 0x6596Cu
#define FIND_LEDGE 0x4E90u
#define FALL_KIND 3
#define PER_STEP (1 / 50.0f)        /* the game has speeds in metres per step of 1/50 s */

/* In FindLedge: the rays to a face, and the rays over the edge. */
static const uint32_t g_line_calls[] = {0x5158u, 0x59AEu, 0x6119u, 0x65F4u};
/* The rays straight down in FindLedge and FindGrab, except TOP_CALL. */
static const uint32_t g_down_calls[] = {0x5F4Eu, 0x6278u, 0x6886u, 0x720Bu, 0x77EAu};
static const uint32_t g_fall_calls[] = {0xBAC7u, 0x25FEDu, 0x27379u};

typedef struct { float x, y, z; } Vec;
/* dl::Ledge */
typedef struct { uint8_t found, pad[3]; Vec edge; float heading, height, distance; uint8_t room, thin, pad2[2]; float more[3], top_runs; } Ledge;
_Static_assert(offsetof(Ledge, top_runs) == 0x2C && sizeof(Ledge) == 0x30, "Ledge");
/* dl::PedState */
typedef struct { float x, y, z, rest[4]; uint8_t standing, pad[3]; float ground; uint8_t has_ground; } PedState;
_Static_assert(offsetof(PedState, has_ground) == 0x24, "PedState");
/* In dl::Database, at + 0x38 and + 0x44: the first element and the end of the clips and of the sets. */
typedef struct { const char *name; uint32_t length, pad[5], start, frames; float pad2[4], take_off, in_air, pad3[4]; } Clip;
_Static_assert(sizeof(Clip) == 0x4C && offsetof(Clip, start) == 0x1C && offsetof(Clip, in_air) == 0x38, "Clip");
typedef struct { uint8_t pad[0x18]; uint32_t kind, pad2[3]; uint32_t *clips, *clips_end; uint32_t pad3; } ClipSet;
_Static_assert(sizeof(ClipSet) == 0x34, "ClipSet");
typedef uint8_t(__thiscall *FindLedge)(void *world, Ledge *);
typedef uint8_t(__thiscall *FindGrab)(void *world, Ledge *, float, float, float);
typedef uint8_t(__thiscall *Fall)(void *traversal, uint8_t *locomotion, const PedState *);

typedef struct { Vec point; float unused; Vec normal; uint8_t rest[0x10]; } ColPoint;
_Static_assert(sizeof(ColPoint) == 0x2C, "CColPoint");
typedef struct { const Vec *from; float down_to; ColPoint *hit; void **entity; int flags[7]; } Arguments;
typedef uint8_t(__cdecl *VerticalLine)(const Vec *, float, ColPoint *, void **, int, int, int, int, int, int, int);
typedef uint8_t(__cdecl *LineOfSight)(const Vec *, const Vec *, ColPoint *, void **, int, int, int, int, int, int, int, int);
typedef void(__cdecl *Function)(void);
#ifndef LINE_OF_SIGHT
#define LINE_OF_SIGHT ((LineOfSight)0x56BA00u) /* CWorld::ProcessLineOfSight */
#endif

typedef void *(__thiscall *MakeVector)(Vec *, float, float, float);

static VerticalLine g_vertical;
static LineOfSight g_line;
static MakeVector g_make_vector;
static FindLedge g_find_ledge;
static FindGrab g_find_grab;
static Fall g_fall;
static uint8_t *g_movement;
static float g_look_ahead = 1.3f; /* metres past the reach */
static float g_start_speed;       /* over the ground, before the jump */
static int g_on_ground, g_air_frames;
static uint8_t g_area;            /* 0 outdoors and in walk-in rooms */
/* The car that he climbs or holds on to, and where it was when the mod found its edge. */
typedef struct { float right[3], pad, forward[3], pad2, up[3], pad3, position[3], pad4; } Matrix;
static const uint8_t *g_car;
static Matrix g_car_start;
typedef void(__thiscall *SetPosition)(void *, float, float, float);
typedef void(__thiscall *SetHeading)(void *, float);
static SetPosition g_set_position;
static SetHeading g_set_heading;
/* The jump over a gap that has begun: the speed over the ground that it needs, and its direction. The speed is 0 in other jumps. */
static struct { float speed, x, y; } g_gap;
static char g_log[MAX_PATH];

static void log_line(const char *format, ...) {
    va_list args;
    va_start(args, format);
    plugin_log_v(g_log, format, args);
    va_end(args);
}

/* Is the sheet there at height `z`? `at` is 4 cm behind its face. */
static int sheet_at(const Vec *at, float dx, float dy, float z, void **entity) {
    ColPoint hit;
    Vec from = {at->x - dx * 0.2f, at->y - dy * 0.2f, z}, to = {at->x + dx * 0.1f, at->y + dy * 0.1f, z};
    memset(&hit, 0, sizeof hit);
    /* buildings, vehicles and objects, as Dynamic Locomotion does for the face */
    return LINE_OF_SIGHT(&from, &to, &hit, entity, 1, 1, 0, 1, 0, 0, 0, 0) && fabsf(hit.normal.z) < 0.6f;
}

/* A ray straight down can only hit the upper side of something. */
static uint8_t __cdecl down_hook(const Vec *from, float down_to, ColPoint *hit, void **entity, int a, int b, int c, int d, int e, int f, int g) {
    uint8_t found = g_vertical(from, down_to, hit, entity, a, b, c, d, e, f, g);
    if (found && hit->normal.z < 0) hit->normal = (Vec){-hit->normal.x, -hit->normal.y, -hit->normal.z};
    return found;
}

__attribute__((used)) int __cdecl find_top(const Arguments *a, const ColPoint *face, const uint8_t *frame, int place) {
    const int *f = a->flags;
    int found = down_hook(a->from, a->down_to, a->hit, a->entity, f[0], f[1], f[2], f[3], f[4], f[5], f[6]);
    if (place || (found && a->hit->normal.z >= FLAT && a->hit->point.z > face->point.z - 0.05f)) return found;
    float dx = *(const float *)(frame + FRAME_DIRECTION_X), dy = *(const float *)(frame + FRAME_DIRECTION_Y), z = face->point.z;
    void *entity = NULL;
    if (!sheet_at(a->from, dx, dy, z, &entity)) return found;
    if (sheet_at(a->from, dx, dy, a->from->z, &entity)) return found; /* a wall that is too high */
    while (z < a->from->z && sheet_at(a->from, dx, dy, z + 0.08f, &entity)) z += 0.08f;
    if (z >= a->from->z) return found;
    while (sheet_at(a->from, dx, dy, z + 0.01f, &entity)) z += 0.01f;
    *a->hit = *face;
    a->hit->point = (Vec){a->from->x, a->from->y, z};
    a->hit->normal = (Vec){0, 0, 1};
    *a->entity = entity;
    static int logged;
    if (logged < 30 && ++logged) log_line("A sheet without a top at %.1f %.1f: its edge is at %.2f.", a->from->x, a->from->y, z);
    return 1;
}

/* FindLedge has the face in ebx, its frame in ebp and the place, 0 to 16 in steps of 4, in edi. */
__asm__(".globl _find_top_hook\n_find_top_hook:\n leal 4(%esp), %eax\n pushl %edi\n pushl %ebp\n pushl %ebx\n pushl %eax\n"
        " call _find_top\n addl $16, %esp\n ret\n");
void find_top_hook(void);

static uint8_t __cdecl line_hook(const Vec *from, const Vec *to, ColPoint *hit, void **entity, int a, int b, int c, int d, int e, int f, int g, int h) {
    uint8_t found = g_line(from, to, hit, entity, a, b, c, d, e, f, g, h);
    Vec *n = &hit->normal;
    if (found && n->x * (to->x - from->x) + n->y * (to->y - from->y) + n->z * (to->z - from->z) > 0) *n = (Vec){-n->x, -n->y, -n->z};
    return found;
}

/* A jump may be somewhat faster than the run before it, but never fast enough to be hurt by it. */
static void *__thiscall speed_hook(Vec *result, float x, float y, float z) {
    float speed = sqrtf(x * x + y * y), limit = fminf(12 * PER_STEP, fmaxf(6 * PER_STEP, g_start_speed * 1.5f));
    if (speed > limit) {
        x *= limit / speed;
        y *= limit / speed;
    }
    if (g_gap.speed > 0 && !g_on_ground) {
        float forward = x * g_gap.x + y * g_gap.y;
        if (forward < g_gap.speed) {
            x = g_gap.x * g_gap.speed;
            y = g_gap.y * g_gap.speed;
        }
        if (g_air_frames < 6) z = fmaxf(z, GAP_LIFT);
    }
    z = fminf(z, MOST_UP(g_start_speed));
    return g_make_vector(result, x, y, z);
}

/* Is there a floor close below the edge, 0.6 m and 1 m behind it? */
static int floor_behind(const Ledge *ledge) {
    float dx = -sinf(ledge->heading), dy = cosf(ledge->heading);
    for (float away = 0.6f; away < 1.1f; away += 0.4f) {
        ColPoint hit;
        void *entity = NULL;
        Vec from = {ledge->edge.x + dx * away, ledge->edge.y + dy * away, ledge->edge.z + 0.5f};
        memset(&hit, 0, sizeof hit);
        if (!down_hook(&from, ledge->edge.z - RIM_MAX_DROP, &hit, &entity, 1, 1, 0, 1, 0, 0, 0) || hit.normal.z < FLAT) return 0;
    }
    return 1;
}

/* The car at an edge, or NULL when the edge is something else. */
static const uint8_t *car_at(const Ledge *ledge) {
    ColPoint hit;
    void *entity = NULL;
    float x = -sinf(ledge->heading) * 0.1f, y = cosf(ledge->heading) * 0.1f;
    Vec from = {ledge->edge.x + x, ledge->edge.y + y, ledge->edge.z + 0.3f};
    memset(&hit, 0, sizeof hit);
    if (!down_hook(&from, ledge->edge.z - 0.3f, &hit, &entity, 1, 1, 0, 1, 0, 0, 0) || !entity) return NULL;
    return (((const uint8_t *)entity)[0x36] & 7) == 2 ? entity : NULL;
}

static float car_speed(const uint8_t *car) {
    const Vec *speed = (const Vec *)(car + 0x44);
    return sqrtf(speed->x * speed->x + speed->y * speed->y + speed->z * speed->z);
}

/* Remember the car that he may climb now, and where it is. */
static void remember_car(const Ledge *ledge) {
    g_car = car_at(ledge);
    const Matrix *now = g_car ? *(const Matrix *const *)(g_car + 0x14) : NULL;
    if (now) g_car_start = *now; else g_car = NULL;
}

/* Is there no building and no object between two points? A car is never in the way of a climb onto itself. */
static int is_free(Vec from, Vec to) {
    ColPoint hit;
    void *entity = NULL;
    memset(&hit, 0, sizeof hit);
    return !LINE_OF_SIGHT(&from, &to, &hit, &entity, 1, 0, 0, 1, 0, 0, 0, 0);
}

/* Is there nothing above a place, up to a height, for something that reaches `width` to each side? */
static int is_free_above(Vec low, float height, float width) {
    for (int i = 0; i < 5; i++) {
        const float x = low.x + width * ((i == 1) - (i == 2)), y = low.y + width * ((i == 3) - (i == 4));
        if (!is_free((Vec){x, y, low.z}, (Vec){x, y, height})) return 0;
    }
    return 1;
}

/* Is there nothing between him and an edge above his middle, for example a ceiling with the floor of an attic above it? The way goes
 * straight up from where he is, with room for his upper body above the edge, and then over to the edge. When something is above him,
 * such as the eaves of a roof, he can also go up from a place that he can step to, close before the wall. `at` is his middle. */
static int way_is_free(const Vec *at, const Ledge *ledge) {
    const float x = -sinf(ledge->heading), y = cosf(ledge->heading), top = ledge->edge.z + ABOVE_EDGE, head = ledge->edge.z + HEAD_ROOM;
    const Vec over = {ledge->edge.x, ledge->edge.y, top};
    static const float before_wall[] = {0.35f, 0.65f, 1.0f, 1.3f};
    if (top <= at->z) return 1;
    if (is_free_above(*at, head, 0.1f) && is_free((Vec){at->x, at->y, top}, over)) return 1;
    if (!is_free((Vec){over.x - x * 0.2f, over.y - y * 0.2f, top}, over)) return 0; /* the wall goes on above the edge */
    for (int i = 0; i < 4; i++) {
        const Vec low = {over.x - x * before_wall[i], over.y - y * before_wall[i], at->z};
        const Vec high = {low.x, low.y, top};
        /* Below the open sky he may climb over the board along the eaves. In a room, such a board is a step in the ceiling. */
        if (is_free(*at, low) && is_free_above(low, head, 0.25f) && (is_free(high, over) || is_free(high, (Vec){high.x, high.y, high.z + 40}))) return 1;
    }
    return 0;
}

/* A bit for each 1.5 m of height, from 4.5 m below his feet. */
static uint8_t level(float above_feet) { return (uint8_t)(1 << (int)fmaxf(0, fminf(7, (above_feet + 4.5f) / 1.5f))); }

/* Is he in a space that nobody can walk out of, for example an attic? We follow the floor from his feet in steps of half a metre, through
 * doors and over stairs, until there is a place below the open sky or on a lower storey. Only buildings count, because doors are objects. */
static int is_shut_in(const Vec *at, float feet) {
    static uint8_t seen[SHUT_IN_SIZE][SHUT_IN_SIZE]; /* a bit for each level */
    static struct { uint8_t x, y; float z; } queue[SHUT_IN_PLACES];
    const float middle = SHUT_IN_SIZE / 2;
    int count = 1;
    memset(seen, 0, sizeof seen);
    queue[0].x = queue[0].y = SHUT_IN_SIZE / 2;
    queue[0].z = feet;
    for (int i = 0; i < count; i++) {
        const int x = queue[i].x, y = queue[i].y;
        const Vec here = {at->x + (x - middle) * 0.5f, at->y + (y - middle) * 0.5f, queue[i].z + 0.9f};
        ColPoint hit;
        void *entity = NULL;
        if (!LINE_OF_SIGHT(&here, &(Vec){here.x, here.y, here.z + 40}, &hit, &entity, 1, 0, 0, 0, 0, 0, 0, 0)) return 0;
        for (int side = 0; side < 4; side++) {
            const int dx = (side == 0) - (side == 1), dy = (side == 2) - (side == 3);
            const Vec next = {here.x + dx * 0.5f, here.y + dy * 0.5f, here.z};
            const int nx = x + dx, ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= SHUT_IN_SIZE || ny >= SHUT_IN_SIZE) return 0;
            if (seen[nx][ny] & level(queue[i].z - feet)) continue;
            const Vec head = {here.x, here.y, here.z + 0.8f}, next_head = {next.x, next.y, head.z};
            if (LINE_OF_SIGHT(&here, &next, &hit, &entity, 1, 0, 0, 0, 0, 0, 0, 0)) continue;
            if (LINE_OF_SIGHT(&head, &next_head, &hit, &entity, 1, 0, 0, 0, 0, 0, 0, 0)) continue;
            if (LINE_OF_SIGHT(&next, &next_head, &hit, &entity, 1, 0, 0, 0, 0, 0, 0, 0)) continue;
            if (!g_vertical(&next, next.z - 20, &hit, &entity, 1, 0, 0, 0, 0, 0, 0)) {
                /* He steps over a narrow gap in the floor, for example below a street door. */
                const Vec after = {next.x + dx * 0.5f, next.y + dy * 0.5f, next.z};
                if (!g_vertical(&after, after.z - 20, &hit, &entity, 1, 0, 0, 0, 0, 0, 0)) continue;
                hit.point.z = queue[i].z;
            }
            if (hit.point.z < feet - 1.5f) return 0;
            const uint8_t bit = level(hit.point.z - feet);
            if (seen[nx][ny] & bit) continue;
            if (count == SHUT_IN_PLACES) return 0;
            seen[nx][ny] |= bit;
            queue[count].x = (uint8_t)nx;
            queue[count].y = (uint8_t)ny;
            queue[count++].z = hit.point.z;
        }
    }
    return count >= SHUT_IN_LEAST;
}

/* Is there a space below the floor that he stands on, in which people can stand? */
static int is_above_room(const Vec *at, float feet) {
    ColPoint hit;
    void *entity = NULL;
    for (float z = feet - 0.05f; g_vertical(&(Vec){at->x, at->y, z}, feet - 6, &hit, &entity, 1, 0, 0, 0, 0, 0, 0); z = hit.point.z - 0.05f)
        if (z - hit.point.z > 1.9f) return 1;
    return 0;
}

static int is_in_attic(const Vec *at) {
    ColPoint hit;
    void *entity = NULL;
    /* In a jump, his feet are above the floor. */
    if (!g_vertical(at, at->z - 6, &hit, &entity, 1, 0, 0, 0, 0, 0, 0)) return 0;
    return is_above_room(at, hit.point.z) && is_shut_in(at, hit.point.z);
}

/* The mod looks for the top of a wall from above, so it finds the floor of an attic through the ceiling of the room. */
static int is_behind_ceiling(const void *world, Ledge *ledge) {
    const Vec *at = (const Vec *)((const uint8_t *)world + PLACE_IN_WORLD);
    if (way_is_free(at, ledge)) return 0;
    /* Someone in an attic can still climb out. The closed rooms of the game have their own area numbers. */
    static Vec last;
    static int last_in_attic = -1;
    if (last_in_attic < 0 || fabsf(at->x - last.x) + fabsf(at->y - last.y) + fabsf(at->z - last.z) > 0.5f) {
        last = *at;
        last_in_attic = g_area == 0 && is_in_attic(at);
    }
    static int logged;
    if (logged < 60 && ++logged)
        log_line("Something is between him and an edge of %.1f m: %s", ledge->height, last_in_attic ? "he climbs, because nobody can walk out of here." : "he only jumps.");
    if (last_in_attic) return 0;
    memset(ledge, 0, sizeof *ledge);
    return 1;
}

static uint8_t __thiscall grab_hook(void *world, Ledge *ledge, float reach, float below, float above) {
    uint8_t found = g_find_grab(world, ledge, reach, below, above);
    if (found && ledge->found && is_behind_ceiling(world, ledge)) return 0;
    if (found && ledge->found) remember_car(ledge);
    if (found && ledge->found && !ledge->room && floor_behind(ledge)) {
        ledge->room = 1;
        ledge->thin = 0;
        if (ledge->top_runs < 1) ledge->top_runs = 1;
    }
    return found;
}

/* Is there no floor between someone and the wall? */
static int gap_before(const float *position, float feet, const Ledge *ledge) {
    float x = ledge->edge.x - position[0], y = ledge->edge.y - position[1], length = sqrtf(x * x + y * y);
    if (length < 0.1f) return 0;
    for (int i = 0; i < 2; i++) {
        float away = i ? length - 0.4f : length * 0.6f;
        ColPoint hit;
        void *entity = NULL;
        Vec from = {position[0] + x / length * away, position[1] + y / length * away, feet + 0.4f};
        memset(&hit, 0, sizeof hit);
        if (down_hook(&from, feet - GAP_DEPTH, &hit, &entity, 1, 1, 0, 1, 0, 0, 0)) return 0;
    }
    return 1;
}

/* Does a climb end on top of the obstacle? He goes on in the direction that he looks. `at` is his position and `heading` his heading. */
static int climb_has_an_end(const float *at, float heading, const Ledge *ledge) {
    float x = -sinf(heading), y = cosf(heading), into = x * -sinf(ledge->heading) + y * cosf(ledge->heading);
    if (into < 0.2f) return 0;
    float past = fminf(0.7f, fmaxf(0.35f, ledge->top_runs - 0.1f));
    float straight = (ledge->edge.x - at[0]) * -sinf(ledge->heading) + (ledge->edge.y - at[1]) * cosf(ledge->heading), way = (straight + past) / into;
    ColPoint hit;
    void *entity = NULL;
    Vec end = {at[0] + x * way, at[1] + y * way, ledge->edge.z + 0.6f};
    memset(&hit, 0, sizeof hit);
    return down_hook(&end, ledge->edge.z - RIM_MAX_DROP, &hit, &entity, 1, 1, 0, 1, 0, 0, 0);
}

/* A climb needs some room past the edge, and only the top of the edge itself counts. The rim of a flat roof is too narrow, although the
 * roof is just behind it. */
static uint8_t __thiscall ledge_hook(void *world, Ledge *ledge) {
    uint8_t found = g_find_ledge(world, ledge);
    if (found && ledge->found && is_behind_ceiling(world, ledge)) return 0;
    if (found && ledge->found && ledge->room && ledge->top_runs < 1 && floor_behind(ledge)) ledge->top_runs = 1;
    if (found && ledge->found) remember_car(ledge);
    if (found && ledge->found && g_car && car_speed(g_car) > CAR_MOVES && ledge->distance > CAR_REACH) {
        memset(ledge, 0, sizeof *ledge);
        return 0;
    }
    const float *at = (const float *)world;
    if (found && ledge->found && ledge->room && ledge->height > 0.5f && !climb_has_an_end(at + 2, at[5], ledge)) {
        log_line("A climb of %.1f m would end beside the obstacle: he only jumps.", ledge->height);
        memset(ledge, 0, sizeof *ledge);
        return 0;
    }
    if (found && ledge->found && ledge->distance > ARM_LENGTH && ledge->height > 0.5f && gap_before(at + 2, at[10], ledge)) {
        float x = ledge->edge.x - at[2], y = ledge->edge.y - at[3], length = sqrtf(x * x + y * y);
        if (ledge->height <= GRAB_HEIGHT) {
            g_gap.speed = fminf(5.5f, fmaxf(2.5f, (ledge->distance - 0.5f) / 0.4f)) * PER_STEP;
            g_gap.x = x / length;
            g_gap.y = y / length;
            log_line("A gap of %.1f m before an edge of %.1f m: he jumps.", ledge->distance, ledge->height);
        }
        /* Without an edge the mod starts a jump. In the air it looks for an edge to grab. */
        memset(ledge, 0, sizeof *ledge);
        return 0;
    }
    return found;
}

static int ends_with(const Clip *clip, const char *end) {
    uint32_t n = (uint32_t)strlen(end);
    return clip->length >= n && !memcmp(clip->name + clip->length - n, end, n);
}

/* The two clips of a hop down, for the left and the right foot. Return how many we found. */
static int hop_clips(const Clip *clips, const Clip *end, float drop, float speed, uint32_t *out) {
    char left[64], right[64];
    const char *gait = speed > 3.5f ? "run" : "walk", *length = drop < 1.2f ? "short" : drop < 2 ? "medium" : "long";
    int found = 0;
    snprintf(left, sizeof left, "@%s@down@casual@%s@var_a/jump_lf", gait, length);
    snprintf(right, sizeof right, "@%s@down@casual@%s@var_a/jump_rf", gait, length);
    for (const Clip *c = clips; c < end && found < 2; c++)
        if (ends_with(c, left) || ends_with(c, right)) out[found++] = (uint32_t)(c - clips);
    return found;
}

/* The mod starts the clip for a fall at the pose that is most similar. For a short drop we offer it the first frames in the air of a hop
 * down, in place of the clips for a fall. */
static uint8_t __thiscall fall_hook(void *traversal, uint8_t *locomotion, const PedState *ped) {
    uint8_t *database = *(uint8_t **)(locomotion + 0x4C);
    float drop = ped->z - 1 - ped->ground;
    if (!database || !ped->has_ground || drop > SHORT_FALL) return g_fall(traversal, locomotion, ped);
    Clip *clips = *(Clip **)(database + 0x38), *clips_end = *(Clip **)(database + 0x3C);
    ClipSet *set = *(ClipSet **)(database + 0x44), *end = *(ClipSet **)(database + 0x48);
    while (set < end && set->kind != FALL_KIND) set++;
    if (set >= end) return g_fall(traversal, locomotion, ped);
    ClipSet all = *set;
    uint32_t hops[2], start[2], frames[2];
    int count = hop_clips(clips, clips_end, drop, g_start_speed / PER_STEP, hops);
    for (int i = 0; i < count; i++) {
        Clip *c = &clips[hops[i]];
        start[i] = c->start;
        frames[i] = c->frames;
        if (c->in_air < 1 || c->in_air + HOP_FRAMES >= (float)c->frames) continue;
        c->start += (uint32_t)c->in_air;
        c->frames = HOP_FRAMES;
    }
    if (count) {
        set->clips = hops;
        set->clips_end = hops + count;
    }
    uint8_t started = g_fall(traversal, locomotion, ped);
    set->clips = all.clips;
    set->clips_end = all.clips_end;
    for (int i = 0; i < count; i++) {
        clips[hops[i]].start = start[i];
        clips[hops[i]].frames = frames[i];
    }
    return started;
}

static void __cdecl message(void *context, const char *text) {
    static int logged;
    (void)context;
    if (logged < 600 && ++logged) log_line("Dynamic Locomotion: %s", text);
}

static int car_exists(const uint8_t *car) {
#ifdef FENCE_TEST
    (void)car;
    return 1;
#else
    const uint32_t *pool = VEHICLE_POOL;
    if (!pool || car < (const uint8_t *)pool[0]) return 0;
    uint32_t place = (uint32_t)(car - (const uint8_t *)pool[0]);
    return place % VEHICLE_SIZE == 0 && place / VEHICLE_SIZE < pool[2] && !(((const uint8_t *)pool[1])[place / VEHICLE_SIZE] & 0x80);
#endif
}

static int holds_car(int state) {
    return g_car && state >= 4 && state <= 10 && state != 7 && car_exists(g_car) && *(const Matrix *const *)(g_car + 0x14);
}

/* The mod moves him along a path in the world while he climbs. When he climbs a car, the path moves with the car. */
static void __thiscall position_hook(void *ped, float x, float y, float z) {
    if (holds_car(*(const int *)(g_movement + JUMP_STATE))) {
        const Matrix *a = &g_car_start, *b = *(const Matrix *const *)(g_car + 0x14);
        const float d[3] = {x - a->position[0], y - a->position[1], z - a->position[2]};
        float along[3], out[3];
        along[0] = d[0] * a->right[0] + d[1] * a->right[1] + d[2] * a->right[2];
        along[1] = d[0] * a->forward[0] + d[1] * a->forward[1] + d[2] * a->forward[2];
        along[2] = d[0] * a->up[0] + d[1] * a->up[1] + d[2] * a->up[2];
        for (int i = 0; i < 3; i++) out[i] = b->position[i] + along[0] * b->right[i] + along[1] * b->forward[i] + along[2] * b->up[i];
        x = out[0]; y = out[1]; z = out[2];
    }
    g_set_position(ped, x, y, z);
}

static void __thiscall heading_hook(void *ped, float heading) {
    if (holds_car(*(const int *)(g_movement + JUMP_STATE))) {
        const Matrix *a = &g_car_start, *b = *(const Matrix *const *)(g_car + 0x14);
        heading += atan2f(-b->forward[0], b->forward[1]) - atan2f(-a->forward[0], a->forward[1]);
    }
    g_set_heading(ped, heading);
}

/* Once per frame. */
static void before_frame(uint8_t *player) {
    const Vec *speed = (const Vec *)(player + 0x44);
    g_on_ground = player[0x46C] & 1;
    g_area = player[0x2F];
    g_air_frames = g_on_ground ? 0 : g_air_frames + 1;
    int *state = (int *)(g_movement + JUMP_STATE);
    /* States 4 to 6 and 8 to 10 are climbing, vaulting and holding on to an edge. */
    if (holds_car(*state) && car_speed(g_car) > CAR_THROWS) {
        *(Vec *)(player + 0x44) = *(const Vec *)(g_car + 0x44);
        player[0x46C] &= ~1;
        *state = 0;
        log_line("The car throws him off at %.0f m/s.", car_speed(g_car) / PER_STEP);
        g_car = NULL;
    }
    if (*state) return;
    g_gap.speed = 0;
    g_start_speed = sqrtf(speed->x * speed->x + speed->y * speed->y);
    g_look_ahead = fmaxf(1.3f, fminf(12, g_start_speed / PER_STEP) * *(const float *)(g_movement + JUMP_BUFFER));
}

static void *replace_call(uint8_t *code, void *target) {
    DWORD protection;
    if (code[0] != 0xE8 || !VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &protection)) return NULL;
    int32_t *offset = (int32_t *)(code + 1);
    void *old_target = code + 5 + *offset;
    *offset = (int32_t)((uint8_t *)target - (code + 5));
    VirtualProtect(code, 5, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    return old_target;
}

static int install(uint8_t *module) {
    if (!module) { log_line("Dynamic Locomotion is not loaded: off."); return 0; }
    const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(module + ((const IMAGE_DOS_HEADER *)module)->e_lfanew);
    const uint8_t *code = module + TOP_CALL;
    if (nt->FileHeader.TimeDateStamp != MOVEMENT_BUILD || code[0] != 0xE8 || code + 5 + *(const int32_t *)(code + 1) != module + TOP_FUNCTION) {
        log_line("Dynamic Locomotion is another build: off.");
        return 0;
    }
    DWORD protection;
    const float *look_ahead = &g_look_ahead;
    uint8_t *load = module + LOOK_AHEAD_LOAD;
    g_vertical = (VerticalLine)(void *)(module + TOP_FUNCTION);
    g_line = (LineOfSight)(void *)(module + LINE_FUNCTION);
    g_make_vector = (MakeVector)(void *)(module + SPEED_FUNCTION);
    g_movement = module;
    int ok = replace_call(module + TOP_CALL, (void *)find_top_hook) != NULL;
    for (int i = 0; i < 5; i++) ok &= replace_call(module + g_down_calls[i], (void *)down_hook) == (void *)(module + TOP_FUNCTION);
    for (int i = 0; i < 4; i++) ok &= replace_call(module + g_line_calls[i], (void *)line_hook) == (void *)(module + LINE_FUNCTION);
    g_set_position = (SetPosition)(void *)(module + POSITION_FUNCTION);
    g_set_heading = (SetHeading)(void *)(module + HEADING_FUNCTION);
    ok &= replace_call(module + POSITION_CALL, (void *)position_hook) == (void *)(module + POSITION_FUNCTION);
    ok &= replace_call(module + HEADING_CALL, (void *)heading_hook) == (void *)(module + HEADING_FUNCTION);
    ok &= replace_call(module + SPEED_CALL, (void *)speed_hook) == (void *)(module + SPEED_FUNCTION);
    FindLedge *ledge_entry = (FindLedge *)(void *)(module + FIND_LEDGE_ENTRY);
    g_find_ledge = (FindLedge)(void *)(module + FIND_LEDGE);
    if (*ledge_entry == g_find_ledge && VirtualProtect(ledge_entry, sizeof *ledge_entry, PAGE_READWRITE, &protection)) {
        *ledge_entry = ledge_hook;
        VirtualProtect(ledge_entry, sizeof *ledge_entry, protection, &protection);
    } else ok = 0;
    FindGrab *entry = (FindGrab *)(void *)(module + FIND_GRAB_ENTRY);
    g_find_grab = (FindGrab)(void *)(module + FIND_GRAB);
    g_fall = (Fall)(void *)(module + FALL);
    for (int i = 0; i < 3; i++) ok &= replace_call(module + g_fall_calls[i], (void *)fall_hook) == (void *)(module + FALL);
    if (*entry == g_find_grab && VirtualProtect(entry, sizeof *entry, PAGE_READWRITE, &protection)) {
        *entry = grab_hook;
        VirtualProtect(entry, sizeof *entry, protection, &protection);
    } else ok = 0;
#ifndef FENCE_TEST
    if (!*(void **)(module + MESSAGES)) *(void **)(module + MESSAGES) = (void *)message;
#endif
    if (!memcmp(load, "\xF3\x0F\x10\x05", 4) && VirtualProtect(load, 8, PAGE_EXECUTE_READWRITE, &protection)) {
        memcpy(load + 4, &look_ahead, 4);
        VirtualProtect(load, 8, protection, &protection);
        FlushInstructionCache(GetCurrentProcess(), load, 8);
    } else ok = 0;
    log_line(ok ? "1.5.0 on." : "1.5.0: not every place in Dynamic Locomotion was as expected.");
    return ok;
}

#ifndef FENCE_TEST
static Function g_process;
static void process_hook(void) {
    static int started;
    if (!started) { started = 1; install((uint8_t *)GetModuleHandleA(MOVEMENT)); }
    if (g_movement && PLAYER) before_frame(PLAYER);
    g_process();
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        DWORD n = GetModuleFileNameA(self, g_log, MAX_PATH);
        char *dot = strrchr(g_log, '.');
        if (!n || n >= MAX_PATH || !dot) return TRUE;
        strcpy(dot, ".log");
        g_process = (Function)replace_call((uint8_t *)GAME_PROCESS_CALL, (void *)process_hook);
        if (!g_process) log_line("The call to CGame::Process is not where we expect it: off.");
    }
    return TRUE;
}
#endif
