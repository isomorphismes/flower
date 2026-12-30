#include "flower.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* CMake also builds this test with NDEBUG. */
#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"surface cache check failed line %d: %s\n",__LINE__,#test); \
    exit(1); \
} } while (0)

static Flower flower, saved;
static FlowerMesh mesh[2];

static void inspect(int density) {
    FlowerMesh *m=&mesh[density-1];
    memcpy(&saved,&flower,sizeof saved);
    CHECK(flower_mesh_build(&flower,density,m));
    CHECK(!memcmp(&saved,&flower,sizeof saved));
    CHECK(m->surface_count==FLOWER_TRIANGLES);
    CHECK(m->triangle_count==m->surface_count*density*density);
    CHECK(m->material_radius && m->vertex_count==3*m->triangle_count);
    /* Verify corners AND all midpoint copies independently by material
     * node ID. In particular the periodic seam identifies slice 64 with 0. */
    static const int ends[12][2]={
        {0,0},{0,1},{0,2}, {0,1},{1,1},{1,2},
        {0,2},{1,2},{2,2}, {0,1},{1,2},{0,2}
    };
    int seam=0;
    for (int face=0;face<m->surface_count;face++) {
        const FlowerSurfaceTriangle *parent=&m->surface[face];
        for (int i=0;i<3*density*density;i++) {
            int index=face*3*density*density+i;
            CHECK(m->parent[index/3]==face);
            int a=parent->node[density==1?i:ends[i][0]];
            int b=parent->node[density==1?i:ends[i][1]];
            float radius=(float)(flower.net.ring[a]+flower.net.ring[b])/(2*flower.net.rings);
            CHECK(fabsf(m->material_radius[index]-radius)<1e-6f);
            FlowerPoint p=flower.skin.position[a],q=flower.skin.position[b],r=m->position[index];
            CHECK(fabsf(r.x-(p.x+q.x)*.5f)<1e-6f);
            CHECK(fabsf(r.y-(p.y+q.y)*.5f)<1e-6f);
            CHECK(fabsf(r.z-(p.z+q.z)*.5f)<1e-6f);
            if (abs(flower.net.slice[a]-flower.net.slice[b])==FLOWER_SLICES-1) seam++;
        }
    }
    if (density==2) CHECK(seam>0);
}

int main(void) {
    flower_init(&flower);
    inspect(1);
    inspect(2);
    FlowerMesh old[2]={mesh[0],mesh[1]};
    memset(mesh,0,sizeof mesh);
    FlowerHit hit={.hit=true,.node=8*FLOWER_SLICES,.radial=0.5f};
    FlowerHold hold;
    flower_hold_init(&hold);
    CHECK(flower_hold_begin(&hold,4,true,true,hit));
    for (int i=0;i<60;i++) CHECK(flower_hold_frame(&flower,&hold,4,true,true,hit,FLOWER_STEP));
    flower_hold_release(&hold,4);
    CHECK(flower.skin.growth[hit.node]>0);
    for (int i=0;i<2;i++) {
        inspect(i+1);
        size_t count=(size_t)old[i].vertex_count;
        CHECK(old[i].vertex_count==mesh[i].vertex_count);
        CHECK(!memcmp(old[i].material_radius,mesh[i].material_radius,count*sizeof(float)));
        CHECK(memcmp(old[i].normal,mesh[i].normal,count*sizeof(FlowerPoint))!=0);
        CHECK(memcmp(old[i].position,mesh[i].position,count*sizeof(FlowerPoint))!=0);
        flower_mesh_free(&old[i]);
        flower_mesh_free(&mesh[i]);
        CHECK(!mesh[i].material_radius);
    }
    puts("PASS material rings fixed across seam growth and both mesh densities");
    return 0;
}
