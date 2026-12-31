/* Minimal platform surface for test_android_touch.c. The app still owns
 * dispatch, camera motion, picking, growth, mesh rebuilding and draw calls. */
#include "flower_camera.h"
#include "flower_policy.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

typedef FlowerPoint Vector3;
typedef struct { float x,y; } Vector2;
typedef struct { float x,y,width,height; } Rectangle;
typedef struct { Vector3 position,target,up; float fovy; int projection; } Camera3D;
typedef struct { Vector3 position,direction; } Ray;
typedef struct {
    int triangleCount,vertexCount;
    float *vertices,*normals,*texcoords;
    unsigned char *colors;
} Mesh;
typedef int Material;
enum { CAMERA_PERSPECTIVE, AINPUT_EVENT_TYPE_MOTION,
       APP_CMD_LOST_FOCUS, APP_CMD_PAUSE, APP_CMD_STOP, APP_CMD_TERM_WINDOW, APP_CMD_GAINED_FOCUS };
enum { AMOTION_EVENT_ACTION_DOWN=0, AMOTION_EVENT_ACTION_UP=1, AMOTION_EVENT_ACTION_MOVE=2,
       AMOTION_EVENT_ACTION_CANCEL=3, AMOTION_EVENT_ACTION_POINTER_DOWN=5, AMOTION_EVENT_ACTION_POINTER_UP=6,
       AMOTION_EVENT_ACTION_MASK=255, AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT=8,
       AMOTION_EVENT_ACTION_POINTER_INDEX_MASK=0xff00 };

typedef struct { int action,count,id[2]; Vector2 position[2]; } AInputEvent;
struct android_app {
    void *window;
    void (*onAppCmd)(struct android_app *,int32_t);
    int32_t (*onInputEvent)(struct android_app *,AInputEvent *);
};
static struct android_app app;
struct android_app *GetAndroidApp(void) { return &app; }
static int width,height,forwarded,triangles;
static AInputEvent sample;
static Rectangle button;
static Vector2 project_point;
static Camera3D drawn_camera;

#define AInputEvent_getType(e) AINPUT_EVENT_TYPE_MOTION
#define AMotionEvent_getAction(e) ((e)->action)
#define AMotionEvent_getPointerCount(e) ((size_t)(e)->count)
#define AMotionEvent_getPointerId(e,i) ((e)->id[i])
#define AMotionEvent_getX(e,i) ((e)->position[i].x)
#define AMotionEvent_getY(e,i) ((e)->position[i].y)
static inline int ANativeWindow_getWidth(void *window) { (void)window; return width; }
static inline int ANativeWindow_getHeight(void *window) { (void)window; return height; }
#define GetTouchPointCount() sample.count
#define GetTouchPointId(i) sample.id[i]
#define GetTouchPosition(i) sample.position[i]
#define GetScreenWidth() 576
#define GetScreenHeight() 960

/* The pinned Android backend centers the canvas before exposing touch
 * samples and compacts the array on UP. Inputs here are display pixels. */
static int32_t forward_input(struct android_app *unused,AInputEvent *e) {
    (void)unused;
    forwarded++;
    sample=*e;
    float scale=fminf(width/576.0f,height/960.0f);
    for (int i=0;i<sample.count;i++) {
        sample.position[i].x=(e->position[i].x-width/2.0f)/scale+288;
        sample.position[i].y=(e->position[i].y-height/2.0f)/scale+480;
    }
    int kind=e->action&255;
    if (kind==AMOTION_EVENT_ACTION_CANCEL) sample.count=0;
    if (kind==AMOTION_EVENT_ACTION_UP || kind==AMOTION_EVENT_ACTION_POINTER_UP) {
        int i=e->action>>8;
        --sample.count;
        if (i<sample.count) { sample.position[i]=sample.position[i+1]; sample.id[i]=sample.id[i+1]; }
    }
    return 1;
}
static bool CheckCollisionPointRec(Vector2 p,Rectangle r) {
    return p.x>=r.x && p.x<r.x+r.width && p.y>=r.y && p.y<r.y+r.height;
}
/* Deliberately hold the camera ray fixed at the material boundary from
 * test_flower.c. Check the supplied screen point independently. */
static Ray GetScreenToWorldRay(Vector2 point,Camera3D camera) {
    project_point=point;
    if (point.x==288 && point.y==480) return (Ray){{1.13f,3,0},{0,-1,0}};
    return (Ray){camera.position,{-0x1.2406eap-4f,-0x1.6ccacep-1f,-0x1.65679ep-1f}};
}
static void UnloadMesh(Mesh mesh) {
    free(mesh.vertices); free(mesh.normals); free(mesh.texcoords); free(mesh.colors);
}
static bool WindowShouldClose(void);
static void EndDrawing(void);
#define MemAlloc malloc
#define DrawMesh(mesh,...) (triangles=(mesh).triangleCount)
#define DrawRectangle(x,y,w,h,...) (button=(Rectangle){x,y,w,h})
#define BeginMode3D(camera) (drawn_camera=(camera))
#define GetFrameTime() FLOWER_STEP
#define IsWindowFocused() true
#define LoadMaterialDefault() 1
#define UnloadMaterial(material) ((void)(material))
#define flower_policy_lua(...) true
#define SetConfigFlags(...) ((void)0)
#define InitWindow(w,h,...) CHECK((w)==576 && (h)==960)
#define SetTargetFPS(...) ((void)0)
#define UpdateMeshBuffer(...) ((void)0)
#define UploadMesh(...) ((void)0)
#define TraceLog(...) ((void)0)
#define DrawRectangleRec(...) ((void)0)
#define DrawRectangleLinesEx(...) ((void)0)
#define DrawText(name,x,y,size,...) do { (void)(name); (void)(x); (void)(y); (void)(size); } while (0)
#define BeginDrawing() ((void)0)
#define ClearBackground(...) ((void)0)
#define rlDisableBackfaceCulling() ((void)0)
#define rlEnableBackfaceCulling() ((void)0)
#define EndMode3D() ((void)0)
#define CloseWindow() ((void)0)
