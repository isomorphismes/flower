/* Render the actual Android material shader on a host GLES2 pbuffer.
 * The camera is orthographic so each probe has an independent material ray.
 * No Android lifecycle, raylib upload, or hardware acceptance is implied. */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "flower.h"
#define PLATFORM_ANDROID 1
#include "flower_surface_shader.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"GLES test failed at %d: %s\n",__LINE__,#c); exit(1); } } while (0)
enum { W=1024, H=768 };
typedef unsigned char Pixel[4];
typedef struct { Pixel pixels[H][W]; } Frame;
static Flower plant, saved;
static Frame plain[2], rings[2], displaced, initial;
static const float pixels_per_unit=215.0f;
static const char *directory;

/* Lossless GL readback. Only reverse the row order for PNG's top-left origin. */
static void number(FILE *out,unsigned long n) {
    for (int shift=24;shift>=0;shift-=8) CHECK(fputc((int)((n>>shift)&255),out)!=EOF);
}
static void chunk(FILE *out,const char *name,const unsigned char *bytes,unsigned length) {
    number(out,length);
    CHECK(fwrite(name,1,4,out)==4);
    unsigned long crc=crc32(0,(const Bytef *)name,4);
    if (length) {
        CHECK(fwrite(bytes,1,length,out)==length);
        crc=crc32(crc,bytes,length);
    }
    number(out,crc);
}
static void export_frame(const Frame *frame,const char *phase,int side,int density,const char *mode) {
    if (!directory) return;
    char path[1024];
    int length=snprintf(path,sizeof(path),"%s/Flower-%s-%s-%dx-%s.png",directory,phase,
                        side>0?"front":"back",density,mode);
    CHECK(length>0 && length<(int)sizeof(path));
    FILE *out=fopen(path,"wb"); CHECK(out);
    CHECK(fwrite("\211PNG\r\n\032\n",1,8,out)==8);
    const unsigned char header[]={0,0,W>>8,W&255,0,0,H>>8,H&255,8,6,0,0,0};
    chunk(out,"IHDR",header,sizeof(header));
    static unsigned char raw[H][1+4*W];
    for (int y=0;y<H;y++) memcpy(raw[y]+1,frame->pixels[H-1-y],4*W);
    unsigned long size=compressBound(sizeof(raw));
    unsigned char *data=malloc(size); CHECK(data);
    CHECK(compress2(data,&size,(const unsigned char *)raw,sizeof(raw),6)==Z_OK);
    chunk(out,"IDAT",data,(unsigned)size);
    free(data);
    chunk(out,"IEND",NULL,0);
    CHECK(fclose(out)==0);
}

