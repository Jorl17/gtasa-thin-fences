/* Looks for climbs through ceilings, with the real FindLedge and FindGrab of DynamicLocomotion.asi, the real collision code of gta_sa.exe,
 * and the collision that export_rooms.py wrote.
 *     test_ceilings <gta_sa.exe> <DynamicLocomotion.asi> <settings.bin> <rooms.bin> [details | after]
 * With one of the words, the search without the add-on is left out. With `details`, every edge that should not be there is printed. */
#include <stdio.h>
#include <stdlib.h>
#define FENCE_TEST
#define LINE_OF_SIGHT los
#include <stdint.h>
static uint8_t __cdecl los(const void *a, const void *b, void *hit, void **e, int x, int y, int p, int o, int d, int s, int c, int q);
#include "thin_fences.c"
#include "load_movement.h"

#define GAME_BASE ((uint8_t *)0x400000)
#define GAME_SIZE 0x1500000         /* with the sections near the end of the file, which have code too */
#define HAS_SPACE "CEILING_TEST_HAS_SPACE"
#define MOST_MODELS 1500
#define AROUND 40 /* metres around a room for the search outdoors */
#define PI 3.14159265f
#define HEADINGS 12

/* CCollisionData and CColModel of the game */
typedef struct { uint16_t spheres, boxes, triangles; uint8_t lines, flags; void *sphere, *box, *line, *point, *triangle, *plane; } ColData;
typedef struct { float bounds[10]; uint32_t flags; ColData *data; } ColModel;
_Static_assert(sizeof(ColData) == 0x20 && offsetof(ColModel, data) == 0x2C, "CColModel");
typedef struct { char name[24]; float matrix[18]; ColModel model; ColData data; uint8_t entity[0x40]; float low[3], high[3]; } Model;
typedef struct { Vec from; float unused; Vec to; float unused2; } ColLine;
/* `degrees` is the heading of the building and `half` the size of the room to each side. */
typedef struct { char name[33]; float x, y, degrees, half[2], low, high; int models; } Room;

static Model g_models[MOST_MODELS];
static Room g_room;
static int g_failed, g_details;
static float g_slowest; /* milliseconds for one search for a way out */

static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok    " : "FAILED", what); g_failed += !ok; }
static void __cdecl nothing(void *argument) { (void)argument; }

/* Read the part of gta_sa.exe that the game has between `first` and `last` in memory. */
static int load_part(const char *path, uint8_t *first, uint8_t *last) {
    static uint8_t header[0x1000];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fread(header, 1, sizeof header, f);
    const IMAGE_NT_HEADERS32 *nt = (void *)(header + ((IMAGE_DOS_HEADER *)header)->e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        uint8_t *from = GAME_BASE + s[i].VirtualAddress, *to = from + s[i].SizeOfRawData, *start = from < first ? first : from;
        if (to > last) to = last;
        if (start >= to) continue;
        fseek(f, (long)(s[i].PointerToRawData + (uint32_t)(start - from)), SEEK_SET);
        fread(start, 1, (size_t)(to - start), f);
    }
    fclose(f);
    return 1;
}

/* Start this program again with the memory of the game reserved, because Windows puts other things there while a program starts. The
 * program itself is at another address. */
