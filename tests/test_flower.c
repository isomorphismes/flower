#include "flower.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Explicit checks survive NDEBUG; an assertion-free build must not silently pass. */
#define CHECK(test) do { if (!(test)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#test); exit(1); } } while (0)
static Flower flower, saved, reference;
static FlowerHold hold;
static const FlowerHit hit={.hit=true,.radial=0.9f,.angle=0,.node=14*FLOWER_SLICES};
static void reset(void) { flower_init(&flower); flower_hold_init(&hold); }
static void press(int id) { CHECK(flower_hold_begin(&hold,id,true,true,hit)); }
static void frame(int id, bool down, double seconds) { flower_hold_frame(&flower,&hold,id,down,true,hit,seconds); }
static void frozen(void) { CHECK(memcmp(&flower,&saved,sizeof(flower))==0); }

static void oblique_material_pick(void) {
    FlowerPoint origin={0,2.8f,3.2f};
    FlowerPoint ray={-0x1.2406eap-4f,-0x1.6ccacep-1f,-0x1.65679ep-1f};
    reset();
    FlowerHit initial={.hit=true,.node=512,.radial=.5f};
    CHECK(flower_hold_begin(&hold,7,true,true,initial));
    CHECK(flower_hold_frame(&flower,&hold,7,true,true,initial,FLOWER_STEP));
    saved=flower;
    FlowerHit direct=flower_pick(&flower,origin,ray);
    CHECK(direct.hit && direct.node==278);
    for (int density=1;density<=2;density++) {
        FlowerMesh mesh={0};
        flower=saved;
        CHECK(flower_mesh_build(&flower,density,&mesh));
        FlowerHit selected=flower_mesh_pick(&mesh,origin,ray);
        CHECK(selected.hit && selected.node==direct.node);
        CHECK(flower_hold_frame(&flower,&hold,7,true,true,selected,FLOWER_STEP));
        CHECK(flower.skin.growth[278]>saved.skin.growth[278]);
        if (density==1) reference=flower;
        else CHECK(!memcmp(&flower,&reference,sizeof(flower)));
        flower_mesh_free(&mesh);
    }
    puts("PASS oblique pick and identical resulting growth at both densities");
}
static void native_edges(void) {
    FlowerQueue queue={0};
    reset(); press(7); frame(7,true,FLOWER_STEP*.75);
    flower_enqueue(&queue,(FlowerEvent){.transition=FLOWER_LAST,.id=7});
    flower_enqueue(&queue,(FlowerEvent){.transition=FLOWER_FIRST,.id=7});
    CHECK(queue.used==2);
    for (int i=0;i<queue.used;i++) flower_transition(&hold,queue.events[i]);
    press(7); frame(7,true,FLOWER_STEP*.5);
    CHECK(!flower.skin.steps);
    frame(7,true,FLOWER_STEP*.5); CHECK(flower.skin.steps==1);
    flower_transition(&hold,(FlowerEvent){.transition=FLOWER_JOIN,.id=9});
    flower_transition(&hold,(FlowerEvent){.transition=FLOWER_LEAVE,.id=7});
    saved=flower; frame(9,true,FLOWER_STEP); frozen();
    CHECK(!flower_hold_begin(&hold,9,true,true,hit));
    flower_enqueue(&queue,(FlowerEvent){.transition=FLOWER_CANCEL});
    CHECK(queue.used==1); flower_transition(&hold,queue.events[0]);
    CHECK(hold.blocked && !hold.captured);
    flower_transition(&hold,(FlowerEvent){.transition=FLOWER_FIRST,.id=8});
    press(8); frame(8,true,FLOWER_STEP);
    CHECK(flower.skin.steps==2);
    for (int i=0;i<32;i++) flower_enqueue(&queue,(FlowerEvent){.transition=FLOWER_JOIN,.id=9});
    CHECK(queue.used==1 && queue.events[0].transition==FLOWER_CANCEL);
    flower_transition(&hold,queue.events[0]); CHECK(!hold.captured && hold.blocked);
    puts("PASS rapid same-ID re-press, surviving contact, cancel and queue overflow");
}
int main(void) {
    oblique_material_pick();
    native_edges();
    reset(); saved=flower;
    for (int i=0;i<500;i++) frame(7,false,1.0/60);
    frozen(); puts("PASS starts paused");

    CHECK(!flower_hold_begin(&hold,7,false,true,hit));
    CHECK(!flower_hold_begin(&hold,7,true,false,hit));
    CHECK(!flower_hold_begin(&hold,7,true,true,(FlowerHit){0}));
    frame(7,true,1.0/60); frozen(); puts("PASS no fresh valid press means no growth");

    press(7); frame(7,true,1.0/60); CHECK(flower.skin.steps==2);
    CHECK(flower.skin.growth[14*FLOWER_SLICES]>0);
    CHECK(flower.skin.growth[14*FLOWER_SLICES+FLOWER_SLICES/2]==0);
    CHECK(memcmp(flower.skin.position,saved.skin.position,sizeof(flower.skin.position))!=0);
    CHECK(memcmp(flower.skin.position,saved.skin.position,FLOWER_SLICES*sizeof(FlowerPoint))==0);
    CHECK(memcmp(&flower.net,&saved.net,sizeof(flower.net))==0);
    puts("PASS held region gains preferred length; geometry changes, root and topology stay fixed");

    saved=flower; frame(7,false,1.0/60);
    for (int i=0;i<500;i++) frame(7,false,1.0/60);
    frozen(); puts("PASS release freezes entire material and geometry state bit-for-bit");

    CHECK(!flower_hold_begin(&hold,8,true,true,hit));
    frame(8,true,1.0/60); frozen();
    flower_hold_all_released(&hold); press(8); frame(8,true,1.0/60);
    CHECK(flower.skin.steps==saved.skin.steps+2); puts("PASS no pointer handoff; release and fresh press resume");

    saved=flower; frame(9,true,1.0/60); flower_hold_release(&hold,9); frozen();
    CHECK(hold.captured && hold.owner==8); puts("PASS unrelated finger cannot grow or release captured stroke");

    flower_hold_frame(&flower,&hold,8,true,true,(FlowerHit){0},1.0/60); frozen();
    frame(8,true,1.0/60); CHECK(flower.skin.steps==saved.skin.steps+2); puts("PASS off-surface time does not accumulate");

    saved=flower;
    flower_hold_frame(&flower,&hold,8,true,false,hit,1.0/60);
    frame(8,true,1.0/60); frozen();
    CHECK(!flower_hold_begin(&hold,8,true,true,hit));
    flower_hold_all_released(&hold); press(8); frame(8,true,1.0/60);
    CHECK(flower.skin.steps==saved.skin.steps+2); puts("PASS focus loss cancels and requires a fresh stroke");

    saved=flower; flower_hold_cancel(&hold); frame(8,true,1.0/60); frozen();
    puts("PASS explicit touch cancellation freezes state");

    reset(); press(1); frame(1,true,1.0/240); CHECK(flower.skin.steps==0);
    frame(1,false,1.0/60); saved=flower;
    for (int i=0;i<1000;i++) frame(1,false,1.0/60);
    frozen(); flower_hold_all_released(&hold); press(1); frame(1,true,1.0/240);
    CHECK(flower.skin.steps==0); frame(1,true,1.0/240); CHECK(flower.skin.steps==1);
    puts("PASS release discards fractional time; no paused-time catch-up");

    const double bad_times[]={NAN,INFINITY,-1,0.5,120};
    for (unsigned i=0;i<sizeof(bad_times)/sizeof(bad_times[0]);i++) {
        reset(); press(1); saved=flower; frame(1,true,bad_times[i]); frozen();
        frame(1,true,1.0/60); frozen(); CHECK(hold.blocked);
    }
    puts("PASS invalid or stalled frame cancels rather than growing a backlog");

    reset(); press(1); saved=flower;
    FlowerHit bad=hit; bad.radial=NAN;
    flower_hold_frame(&flower,&hold,1,true,true,bad,1.0/60); frozen();
    puts("PASS invalid surface coordinates cannot mutate the flower");

    reset(); press(1); for (int i=0;i<60;i++) frame(1,true,1.0/60); reference=flower;
    reset(); press(1); for (int i=0;i<120;i++) frame(1,true,1.0/120);
    CHECK(memcmp(&flower,&reference,sizeof(flower))==0);
    puts("PASS 60-Hz and 120-Hz holds execute identical fixed steps");

    reset(); FlowerHit picked=flower_pick(&flower,(FlowerPoint){1.2f,3,0},(FlowerPoint){0,-1,0});
    CHECK(picked.hit && picked.radial>0 && picked.radial<1);
    CHECK(flower_pick(&flower,(FlowerPoint){1.2f,-3,0},(FlowerPoint){0,1,0}).hit);
    CHECK(!flower_pick(&flower,(FlowerPoint){5,3,0},(FlowerPoint){0,-1,0}).hit);
    CHECK(!flower_pick(&flower,(FlowerPoint){0,3,0},(FlowerPoint){0,-1,0}).hit);
    puts("PASS actual triangle picking works on both sides and refuses empty space");

    FlowerPoint normals[FLOWER_VERTICES]; flower_normals(&flower,normals);
    for (int i=0;i<FLOWER_VERTICES;i++) {
        CHECK(isfinite(normals[i].x) && isfinite(normals[i].y) && isfinite(normals[i].z));
        CHECK(fabsf(normals[i].x*normals[i].x+normals[i].y*normals[i].y+normals[i].z*normals[i].z-1)<1e-4f);
    }
    puts("PASS finite unit normals");
    printf("PASS all core regressions; %d vertices, %d triangles, %d links\n",FLOWER_VERTICES,FLOWER_TRIANGLES,flower.skin.link_count);
    return 0;
}