static GLuint compile(GLenum kind,const char *text) {
    GLuint shader=glCreateShader(kind);
    glShaderSource(shader,1,&text,NULL);
    glCompileShader(shader);
    GLint ok=0; glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if (!ok) {
        char log[2048]; glGetShaderInfoLog(shader,sizeof(log),NULL,log);
        fprintf(stderr,"%s\n",log);
    }
    CHECK(ok); return shader;
}
static GLuint program;
static void link_surface(void) {
    GLuint vert=compile(GL_VERTEX_SHADER,flower_surface_vertex_shader);
    GLuint frag=compile(GL_FRAGMENT_SHADER,flower_surface_fragment_shader);
    program=glCreateProgram();
    glAttachShader(program,vert); glAttachShader(program,frag);
    glLinkProgram(program);
    GLint ok=0; glGetProgramiv(program,GL_LINK_STATUS,&ok); CHECK(ok);
    glDeleteShader(vert); glDeleteShader(frag); glUseProgram(program);
}
static GLint uniform(const char *name) {
    GLint id=glGetUniformLocation(program,name); CHECK(id>=0); return id;
}
static void attribute(const char *name,int n,int stride,const void *data) {
    GLint id=glGetAttribLocation(program,name); CHECK(id>=0);
    glEnableVertexAttribArray((GLuint)id);
    glVertexAttribPointer((GLuint)id,n,GL_FLOAT,GL_FALSE,stride,data);
}
static void render(const FlowerMesh *mesh,int side,int bands,float offset,Frame *out) {
    /* Unit camera direction (0, ±0.8, 0.6). Model and normal matrices are identity. */
    float sx=2*pixels_per_unit/W, sy=2*pixels_per_unit/H;
    float projection[]={sx,0,0,0, 0,.6f*sy,-.8f*side/3,0, 0,-.8f*side*sy,-.6f/3,0, 0,0,0,1};
    float identity[]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    glUniformMatrix4fv(uniform("mvp"),1,GL_FALSE,projection);
    glUniformMatrix4fv(uniform("matNormal"),1,GL_FALSE,identity);
    glUniform1f(uniform("u_rings"),(float)bands);
    attribute("vertexPosition",3,sizeof(FlowerPoint),mesh->position);
    attribute("vertexNormal",3,sizeof(FlowerPoint),mesh->normal);
    static float coordinates[12*FLOWER_TRIANGLES][2];
    CHECK(mesh->vertex_count<=12*FLOWER_TRIANGLES);
    for (int i=0;i<mesh->vertex_count;i++) coordinates[i][0]=mesh->material_radius[i]+offset;
    attribute("vertexTexCoord",2,0,coordinates);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLES,0,mesh->vertex_count);
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,out->pixels);
    CHECK(glGetError()==GL_NO_ERROR);
}
static int difference(const Frame *a,const Frame *b,int x,int y) {
    int d=0;
    for (int i=0;i<3;i++) {
        int delta=abs((int)a->pixels[y][x][i]-b->pixels[y][x][i]);
        if (delta>d) d=delta;
    }
    return d;
}

/* Use the canonical Net picker, which sees neither shader UVs nor display
 * triangles. Check both sides of the wrapped seam. A shift of half a band
 * period must fail using exactly the same rays as the unaltered drawing. */
static void check_seam(int side) {
    int on[2]={0}, off[2]={0}, missed[2]={0}, rejected=0;
    for (int y=H/2-80;y<H/2+125;y+=2) for (int x=W/2+50;x<W/2+458;x+=2) {
        float u=(x+.5f-W/2)/pixels_per_unit,v=(y+.5f-H/2)/pixels_per_unit;
        FlowerPoint ray={0,-.8f*side,-.6f};
        FlowerPoint eye={u,.6f*v-ray.y*3,-.8f*side*v-ray.z*3};
        FlowerHit hit=flower_pick(&plant,eye,ray);
        if (!hit.hit || hit.radial<.1f || hit.radial>.9f) continue;
        int half=hit.angle>3.14159f;
        if (hit.angle>.20f && hit.angle<6.0831853f) continue;
        /* The dark bands are centered on rings 4, 8 and 12. Avoid
         * threshold pixels in the smooth transition of a mediump shader. */
        float distance=fabsf(remainderf(hit.radial,.25f));
        if (distance>.0025f && distance<.016f) continue;
        int expected=distance<=.0025f;
        if (expected) on[half]++; else off[half]++;
        for (int i=0;i<2;i++)
            missed[i]+=expected!=(difference(&plain[i],&rings[i],x,y)>5);
        rejected+=expected!=(difference(&plain[1],&displaced,x,y)>5);
    }
    printf("seam band %d/%d clear %d/%d wrong %d/%d shifted %d\n",
           on[0],on[1],off[0],off[1],missed[0],missed[1],rejected);
    CHECK(on[0]>20 && on[1]>20 && off[0]>500 && off[1]>500);
    CHECK(missed[0]+missed[1]<(on[0]+on[1])/10);
    CHECK(rejected>=on[0]+on[1]-2);
}
static void verify_view(const char *phase,int side) {
    for (int density=1;density<=2;density++) {
        FlowerMesh mesh={0}; CHECK(flower_mesh_build(&plant,density,&mesh));
        Frame *base=&plain[density-1], *marked=&rings[density-1];
        render(&mesh,side,0,0,base); render(&mesh,side,1,0,marked);
        export_frame(base,phase,side,density,"plain");
        export_frame(marked,phase,side,density,"rings");
        if (density==2) render(&mesh,side,1,.125f,&displaced);
        flower_mesh_free(&mesh);
    }
    int surface=0, changed=0, color_delta=0, band_delta=0, deformed=0;
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        surface+=plain[0].pixels[y][x][0]>25;
        int a=difference(&plain[0],&rings[0],x,y)>5;
        int b=difference(&plain[1],&rings[1],x,y)>5;
        changed+=a;
        band_delta+=a!=b;
        color_delta+=difference(&rings[0],&rings[1],x,y)>3;
        deformed+=difference(&initial,&plain[0],x,y)>8;
    }
    printf("%s %s surface=%d bands=%d disagreement=%d color_delta=%d\n",
           phase,side>0?"front":"back",surface,changed,band_delta,color_delta);
    CHECK(surface>200000 && changed>surface/50 && changed<surface/10);
    CHECK(band_delta<changed/100+1 && color_delta<surface/100);
    /* A shallowly sloping patch across the hole from the grown tip.
     * The back normal must flip away from the upper directional light. */
    const unsigned char *p=plain[0].pixels[H/2][W/2-160];
    if (side>0) CHECK(p[0]>110 && p[0]>p[2]);
    else CHECK(p[0]>32 && p[0]<55 && p[2]>p[0]);
    check_seam(side);
    if (side>0) {
        if (!plant.skin.steps) initial=plain[0];
        else { printf("changed by growth=%d\n",deformed); CHECK(deformed>1000); }
    }
    CHECK(!memcmp(&plant,&saved,sizeof(plant)));
}