static int start_with_space(void) {
    STARTUPINFOA startup = {.cb = sizeof startup};
    PROCESS_INFORMATION child;
    DWORD code = 2;
    char self[MAX_PATH];
    GetModuleFileNameA(NULL, self, MAX_PATH);
    SetEnvironmentVariableA(HAS_SPACE, "1");
    if (!CreateProcessA(self, GetCommandLineA(), NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL, &startup, &child)) return 2;
    if (VirtualAllocEx(child.hProcess, GAME_BASE, GAME_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
        ResumeThread(child.hThread);
        if (WaitForSingleObject(child.hProcess, 100000) == WAIT_OBJECT_0) GetExitCodeProcess(child.hProcess, &code);
    } else printf("the space of the game is not free: %lu\n", GetLastError());
    TerminateProcess(child.hProcess, 2);
    return (int)code;
}

static int load_game(const char *path) {
    if (!load_part(path, GAME_BASE, GAME_BASE + GAME_SIZE)) return 0;
    /* The collision functions register destructors for their static matrices, and move the planes of the triangles in a cache. */
    jump((uint8_t *)0x821D1E, (void *)nothing);
    jump((uint8_t *)0x416330, (void *)nothing);
    return 1;
}

static void *read_new(FILE *f, size_t size) {
    void *p = calloc(1, size + 16);
    if (size && fread(p, size, 1, f) != 1) exit(2);
    return p;
}

/* The box in the world around a model. */
static void find_box(Model *m) {
    const float *b = m->model.bounds, *q = m->matrix;
    for (int i = 0; i < 3; i++) m->low[i] = m->high[i] = q[12 + i];
    for (int axis = 0; axis < 3; axis++)
        for (int i = 0; i < 3; i++) {
            const float one = b[axis] * q[4 * axis + i], other = b[axis + 3] * q[4 * axis + i];
            m->low[i] += fminf(one, other);
            m->high[i] += fmaxf(one, other);
        }
}

/* Read the next room and the models around it. */
static int next_room(FILE *f) {
    memset(&g_room, 0, sizeof g_room);
    if (fread(g_room.name, 32, 1, f) != 1) return 0;
    if (fread(&g_room.x, 4, 8, f) != 8 || g_room.models > MOST_MODELS) exit(2);
    for (int i = 0; i < g_room.models; i++) {
        Model *m = &g_models[i];
        uint32_t n[4], kind;
        free(m->data.sphere); free(m->data.box); free(m->data.point); free(m->data.triangle); free(m->data.plane);
        memset(m, 0, sizeof *m);
        if (fread(m->name, 24, 1, f) != 1 || fread(&kind, 4, 1, f) != 1 || fread(m->matrix, 64, 1, f) != 1 || fread(m->model.bounds, 40, 1, f) != 1 || fread(n, 4, 4, f) != 4) exit(2);
        m->data = (ColData){.spheres = (uint16_t)n[0], .boxes = (uint16_t)n[1], .triangles = (uint16_t)n[3]};
        m->data.sphere = read_new(f, 20 * n[0]);
        m->data.box = read_new(f, 28 * n[1]);
        m->data.point = read_new(f, 6 * n[2]);
        m->data.triangle = read_new(f, 8 * n[3]);
        m->data.plane = calloc(n[3] + 1, 10);
        for (uint32_t t = 0; t < n[3]; t++) /* CColTrianglePlane::Set */
            ((void(__thiscall *)(void *, void *, void *))0x411660)((uint8_t *)m->data.plane + 10 * t, m->data.point, (uint8_t *)m->data.triangle + 8 * t);
        m->model.data = &m->data;
        m->entity[0x36] = (uint8_t)kind;
        find_box(m);
    }
    return 1;
}

static int near_line(const Model *m, const ColLine *l, float margin) {
    const float *from = &l->from.x, *to = &l->to.x;
    for (int i = 0; i < 3; i++)
        if (fminf(from[i], to[i]) > m->high[i] + margin || fmaxf(from[i], to[i]) < m->low[i] - margin) return 0;
    return 1;
}

/* CWorld::ProcessLineOfSight and CWorld::ProcessVerticalLine for our models: the nearest hit, from the functions in CCollision. */
static uint8_t hit_world(const Vec *from, Vec to, int vertical, ColPoint *hit, void **entity, int buildings, int objects) {
    typedef uint8_t(__cdecl *Line)(const ColLine *, const void *matrix, ColModel *, ColPoint *, float *, int, int, void *);
    const Line line = (Line)(vertical ? 0x417BF0u : 0x417950u);
    const ColLine l = {*from, 0, to, 0};
    float nearest = 1;
    uint8_t found = 0;
    for (int i = 0; i < g_room.models; i++)
        if ((g_models[i].entity[0x36] == 4 ? objects : buildings) && near_line(&g_models[i], &l, 0.01f) && line(&l, g_models[i].matrix, &g_models[i].model, hit, &nearest, 0, 0, NULL)) {
            found = 1;
            *entity = g_models[i].entity;
        }
    return found;
}
static uint8_t __cdecl los(const void *a, const void *b, void *hit, void **e, int x, int y, int p, int o, int d, int s, int c, int q) {
    (void)y; (void)p; (void)d; (void)s; (void)c; (void)q;
    return hit_world(a, *(const Vec *)b, 0, hit, e, x, o);
}
static uint8_t __cdecl vertical(const Vec *a, float z, ColPoint *hit, void **e, int x, int y, int p, int o, int d, int s, void *q) {
    (void)y; (void)p; (void)d; (void)s; (void)q;
    return hit_world(a, (Vec){a->x, a->y, z}, 1, hit, e, x, o);
}

/* The height of the first surface below or above a point, or `otherwise`. */
static float surface(float x, float y, float from, float to, float otherwise) {
    ColPoint hit;
    void *entity;
    return hit_world(&(Vec){x, y, from}, (Vec){x, y, to}, 1, &hit, &entity, 1, 1) ? hit.point.z : otherwise;
}

/* Do the spheres of CJ touch something when his middle is at `at`? `push` gets the sum of the directions away from it. */
static int touches(Vec at, Vec *push) {
    static float sphere[3][5] = {{0, 0, -0.2f, 0.35f}, {0, 0, 0.2f, 0.35f}, {0, 0, 0.6f, 0.35f}};
    static ColData data = {.spheres = 3, .sphere = sphere};
    static ColModel body = {{-0.35f, -0.35f, -1, 0.35f, 0.35f, 0.95f, 0, 0, 0, 1}, 0, &data};
    static ColPoint points[64], line_points[8];
    float matrix[18] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at.x, at.y, at.z}, most[8];
    int count = 0;
    *push = (Vec){0, 0, 0};
    for (int i = 0; i < g_room.models; i++) {
        const ColLine l = {{at.x, at.y, at.z - 1}, 0, {at.x, at.y, at.z + 1}, 0};
        if (!near_line(&g_models[i], &l, 0.4f)) continue;
        for (int k = 0; k < 8; k++) most[k] = 1;
        int n = ((int(__cdecl *)(void *, void *, void *, void *, void *, void *, void *, int))0x4185C0)(
            matrix, &body, g_models[i].matrix, &g_models[i].model, points, line_points, most, 0);
        for (int k = 0; k < n; k++) *push = (Vec){push->x + points[k].normal.x, push->y + points[k].normal.y, push->z + points[k].normal.z};
        count += n;
    }
    return count;
}

