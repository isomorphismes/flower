/* Host regression for Flower 8d9e15f. This probes the application's picker and
 * growth transition. It does not launch the UI or simulate Android input.
 * Exit 0 for matching valid results, 1 for mismatch, 2 for setup failure. */
#include "flower.h"
#include <stdio.h>
#include <string.h>

static Flower original, state[2];

static int compare_ray(const char *label, FlowerPoint direction, FlowerHold hold)
{
    const FlowerPoint origin = {0, 2.8f, 3.2f};
    int node[2];
    for (int i = 0; i < 2; ++i) {
        FlowerMesh display = {0};
        FlowerHold active = hold;
        state[i] = original;
        if (!flower_mesh_build(&state[i], i+1, &display)) return 2;
        FlowerHit hit = flower_mesh_pick(&display, origin, direction);
        node[i] = hit.hit ? (int)hit.node : -1;
        flower_hold_frame(&state[i], &active, 7, true, true, hit, FLOWER_STEP);
        printf("%s density=%d node=%d steps=%ju growth278=%.9g\n",
               label, i+1, node[i], (uintmax_t)state[i].skin.steps, state[i].skin.growth[278]);
        flower_mesh_free(&display);
    }
    return node[0] != 278 || node[1] != 278 || state[0].skin.steps != 2 ||
           !(state[0].skin.growth[278] > 0) || memcmp(&state[0], &state[1], sizeof state[0]) != 0;
}

int main(void)
{
    FlowerHold hold;
    const FlowerHit seed = {.hit=true, .node=512, .radial=.5f};
    flower_init(&original);
    flower_hold_init(&hold);
    if (!flower_hold_begin(&hold, 7, true, true, seed) ||
        !flower_hold_frame(&original, &hold, 7, true, true, seed, FLOWER_STEP)) return 2;

    /* Direct unit ray to face 427 at barycentric weights (0.2, 0.3, 0.5). */
    int direct = compare_ray("direct",
        (FlowerPoint){-0x1.24067cp-4f, -0x1.6ccac4p-1f, -0x1.6567a6p-1f}, hold);
    /* Captured output of raylib c1ab645c GetScreenToWorldRayEx for
     * (214.20694f,559.207214f) at 576x960, FOV 50, default Flower camera
     * after flower_camera_turn with zero angles, near 0.01 and far 1000.
     * This replays the resulting ray, not the projection calculation. */
    int projected = compare_ray("fractional-screen",
        (FlowerPoint){-0x1.2406eap-4f, -0x1.6ccacep-1f, -0x1.65679ep-1f}, hold);
    if (direct == 2 || projected == 2) return 2;
    return direct || projected;
}