int main(int argc,char **argv) {
    CHECK(argc<=2); if (argc==2) directory=argv[1];
    EGLDisplay display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(display!=EGL_NO_DISPLAY && eglInitialize(display,NULL,NULL));
    CHECK(eglBindAPI(EGL_OPENGL_ES_API));
    EGLint options[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
                      EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
    EGLint count=0; EGLConfig config;
    CHECK(eglChooseConfig(display,options,&config,1,&count) && count==1);
    EGLint bounds[]={EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE};
    EGLSurface surface=eglCreatePbufferSurface(display,config,bounds);
    EGLint version[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLContext context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);
    CHECK(context!=EGL_NO_CONTEXT && surface!=EGL_NO_SURFACE && eglMakeCurrent(display,surface,surface,context));
    printf("%s / %s\n",glGetString(GL_VERSION),glGetString(GL_RENDERER));
    link_surface();
    glViewport(0,0,W,H); glDisable(GL_CULL_FACE); glEnable(GL_DEPTH_TEST);
    glClearColor(14.f/255,16.f/255,22.f/255,1.f);
    flower_init(&plant); memcpy(&saved,&plant,sizeof(saved));
    verify_view("initial",1); verify_view("initial",-1);
    FlowerHold hold;
    flower_hold_init(&hold);
    FlowerHit hit={.hit=true,.node=13*FLOWER_SLICES,.radial=13.f/FLOWER_RINGS};
    CHECK(flower_hold_begin(&hold,7,true,true,hit));
    for (int i=0;i<420;i++) CHECK(flower_hold_frame(&plant,&hold,7,true,true,hit,FLOWER_STEP));
    flower_hold_release(&hold,7); memcpy(&saved,&plant,sizeof(saved));
    CHECK(!flower_hold_frame(&plant,&hold,7,true,true,hit,FLOWER_STEP));
    CHECK(plant.skin.steps==420 && plant.skin.growth[hit.node]>.5f);
    verify_view("grown",1); verify_view("grown",-1);
    glDeleteProgram(program);
    CHECK(eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT));
    CHECK(eglDestroyContext(display,context) && eglDestroySurface(display,surface) && eglTerminate(display));
    return 0;
}