/* What the mod finds for someone at `at` with his feet at `feet`, on the ground or in the air. */
static int find_edge(Vec at, float feet, float heading, int in_air, Ledge *out) {
    static float world[0x20];
    Ledge ledge[2];
    memset(world, 0, sizeof world);
    memset(ledge, 0, sizeof ledge);
    *(uint8_t **)world = dl + 0x65960;
    world[2] = at.x; world[3] = at.y; world[4] = at.z; world[5] = heading; world[10] = feet;
    if (in_air) { world[6] = -sinf(heading) * 2; world[7] = cosf(heading) * 2; }
    ((uint8_t *)world)[0x2C] = 1;
    int ok = in_air ? (*(FindGrab *)(void *)(dl + FIND_GRAB_ENTRY))(world, ledge, 1, -0.1f, 1.35f) : (*(FindLedge *)(void *)(dl + FIND_LEDGE_ENTRY))(world, ledge);
    *out = *ledge;
    return ok && ledge->found;
}

/* What is around an edge that he should not reach: the way up at several places before the wall. */
static void print_details(Vec feet, float lift, float ceiling, const Ledge *l) {
    const float x = -sinf(l->heading), y = cosf(l->heading), middle = feet.z + 1 + lift;
    printf("        at %.2f %.2f %.2f ceiling %.2f, edge %.2f %.2f %.2f thin %d room %d. Surfaces above:", feet.x, feet.y, feet.z, ceiling, l->edge.x, l->edge.y, l->edge.z, l->thin, l->room);
    for (int i = 1; i < 4; i++) {
        const float away = i == 1 ? 0.35f : i == 2 ? 0.65f : 1, u = l->edge.x - x * away, v = l->edge.y - y * away;
        printf(" %.2f%s", surface(u, v, middle, middle + 12, 0), is_free((Vec){feet.x, feet.y, middle}, (Vec){u, v, middle}) ? "" : " (a wall between)");
    }
    printf("\n");
}

