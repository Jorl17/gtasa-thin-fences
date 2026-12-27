/* Runs the real SAWorld::FindLedge of DynamicLocomotion.asi against the fence of the trailer park, from both sides of every part.
 *     test_thin_fences <DynamicLocomotion.asi> <fence.txt> <settings.bin> */
#include <stdio.h>
#include <stdlib.h>
#define FENCE_TEST
#define LINE_OF_SIGHT los
#include <stdint.h>
static uint8_t __cdecl los(const void *a, const void *b, void *hit, void **e, int x, int y, int p, int o, int d, int s, int c, int q);
#include "thin_fences.c"
static float tri[400][9]; static int tris, failed; static float ground;
static float box[6]; static int with_box;
static float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec sub(Vec a, Vec b) { return (Vec){a.x - b.x, a.y - b.y, a.z - b.z}; }
static Vec cross(Vec a, Vec b) { return (Vec){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static int g_rays;
static int ray(Vec o, Vec to, ColPoint *hit) {
    g_rays++;
    Vec d = sub(to, o), best_n = {0}; float best = 2;
    for (int i = 0; i < tris; i++) {
        Vec p = *(Vec *)tri[i], e1 = sub(*(Vec *)(tri[i] + 3), p), e2 = sub(*(Vec *)(tri[i] + 6), p), h = cross(d, e2);
        float det = dot(e1, h); if (fabsf(det) < 1e-9f) continue;
        Vec s = sub(o, p), k = cross(s, e1); float u = dot(s, h) / det, v = dot(d, k) / det, t = dot(e2, k) / det;
        if (u < 0 || v < 0 || u + v > 1 || t < 0 || t > 1 || t >= best) continue;
        best = t; best_n = cross(e2, e1); /* the game does not turn it to the start of the line */
    }
    if (with_box) {
        float lo = 0, hi = 1; int axis = -1; const float *a = &o.x, *b = &d.x;
        for (int i = 0; i < 3 && lo <= hi; i++) {
            if (fabsf(b[i]) < 1e-9f) { if (a[i] < box[i] || a[i] > box[i + 3]) lo = 2; continue; }
            float x = (box[i] - a[i]) / b[i], y = (box[i + 3] - a[i]) / b[i];
            if (fminf(x, y) > lo) { lo = fminf(x, y); axis = i; }
            hi = fminf(hi, fmaxf(x, y));
        }
        if (lo <= hi && axis >= 0 && lo < best) { best = lo; best_n = (Vec){0}; (&best_n.x)[axis] = b[axis] > 0 ? -1 : 1; }
    }
    if (d.z < 0 && o.z > ground && to.z <= ground) { float t = (ground - o.z) / d.z; if (t < best) { best = t; best_n = (Vec){0, 0, 1}; } }
    if (best > 1) return 0;
    float l = sqrtf(dot(best_n, best_n));
    memset(hit, 0, sizeof *hit);
    hit->point = (Vec){o.x + d.x * best, o.y + d.y * best, o.z + d.z * best}; hit->normal = (Vec){best_n.x / l, best_n.y / l, best_n.z / l};
    return 1;
}
static uint8_t __cdecl los(const void *a, const void *b, void *h, void **e, int x, int y, int p, int o, int d, int s, int c, int q) {
    (void)x; (void)y; (void)p; (void)o; (void)d; (void)s; (void)c; (void)q; *e = tri; return (uint8_t)ray(*(const Vec *)a, *(const Vec *)b, h); }
static uint8_t g_entity[0x100];
static uint8_t __cdecl vertical(const Vec *a, float z, ColPoint *h, void **e, int x, int y, int p, int o, int d, int s, void *q) {
    (void)x; (void)y; (void)p; (void)o; (void)d; (void)s; (void)q; *e = g_entity; return (uint8_t)ray(*a, (Vec){a->x, a->y, z}, h); }
#include "load_movement.h"
/* The ledge that the mod finds for someone `g_away` metres in front of `face`, or 0. */
static float g_away = 1;
static int ledge(Vec face, float nx, float ny, float *out) {
    static uint8_t world[0x80]; static uint32_t result[12];
    float x = face.x + nx * g_away, y = face.y + ny * g_away;
    memset(world, 0, sizeof world); memset(result, 0, sizeof result);
    *(uint8_t **)world = dl + 0x65960;
    *(float *)(world + 8) = x; *(float *)(world + 0xC) = y; *(float *)(world + 0x10) = ground + 1;
    *(float *)(world + 0x14) = atan2f(nx, -ny); /* he looks at the face: (-sin, cos) */
    *(float *)(world + 0x28) = ground; world[0x2C] = 1;
    memcpy(out, result, sizeof result);
    int ok = (uint8_t)((int(__thiscall *)(void *, void *))(void *)(dl + 0x4E90))(world, result);
    memcpy(out, result, sizeof result);
    return ok && (uint8_t)result[0];
}
/* These triangles are the concrete base below the fence, which is solid. */
static int is_base(int i) { return i < 4 || (i > 10 && i < 15) || i == 24 || i == 25 || i > 31; }
static void all(int *found, int *tested, int *right) {
    *found = *tested = *right = 0;
    for (int i = 0; i < tris; i++) {
        if (is_base(i)) continue;
        const float *t = tri[i]; Vec n = cross(sub(*(Vec *)(t + 3), *(Vec *)t), sub(*(Vec *)(t + 6), *(Vec *)t));
        float l = sqrtf(dot(n, n)), k = hypotf(n.x, n.y); if (l < 1e-6f || fabsf(n.z / l) > 0.5f) continue;
        Vec c = {(t[0] + t[3] + t[6]) / 3, (t[1] + t[4] + t[7]) / 3, 0};
        float top = -1e9f, low = 1e9f; ColPoint h;
        /* the real edge above this place */
        for (float z = -3; z < 6; z += 0.01f) if (ray((Vec){c.x + n.x / k * .3f, c.y + n.y / k * .3f, z}, (Vec){c.x - n.x / k * .3f, c.y - n.y / k * .3f, z}, &h)) { if (z > top) top = z; if (z < low) low = z; }
        if (top - low < 0.65f || top - low > 3.2f) continue;
        ground = low - 0.02f;
        for (int side = -1; side < 2; side += 2) {
            float out[12]; (*tested)++;
            if (ledge((Vec){c.x, c.y, ground + 0.5f}, side * n.x / k, side * n.y / k, out)) {
                (*found)++;
                int match = 0; for (int q = 1; q < 12; q++) match |= fabsf(out[q] - top) < 0.06f || fabsf(out[q] - (top - ground)) < 0.06f;
                *right += match;
                if (!match || i % 9 == 0) printf("        triangle %d side %d: edge %.2f, real %.2f | height %.2f distance %.2f flags %08X %.2f %.2f\n", i, side, out[3], top, out[5], out[6], *(uint32_t *)&out[7], out[8], out[9]);
            }
        }
    }
}
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok    " : "FAILED", what); failed += !ok; }
static ClipSet *g_sets; static Clip *g_clips; static int g_count; static uint32_t g_first, g_start, g_frames;
static uint8_t __thiscall fake_fall(void *t, uint8_t *l, const PedState *p) {
    (void)t; (void)l; (void)p; g_count = (int)(g_sets[1].clips_end - g_sets[1].clips); g_first = *g_sets[1].clips; g_start = g_clips[g_first].start; g_frames = g_clips[g_first].frames; return 1; }
static Vec g_place; static float g_turned;
static void __thiscall fake_position(void *p, float x, float y, float z) { (void)p; g_place = (Vec){x, y, z}; }
static void __thiscall fake_heading(void *p, float h) { (void)p; g_turned = h; }
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 4) return 2;
    FILE *f = fopen(argv[2], "r"); float *p = tri[0];
    while (tris < 400 && fscanf(f, "%f%f%f%f%f%f%f%f%f", p, p + 1, p + 2, p + 3, p + 4, p + 5, p + 6, p + 7, p + 8) == 9) p = tri[++tris];
    fclose(f);
    if (!load_movement(argv[1], argv[3], (void *)los, (void *)vertical)) return 2;
    strcpy(g_log, "test_thin_fences.log");
    int found, tested, right;
    all(&found, &tested, &right);
    printf("        without the add-on: an edge at %d of %d places of the fence\n", found, tested);
    check(tested > 20 && !found, "the mod finds no edge on this fence, as in the game");
    int keep = tris; tris = 0; with_box = 1; float b[6] = {-5, -0.04f, 0, 5, 0.04f, 1.1f}, before[12], after[12]; memcpy(box, b, sizeof b); ground = 0;
    int normal_before = ledge((Vec){0, -0.04f, 0.5f}, 0, -1, before);
    check(install(dl), "installed");
    int normal_after = ledge((Vec){0, -0.04f, 0.5f}, 0, -1, after);
    check(normal_before && normal_after && !memcmp(before, after, sizeof before), "a normal fence gives the same result as before");
    printf("        normal fence: %.2f %.2f %.2f %.2f %.2f %.2f | %08X %.2f %.2f\n", after[1], after[2], after[3], after[4], after[5], after[6], *(uint32_t *)&after[7], after[8], after[9]);
    int rays = g_rays; float wall[12]; b[5] = 6; memcpy(box, b, sizeof b); 
    check(!ledge((Vec){0, -0.04f, 0.5f}, 0, -1, wall), "a wall of 6 m is still too high");
    printf("        %d rays for the wall\n", g_rays - rays);
    with_box = 0; tris = keep;
    all(&found, &tested, &right);
    printf("        with the add-on: an edge at %d of %d places, at the right height at %d\n", found, tested, right);
    check(found >= tested * 9 / 10 && right == found, "it finds the edge of the fence");
    g_away = 5; g_look_ahead = 0.4f;
    tris = 0; with_box = 1; b[5] = 1.1f; memcpy(box, b, sizeof b); ground = 0;
    check(!ledge((Vec){0, -0.04f, 0.5f}, 0, -1, wall), "someone who stands 5 m away does not find a fence");
    static uint8_t player[0x500]; *(float *)(player + 0x44) = 10 * PER_STEP;
    before_frame(player);
    printf("        at 10 m/s it looks %.1f m past the reach\n", g_look_ahead);
    check(ledge((Vec){0, -0.04f, 0.5f}, 0, -1, wall) && fabsf(wall[3] - 1.1f) < 0.01f && fabsf(wall[6] - 5) < 0.05f, "someone who sprints 5 m away finds it, with the right height and distance");
    Vec v; speed_hook(&v, 35 * PER_STEP, 0, -0.05f);
    check(v.x <= 12.001f * PER_STEP && v.z == -0.05f, "a stuck jump at 35 m/s is limited to 12, and the fall stays the same");
    speed_hook(&v, 0, 10.5f * PER_STEP, 0.05f);
    check(v.y == 10.5f * PER_STEP && v.z == 0.05f, "a normal jump from a sprint keeps its speed");
    *(float *)(player + 0x44) = 0; before_frame(player); speed_hook(&v, 35 * PER_STEP, 0, 0);
    check(v.x <= 6.001f * PER_STEP, "a stuck jump from standing is limited to 6");
    if (argc > 4) {
        /* the roof next to the bin behind the Ammu-Nation of Angel Pine, and the places of a jump that failed in the game */
        float *q = tri[0]; tris = 0; with_box = 0; ground = -1.82f;
        f = fopen(argv[4], "r");
        while (tris < 399 && fscanf(f, "%f%f%f%f%f%f%f%f%f", q, q + 1, q + 2, q + 3, q + 4, q + 5, q + 6, q + 7, q + 8) == 9) q = tri[++tris];
        fclose(f);
        static const float path[][3] = {{0.75f, -1.02f, 0.87f}, {0.98f, -1.17f, 0.94f}, {1.20f, -1.32f, 0.91f}, {1.42f, -1.46f, 0.79f}};
        int before = 0, now = 0, fence = 0, found = 0;
        for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) {
            static uint8_t w[0x80]; Ledge l[2]; memset(w, 0, sizeof w); memset(l, 0, sizeof l); float *v = (float *)w;
            *(uint8_t **)w = dl + 0x65960; v[2] = path[i][0]; v[3] = path[i][1]; v[4] = path[i][2]; v[5] = atan2f(-0.77f, -0.64f); v[10] = path[i][2] - 1; v[6] = 2.6f; v[7] = -1.7f;
            FindGrab find = k ? *(FindGrab *)(void *)(dl + FIND_GRAB_ENTRY) : g_find_grab;
            int ok = find(w, l, 1, -0.1f, 1.35f) && l->found && l->room;
            if (k) now += ok; else before += ok;
        }
        printf("        he may grab the rim at %d of 4 places before and %d now\n", before, now);
        check(!before && now == 4, "he can grab the rim of a roof");
        /* a wall of 2 m that is 0.2 m thick, with nothing behind it */
        tris = 0; with_box = 1; float wall2[6] = {-5, -0.1f, 0, 5, 0.1f, 2}; memcpy(box, wall2, sizeof wall2); ground = 0;
        for (int i = 0; i < 4; i++) {
            static uint8_t w[0x80]; Ledge l[2]; memset(w, 0, sizeof w); memset(l, 0, sizeof l); float *v = (float *)w;
            *(uint8_t **)w = dl + 0x65960; v[3] = -0.9f + i * 0.15f; v[4] = 1.2f; v[7] = 2; v[10] = 0.2f;
            int ok = (*(FindGrab *)(void *)(dl + FIND_GRAB_ENTRY))(w, l, 1, -0.1f, 1.35f) && l->found; found += ok; fence += ok && l->room;
        }
        printf("        a thin wall: found at %d of 4 places, with room at %d\n", found, fence);
        check(found && !fence, "a thin wall with nothing behind it still has no room on top");
    }
    /* a climb from the bin: the log of the game had "climb needs 0.25 m clear past the edge, 0.10 m is" */
    if (argc > 4) {
        float *q = tri[0]; tris = 0; with_box = 0; ground = -1.82f;
        f = fopen(argv[4], "r");
        while (tris < 399 && fscanf(f, "%f%f%f%f%f%f%f%f%f", q, q + 1, q + 2, q + 3, q + 4, q + 5, q + 6, q + 7, q + 8) == 9) q = tri[++tris];
        fclose(f);
        float runs[3] = {0};
        /* a floor up to the wall, at the height of the bin */
        with_box = 1; float deck[6] = {-9, -9, -1.82f, 9, 9, 0}; memcpy(box, deck, sizeof deck);
        for (int k = 0; k < 3; k++) {
            /* The third time, every face is the other way around, as on a roof that is inside out. */
            if (k == 2) for (int i = 0; i < tris; i++) for (int j = 0; j < 3; j++) { float swap = tri[i][3 + j]; tri[i][3 + j] = tri[i][6 + j]; tri[i][6 + j] = swap; }
            static uint8_t w[0x80]; Ledge l[2]; memset(w, 0, sizeof w); memset(l, 0, sizeof l); float *v = (float *)w;
            *(uint8_t **)w = dl + 0x65960; v[2] = 0.31f; v[3] = -0.73f; v[4] = 1; v[5] = atan2f(-0.77f, -0.64f); v[10] = 0; w[0x2C] = 1;
            FindLedge find = k ? *(FindLedge *)(void *)(dl + FIND_LEDGE_ENTRY) : g_find_ledge;
            if (find(w, l) && l->found && l->room) runs[k] = l->top_runs;
        }
        printf("        room past the rim: %.2f m before, %.2f m now, %.2f m on a roof that is inside out\n", runs[0], runs[1], runs[2]);
        check(runs[2] >= 1, "a climb onto a roof that is inside out has enough room");
        check(runs[0] < 0.4f && runs[1] >= 1, "a climb onto a roof with a rim has enough room");
        tris = 0; with_box = 1; float narrow[6] = {-5, -0.1f, 0, 5, 0.1f, 2}; memcpy(box, narrow, sizeof narrow); ground = 0;
        static uint8_t w[0x80]; Ledge l[2]; memset(w, 0, sizeof w); memset(l, 0, sizeof l); float *v = (float *)w;
        *(uint8_t **)w = dl + 0x65960; v[3] = -1.2f; v[4] = 1; w[0x2C] = 1;
        int ok = (*(FindLedge *)(void *)(dl + FIND_LEDGE_ENTRY))(w, l) && l->found;
        printf("        a thin wall: found %d, room %d, top runs %.2f\n", ok, l->room, l->top_runs);
        check(ok && (!l->room || l->top_runs < 1), "a thin wall with nothing behind it is the same as before");
    }
    /* a gap: he stands on the bin, 1.8 m above the street, with the roof in front */
    if (argc > 4) {
        float *q = tri[0]; tris = 0; ground = -1.82f;
        f = fopen(argv[4], "r");
        while (tris < 399 && fscanf(f, "%f%f%f%f%f%f%f%f%f", q, q + 1, q + 2, q + 3, q + 4, q + 5, q + 6, q + 7, q + 8) == 9) q = tri[++tris];
        fclose(f);
        with_box = 1; float bin[6] = {-0.9f, -0.9f, -1.82f, 0.5f, 0.5f, 0}; memcpy(box, bin, sizeof bin);
        static const float from[][2] = {{0, 0}, {0.3f, -0.3f}, {-0.3f, 0.2f}, {0.4f, -0.6f}};
        int jumps = 0, caught = 0;
        for (int i = 0; i < 4; i++) {
            static uint8_t w[0x80]; Ledge l[2]; float *v = (float *)w;
            memset(w, 0, sizeof w); memset(l, 0, sizeof l); g_gap.speed = 0; g_look_ahead = 1.3f;
            *(uint8_t **)w = dl + 0x65960; v[2] = from[i][0]; v[3] = from[i][1]; v[4] = 1; v[5] = atan2f(-0.77f, -0.64f); w[0x2C] = 1;
            int climbs = (*(FindLedge *)(void *)(dl + FIND_LEDGE_ENTRY))(w, l) && l->found;
            jumps += !climbs && g_gap.speed > 0;
            /* fly: the speed of the add-on, and the gravity of the game */
            float x = v[2], y = v[3], z = 1, up = 0, away = 0;
            g_on_ground = 0; g_start_speed = 0;
            for (g_air_frames = 0; g_air_frames < 60; g_air_frames++) {
                Vec s; speed_hook(&s, 0, 0, up * PER_STEP);
                up = s.z / PER_STEP - 13 / 60.0f; x += s.x / PER_STEP / 60; y += s.y / PER_STEP / 60; z += s.z / PER_STEP / 60;
                v[2] = x; v[3] = y; v[4] = z; v[6] = s.x / PER_STEP; v[7] = s.y / PER_STEP; v[8] = up; v[10] = z - 1; memset(l, 0, sizeof l);
                if (g_air_frames > 8 && (*(FindGrab *)(void *)(dl + FIND_GRAB_ENTRY))(w, l, 1, -0.1f, 1.35f) && l->found && l->room) { caught++; away = l->distance; break; }
            }
            printf("        from %.1f %.1f: %s, %.1f m/s, he has the edge after %.2f s, %.2f m away, his body %.2f m below it\n", from[i][0], from[i][1], climbs ? "climbs" : "jumps",
                   g_gap.speed / PER_STEP, g_air_frames / 60.0f, away, l->edge.z - z);
        }
        check(jumps == 4, "with a gap in front of the wall he jumps");
        check(caught == 4, "and reaches the edge of the roof in the air");
        bin[3] = bin[4] = 9; bin[0] = bin[1] = -9; memcpy(box, bin, sizeof bin); int climbs = 0;
        for (int i = 0; i < 4; i++) {
            static uint8_t w[0x80]; Ledge l[2]; float *v = (float *)w; memset(w, 0, sizeof w); memset(l, 0, sizeof l); g_gap.speed = 0;
            *(uint8_t **)w = dl + 0x65960; v[2] = from[i][0]; v[3] = from[i][1]; v[4] = 1; v[5] = atan2f(-0.77f, -0.64f); w[0x2C] = 1;
            climbs += (*(FindLedge *)(void *)(dl + FIND_LEDGE_ENTRY))(w, l) && l->found && g_gap.speed == 0;
        }
        check(climbs == 4, "without a gap he climbs, as before");
        g_gap.speed = 0;
    }
    { /* The climbs onto the bins that were recorded in the game, in the frame of the bin: where each began and ended. */
      static const float climbs[][4] = {{0.18f, 1.00f, -0.09f, -0.02f}, {0.67f, 1.65f, 0.60f, -0.04f}, {0.76f, -1.36f, 0.41f, 0.10f}, {-0.35f, 1.52f, 0.01f, -0.02f}, {0.40f, -1.80f, 0.71f, 0.03f},
          {-0.14f, 1.44f, -0.45f, 0.12f}, {0.09f, 1.01f, 0.22f, -0.06f}, {-0.17f, -1.27f, -0.11f, 0.04f}, {0.10f, -2.12f, -0.04f, 0.05f}, {-0.56f, 1.03f, -0.39f, 0.02f}, {-1.34f, 0.18f, -0.18f, 0.47f},
          {-0.42f, 1.37f, -0.14f, -0.24f}, {-0.29f, 1.00f, -0.28f, 0.21f}, {0.45f, 1.03f, -1.79f, -0.31f}, {0.29f, -1.00f, -1.56f, 0.31f}};
      float lid[6] = {-1.0f, -0.66f, 0, 1.0f, 0.66f, 1.78f}; memcpy(box, lid, sizeof lid); with_box = 1; tris = 0; ground = 0;
      int good = 0, refused = 0, seen = 0;
      for (int i = 0; i < 15; i++) {
          static uint8_t w[0x80]; Ledge l[2]; float *v = (float *)w; const float *c = climbs[i]; memset(w, 0, sizeof w); memset(l, 0, sizeof l); g_gap.speed = 0; g_look_ahead = 1.3f;
          *(uint8_t **)w = dl + 0x65960; v[2] = c[0]; v[3] = c[1]; v[4] = 1; v[5] = atan2f(-(c[2] - c[0]), c[3] - c[1]); w[0x2C] = 1;
          int before = g_find_ledge(w, l) && l->found; seen += before; memset(l, 0, sizeof l);
          int now = (*(FindLedge *)(void *)(dl + FIND_LEDGE_ENTRY))(w, l) && l->found;
          if (i < 13) good += now; else refused += before && !now;
      }
      printf("        the mod found an edge in %d of 15 climbs. Now %d of the 13 good ones and %d of the 2 bad ones remain\n", seen, good, 2 - refused);
      check(good == 13 && refused == 2, "he climbs onto the bin, but not past its corner"); }
    { Vec v; g_on_ground = 0; g_start_speed = 4 * PER_STEP; speed_hook(&v, 0, 4 * PER_STEP, 6 * PER_STEP);
      check(fabsf(v.z - 4.0f * PER_STEP) < 1e-4f && v.y == 4 * PER_STEP, "a jump that was stuck does not throw him up");
      g_start_speed = 9 * PER_STEP; speed_hook(&v, 0, 9 * PER_STEP, 4.9f * PER_STEP); check(v.z == 4.9f * PER_STEP && v.y == 9 * PER_STEP, "a jump from a sprint keeps its height"); g_start_speed = 4 * PER_STEP;
      speed_hook(&v, 0, 4 * PER_STEP, -8 * PER_STEP); check(v.z == -8 * PER_STEP, "and a fall keeps its speed"); }
    { /* a car: the box is its bonnet and roof */
      float body[6] = {-1.0f, -2.2f, 0.3f, 1.0f, 2.2f, 1.4f}; memcpy(box, body, sizeof body); with_box = 1; tris = 0; ground = 0; int found[3], held[3];
      for (int i = 0; i < 3; i++) {
          static uint8_t w[0x80]; Ledge l[2]; float *v = (float *)w; memset(w, 0, sizeof w); memset(l, 0, sizeof l); static Matrix still = {{1, 0, 0}, 0, {0, 1, 0}, 0, {0, 0, 1}, 0, {0}, 0}; *(Matrix **)(g_entity + 0x14) = &still; g_entity[0x36] = i ? 2 : 4; *(float *)(g_entity + 0x44) = i == 2 ? 5 * PER_STEP : 0;
          *(uint8_t **)w = dl + 0x65960; v[2] = -1.8f; v[4] = 1; v[5] = atan2f(-1, 0); w[0x2C] = 1;
          found[i] = (*(FindLedge *)(void *)(dl + FIND_LEDGE_ENTRY))(w, l) && l->found;
          v[4] = 1.2f; v[10] = 0.2f; v[6] = 2; memset(l, 0, sizeof l); held[i] = (*(FindGrab *)(void *)(dl + FIND_GRAB_ENTRY))(w, l, 1, -0.1f, 1.35f) && l->found;
      }
      printf("        an object, a parked car, a car at 5 m/s: climbs %d %d %d, grabs %d %d %d\n", found[0], found[1], found[2], held[0], held[1], held[2]);
      check(found[0] && found[1] && held[1] && held[2], "he climbs and grabs cars, also when they move");
      check(found[2], "a moving car within reach can be climbed too");
      static uint8_t man[0x500]; int *state = (int *)(dl + JUMP_STATE); DWORD o; VirtualProtect(state, 4, PAGE_READWRITE, &o);
      static Matrix now = {{1, 0, 0}, 0, {0, 1, 0}, 0, {0, 0, 1}, 0, {10, 20, 1}, 0}; *(Matrix **)(g_entity + 0x14) = &now;
      g_car = g_entity; g_car_start = now; g_set_position = fake_position; g_set_heading = fake_heading; *state = 10; *(float *)(g_entity + 0x44) = 4 * PER_STEP;
      /* the car drives 3 m on and turns 90 degrees to the left: he hangs 1 m to its right */
      now = (Matrix){{0, 1, 0}, 0, {-1, 0, 0}, 0, {0, 0, 1}, 0, {13, 20, 1}, 0};
      position_hook(man, 11, 20, 1.5f); heading_hook(man, 0.5f); before_frame(man);
      check(fabsf(g_place.x - 13) < 1e-4f && fabsf(g_place.y - 21) < 1e-4f && fabsf(g_place.z - 1.5f) < 1e-4f && fabsf(g_turned - 0.5f - 1.5708f) < 1e-3f && *state == 10, "he moves and turns with the car that he holds");
      *(float *)(g_entity + 0x44) = 12 * PER_STEP; man[0x46C] = 1; before_frame(man);
      check(*state == 0 && *(float *)(man + 0x44) == 12 * PER_STEP && !(man[0x46C] & 1), "a car at 12 m/s throws him off with its speed");
      *state = 4; g_car = NULL; position_hook(man, 11, 20, 1.5f); check(g_place.x == 11 && g_place.y == 20, "without a car nothing changes"); *state = 0; g_entity[0x36] = 0; }
    /* falls: which clips are there to choose from */
    static Clip clips[] = {{.name = "x/fall_casual", .length = 13, .start = 10, .frames = 90}, {.name = "x/fall_extreme", .length = 14, .start = 100, .frames = 90},
        {.name = "stand@walk@down@casual@medium@var_a/jump_rf", .start = 1000, .frames = 91, .in_air = 35}, {.name = "stand@walk@down@casual@medium@var_a/jump_lf", .start = 2000, .frames = 91, .in_air = 35},
        {.name = "stand@run@down@casual@short@var_a/jump_lf", .start = 3000, .frames = 61, .in_air = 27}};
    for (int i = 2; i < 5; i++) clips[i].length = (uint32_t)strlen(clips[i].name);
    static uint32_t ids[2] = {0, 1};
    static ClipSet sets[2]; sets[0].kind = 2; sets[1].kind = 3; sets[1].clips = ids; sets[1].clips_end = ids + 2; g_sets = sets; g_clips = clips;
    static uint8_t database[0x60], locomotion[0x60]; *(void **)(database + 0x38) = clips; *(void **)(database + 0x3C) = clips + 5; *(void **)(database + 0x44) = sets; *(void **)(database + 0x48) = sets + 2;
    *(void **)(locomotion + 0x4C) = database; g_fall = fake_fall;
    PedState ped = {0}; ped.z = 2.8f; ped.has_ground = 1; g_start_speed = 1.5f * PER_STEP;
    fall_hook(NULL, locomotion, &ped); check(g_count == 2 && g_first == 2 && g_start == 1035 && g_frames == HOP_FRAMES, "walking off something of 1.8 m has the air part of the hop down");
    check(sets[1].clips == ids && sets[1].clips_end == ids + 2 && clips[2].start == 1000 && clips[2].frames == 91 && clips[3].start == 2000, "the clips are the same afterwards");
    ped.z = 1.9f; g_start_speed = 6 * PER_STEP; fall_hook(NULL, locomotion, &ped); check(g_count == 1 && g_first == 4 && g_start == 3027, "running off something of 0.9 m has the short hop of a run");
    ped.z = 9; fall_hook(NULL, locomotion, &ped); check(g_count == 2 && g_first == 0 && g_start == 10, "a fall of 8 m is a real fall");
    ped.z = 2.8f; ped.has_ground = 0; fall_hook(NULL, locomotion, &ped); check(g_first == 0, "a fall without ground below is a real fall");
    printf("%d failed\n", failed);
    return failed;
}
