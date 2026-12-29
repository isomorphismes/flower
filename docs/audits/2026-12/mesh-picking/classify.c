/* Host regression for Flower 8d9e15f. Replay the existing five marked points
 * on every seventh face. Compare density 1 with 2 first vertically, then from
 * the default eye. This is an edge-heavy test, not a sample of phone taps.
 * Exit 0 for agreement, 1 for a discrepancy, 2 for setup failure. */
#include "flower.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static Flower flower;
static const float weights[5][3] = {
    {1,0,0}, {0,1,0}, {0.5f,0.5f,0}, {0,0.5f,0.5f}, {0.2f,0.3f,0.5f}
};

static int compare(const FlowerMesh *low, const FlowerMesh *high, bool from_camera)
{
    unsigned first_only=0, second_only=0, different_nodes=0, rays=0;
    for (int i=0; i<low->surface_count; i+=7) {
        const FlowerSurfaceTriangle *t = &low->surface[i];
        for (int test=0; test<5; ++test) {
            FlowerPoint point={0};
            for (int k=0; k<3; ++k) {
                point.x += weights[test][k]*t->position[k].x;
                point.y += weights[test][k]*t->position[k].y;
                point.z += weights[test][k]*t->position[k].z;
            }
            FlowerPoint origin={point.x,3,point.z}, direction={0,-1,0};
            if (from_camera) {
                origin=(FlowerPoint){0,2.8f,3.2f};
                direction=(FlowerPoint){point.x, point.y-origin.y, point.z-origin.z};
                float norm=sqrtf(direction.x*direction.x+direction.y*direction.y+
                                 direction.z*direction.z);
                direction.x/=norm;
                direction.y/=norm;
                direction.z/=norm;
            }
            FlowerHit a=flower_mesh_pick(low,origin,direction);
            FlowerHit b=flower_mesh_pick(high,origin,direction);
            ++rays;
            if (a.hit && !b.hit) ++first_only;
            if (!a.hit && b.hit) ++second_only;
            if (a.hit && b.hit && a.node!=b.node) ++different_nodes;
            if (from_camera && ((i==427 && test==4) || (i==28 && test==3))) {
                printf("face=%d test=%d 1x=%d 2x=%d\n",i,test,
                       a.hit ? (int)a.node : -1, b.hit ? (int)b.node : -1);
            }
        }
    }
    printf("steps=%ju view=%s rays=%u 1x_only=%u 2x_only=%u different_ids=%u total=%u\n",
           (uintmax_t)flower.skin.steps, from_camera?"camera":"vertical", rays,
           first_only, second_only, different_nodes, first_only+second_only+different_nodes);
    if (rays!=1465) exit(2);
    return first_only || second_only || different_nodes;
}

int main(void)
{
    FlowerHold hold;
    const FlowerHit seed={.hit=true,.node=512,.radial=.5f};
    flower_init(&flower);
    flower_hold_init(&hold);
    if (!flower_hold_begin(&hold,7,true,true,seed)) return 2;
    int failed=0;
    for (int step=1; step<=360; ++step) {
        if (!flower_hold_frame(&flower,&hold,7,true,true,seed,FLOWER_STEP)) return 2;
        if (step!=1 && step!=360) continue;
        FlowerMesh low={0}, high={0};
        if (!flower_mesh_build(&flower,1,&low) || !flower_mesh_build(&flower,2,&high)) return 2;
        failed |= compare(&low,&high,false);
        failed |= compare(&low,&high,true);
        flower_mesh_free(&low);
        flower_mesh_free(&high);
    }
    return failed;
}