typedef struct { int places, found, through, free, eaves, attic, ways_out, not_stopped; Ledge example; Vec at; } Count;

/* Can the body of CJ really move to the edge: to a place before the wall, and then up until his head is above the edge? */
static int body_can_reach(Vec at, const Ledge *l) {
    static const float before[] = {0.4f, 0.7f, 1, 1.3f};
    const float x = -sinf(l->heading), y = cosf(l->heading);
    Vec push;
    for (int i = 0; i < 4; i++) {
        const Vec to = {l->edge.x - x * before[i], l->edge.y - y * before[i], at.z};
        const float length = hypotf(to.x - at.x, to.y - at.y);
        int hit = 0;
        for (float d = 0; d < length && !hit; d += 0.1f) hit = touches((Vec){at.x + (to.x - at.x) * d / length, at.y + (to.y - at.y) * d / length, at.z}, &push);
        for (float z = at.z; z < l->edge.z - 0.5f && !hit; z += 0.1f) hit = touches((Vec){to.x, to.y, z}, &push);
        if (!hit) return 1;
    }
    return 0;
}

/* Is there open sky within 1.3 m, without a wall between? Then he is outdoors, below eaves or next to a door. */
static int is_near_sky(Vec at) {
    for (int i = 0; i < 48; i++) {
        const float away = 0.45f * (float)(i / 16 + 1), x = at.x + away * sinf((float)i * PI / 8), y = at.y + away * cosf((float)i * PI / 8);
        if (is_free(at, (Vec){x, y, at.z}) && surface(x, y, at.z, at.z + 40, 1e9f) > 1e8f) return 1;
    }
    return 0;
}

static void look_from(Vec feet, int in_air, int in_attic, Count *c) {
    const float ceiling = surface(feet.x, feet.y, feet.z + 0.5f, feet.z + 12, 1e9f), lift = in_air ? fminf(0.6f, ceiling - feet.z - 1.95f) : 0;
    Vec push;
    if (ceiling < feet.z + 1.95f || ceiling > feet.z + 6 || touches((Vec){feet.x, feet.y, feet.z + 1.05f}, &push)) return; /* no room for him, or outdoors */
    /* In a jump he rises at most 0.1 m in a step. The ceiling must push him down while the middle of his head is still below it. */
    if (!in_air && !touches((Vec){feet.x, feet.y, ceiling - 1}, &push)) /* the walls are not in his way up there */
        for (float below = 0.3f; below > 0.05f; below -= 0.1f) {
            if (!touches((Vec){feet.x, feet.y, ceiling - below - 0.6f}, &push) || push.z >= 0) {
                c->not_stopped++;
                if (g_details) printf("        a jump at %.2f %.2f %.2f is not stopped by the ceiling at %.2f: %.1f m below it, push %.2f %.2f %.2f\n", feet.x, feet.y, feet.z, ceiling, below, push.x, push.y, push.z);
                break;
            }
        }
    if (in_attic) {
        c->attic++;
        if (g_details && !in_air) printf("        shut in at %.2f %.2f %.2f, ceiling %.2f\n", feet.x, feet.y, feet.z, ceiling);
        for (int i = 0; i < HEADINGS; i++) {
            Ledge l;
            c->ways_out += find_edge((Vec){feet.x, feet.y, feet.z + 1 + lift}, feet.z + lift, i * 2 * PI / HEADINGS, in_air, &l);
        }
        return;
    }
    c->places++;
    for (int i = 0; i < HEADINGS; i++) {
        Ledge l;
        if (!find_edge((Vec){feet.x, feet.y, feet.z + 1 + lift}, feet.z + lift, i * 2 * PI / HEADINGS, in_air, &l)) continue;
        c->found++;
        if (l.edge.z < ceiling - 0.05f) continue;
        if (body_can_reach((Vec){feet.x, feet.y, feet.z + 1.05f + lift}, &l)) { c->free++; continue; }
        if (is_near_sky((Vec){feet.x, feet.y, feet.z + 1})) { c->eaves++; continue; }
        if (g_details) print_details(feet, lift, ceiling, &l);
        if (!c->through++) { c->example = l; c->at = (Vec){feet.x, feet.y, feet.z}; }
    }
}

/* Try every place in the room, on its floor and on its furniture. */
static void search_room(Count count[2]) {
    memset(count, 0, 2 * sizeof *count);
    const float step = fmaxf(0.5f, sqrtf(4 * g_room.half[0] * g_room.half[1]) / 24); /* larger rooms have fewer places for each square metre */
    const float a = g_room.degrees * PI / 180, c = cosf(a), s = sinf(a);
    for (float u = -g_room.half[0]; u < g_room.half[0]; u += step)
        for (float v = -g_room.half[1]; v < g_room.half[1]; v += step) {
            const float x = g_room.x + u * c - v * s, y = g_room.y + u * s + v * c;
            float from = g_room.high;
            for (int layer = 0; layer < 12 && from > g_room.low; layer++) {
                const float floor = surface(x, y, from, g_room.low, -1e9f);
                if (floor < g_room.low) break;
                const float room = surface(x, y, floor + 0.5f, floor + 12, 1e9f) - floor;
                if (room > 1.95f && room < 6) {
                    LARGE_INTEGER before, after, second;
                    QueryPerformanceFrequency(&second);
                    QueryPerformanceCounter(&before);
                    const int in_attic = is_in_attic(&(Vec){x, y, floor + 1});
                    QueryPerformanceCounter(&after);
                    g_slowest = fmaxf(g_slowest, (float)(after.QuadPart - before.QuadPart) * 1000 / (float)second.QuadPart);
                    for (int in_air = 0; in_air < 2; in_air++) look_from((Vec){x, y, floor}, in_air, in_attic, &count[in_air]);
                }
                from = floor - 0.05f;
            }
        }
}

/* How many edges the mod finds outdoors, and how many of them the add-on refuses because something is in the way. */
static void search_outdoors(int refused[2], int found[2]) {
    refused[0] = refused[1] = found[0] = found[1] = 0;
    for (float x = g_room.x - AROUND; x < g_room.x + AROUND; x += 1.9f)
        for (float y = g_room.y - AROUND; y < g_room.y + AROUND; y += 1.9f) {
            const float floor = surface(x, y, g_room.high + 30, g_room.low - 30, -1e9f);
            if (floor < -1e8f) continue;
            for (int in_air = 0; in_air < 2; in_air++)
                for (int i = 0; i < HEADINGS; i++) {
                    float world[0x20] = {0};
                    Ledge l[2] = {0};
                    const float heading = i * 2 * PI / HEADINGS, lift = in_air * 0.8f;
                    *(uint8_t **)world = dl + 0x65960;
                    world[2] = x; world[3] = y; world[4] = floor + 1 + lift; world[5] = heading; world[10] = floor + lift;
                    world[6] = -sinf(heading) * 4 * in_air; world[7] = cosf(heading) * 4 * in_air;
                    ((uint8_t *)world)[0x2C] = 1;
                    if (!(in_air ? g_find_grab(world, l, 1, -0.1f, 1.35f) : g_find_ledge(world, l)) || !l->found) continue;
                    if (in_air && !l->room && !floor_behind(l)) continue; /* he never grabs these */
                    found[in_air]++;
                    if (way_is_free((const Vec *)(world + 2), l)) continue;
                    if (refused[in_air]++ < 6 || g_details) {
                        printf("        %s, a body can %sreach it:\n", in_air ? "in a jump" : "on foot", body_can_reach((Vec){x, y, floor + 1.05f + lift}, l) ? "" : "not ");
                        print_details((Vec){x, y, floor}, lift, surface(x, y, floor + 1, floor + 40, 0), l);
                    }
                }
        }
}

static void print_count(const char *what, const Count *c) {
    printf("        %-12s %5d places, %5d edges, %4d behind a ceiling, %3d with a free way, %3d around eaves", what, c->places, c->found, c->through, c->free, c->eaves);
    if (c->through) printf(", for example at %.2f %.2f %.2f: %.2f m high, %.2f m away", c->at.x, c->at.y, c->at.z, c->example.height, c->example.distance);
    printf("\n");
    if (c->not_stopped) printf("                     %d places where the ceiling does not stop a jump\n", c->not_stopped);
    if (c->attic) printf("                     %d places nobody can walk out of, with %d climbs\n", c->attic, c->ways_out);
}

/* How many of the directions from a place lead to a climb. `edge` gets the highest edge. */
static int climbs_from(Vec feet, float *edge) {
    int found = 0;
    *edge = 0;
    for (int i = 0; i < 24; i++) {
        Ledge l;
        if (!find_edge((Vec){feet.x, feet.y, feet.z + 1}, feet.z, i * PI / 12, 0, &l)) continue;
        found++;
        *edge = fmaxf(*edge, l.edge.z);
    }
    return found;
}

/* The house of Angel Pine has furniture of 0.43 m in the bedroom, a ceiling at 32.72 and the floor of an attic at 33.94. */
static void check_house(int with) {
    float edge;
    const int up = climbs_from((Vec){-2076.64f, -2321.96f, 30.6f}, &edge);
    printf("        from the furniture: %d climbs, up to %.2f\n", up, edge);
    if (with) check(!up, "he cannot climb from the furniture into the attic");
    else check(up && edge > 33.9f, "without the add-on, he climbs from the furniture into the attic");
    const int out = climbs_from((Vec){-2075.4f, -2322.6f, 33.94f}, &edge);
    printf("        from the attic: %d climbs, up to %.2f\n", out, edge);
    check(out, "he can climb out of the attic");
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 5) return 2;
    if (!getenv(HAS_SPACE)) return start_with_space();
    if (!load_game(argv[1]) || !load_movement(argv[2], argv[3], (void *)los, (void *)vertical)) { printf("could not load the game or the mod\n"); return 2; }
    g_vertical = (VerticalLine)(void *)vertical; /* also before the add-on is installed */
    strcpy(g_log, "test_ceilings.log");
    for (int with = argc > 5; with < 2; with++) {
        if (with) check(install(dl), "installed");
        g_details = with && argc > 5 && !strcmp(argv[5], "details");
        FILE *f = fopen(argv[4], "rb");
        int through = 0, loose = 0;
        char first[33] = "";
        while (next_room(f)) {
            Count count[2];
            search_room(count);
            if (!strcmp(g_room.name, "HouseAngelPine")) check_house(with);
            if (!*first) strcpy(first, g_room.name);
            printf("%s, %s the add-on\n", g_room.name, with ? "with" : "without");
            printf("        the slowest search for a way out: %.1f ms\n", g_slowest);
            print_count("on the floor", &count[0]);
            print_count("in a jump", &count[1]);
            through += count[0].through + count[1].through;
            loose += count[0].not_stopped;
        }
        fclose(f);
        if (with) {
            f = fopen(argv[4], "rb");
            while (next_room(f)) {
                int refused[2], found[2];
                search_outdoors(refused, found);
                printf("%s, outdoors: %d edges on foot, %d refused. %d in a jump, %d refused\n", g_room.name, found[0], refused[0], found[1], refused[1]);
            }
            fclose(f);
        }
        check(!loose, "every ceiling stops a jump");
        if (with) check(!through, "nobody climbs through a ceiling");
        else if (!strcmp(first, "HouseAngelPine")) check(through, "without the add-on, people climb through ceilings, as in the game");
        else printf("        without the add-on: %d climbs through ceilings\n", through);
    }
    printf("%d failed\n", g_failed);
    return g_failed;
}
