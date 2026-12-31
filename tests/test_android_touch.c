/* Run the real Android input callbacks and the application loop with a
 * scripted display. No Android device, GPU, or system event delivery here. */
#include "touch_platform.h"
#define FLOWER_TOUCH_REPLAY
#define PLATFORM_ANDROID
#define main flower_app
#include "../src/main.c"
#undef main

static int frame;
static Flower frozen;
static Camera3D still;
static Vector2 center,mesh,margin,fly,look;

static void send_event(int action,int count,Vector2 first,Vector2 second) {
    AInputEvent event={action,count,{7,19},{first,second}};
    if (count==1 && sample.count==1 && (action&255)==AMOTION_EVENT_ACTION_UP)
        event.id[0]=sample.id[0];
    int before=forwarded;
    CHECK(app.onInputEvent(&app,&event)==1);
    CHECK(forwarded==before+1);
}

static bool WindowShouldClose(void) {
    Vector2 none={0};
    switch (frame) {
    case 0: break; /* Observe the actual button before touching it. */
    case 1: send_event(AMOTION_EVENT_ACTION_DOWN,1,center,none); break;
    case 2: break; /* First step on node 512. */
    case 3:
        center.x-=74*width/576.0f;
        center.y+=79*width/576.0f;
        send_event(AMOTION_EVENT_ACTION_MOVE,1,center,none);
        break;
    case 4: send_event(AMOTION_EVENT_ACTION_POINTER_DOWN | (1<<8),2,center,mesh); break;
    case 5:
        send_event(AMOTION_EVENT_ACTION_POINTER_UP | (1<<8),2,center,mesh);
        if (height>960) send_event(AMOTION_EVENT_ACTION_POINTER_DOWN | (1<<8),2,center,margin);
        break;
    case 6:
        app.onAppCmd(&app,APP_CMD_LOST_FOCUS);
        app.onAppCmd(&app,APP_CMD_GAINED_FOCUS); /* No intervening frame. */
        break;
    case 7: break;
    case 8:
        if (height>960) send_event(AMOTION_EVENT_ACTION_POINTER_UP | (1<<8),2,center,margin);
        send_event(AMOTION_EVENT_ACTION_UP,1,center,none);
        send_event(AMOTION_EVENT_ACTION_DOWN,1,center,none);
        break;
    case 9: break;
    case 10:
        send_event(AMOTION_EVENT_ACTION_POINTER_DOWN | (1<<8),2,center,look);
        send_event(AMOTION_EVENT_ACTION_POINTER_UP,2,center,look);
        break;
    case 11:
        /* A complete tap between frames must survive sampling. */
        send_event(AMOTION_EVENT_ACTION_UP,1,look,none);
        send_event(AMOTION_EVENT_ACTION_DOWN,1,mesh,none);
        send_event(AMOTION_EVENT_ACTION_UP,1,mesh,none);
        break;
    case 12: send_event(AMOTION_EVENT_ACTION_DOWN,1,fly,none); break;
    case 13:
        send_event(AMOTION_EVENT_ACTION_UP,1,fly,none);
        send_event(AMOTION_EVENT_ACTION_DOWN,1,look,none);
        break;
    case 14:
        send_event(AMOTION_EVENT_ACTION_CANCEL,1,look,none);
        if (height>960) send_event(AMOTION_EVENT_ACTION_DOWN,1,margin,none);
        break;
    case 15:
        if (height>960) send_event(AMOTION_EVENT_ACTION_MOVE,1,center,none);
        break;
    case 16:
        if (height>960) send_event(AMOTION_EVENT_ACTION_UP,1,center,none);
        send_event(AMOTION_EVENT_ACTION_DOWN,1,look,none);
        break;
    case 17:
        look.y-=40;
        send_event(AMOTION_EVENT_ACTION_MOVE,1,look,none);
        break;
    default: return true;
    }
    return false;
}

static void EndDrawing(void) {
    CHECK(triangles==display.triangle_count);
    switch (frame) {
    case 0:
        CHECK(triangles==2048);
        CHECK(CheckCollisionPointRec(((Vector2){501,40}),button));
        still=drawn_camera;
        break;
    case 1: CHECK(hold.owner==7 && selected==512 && !flower.skin.steps); break;
    case 2: CHECK(flower.skin.steps==1 && selected==512); break;
    case 3:
        CHECK(display_density==1 && triangles==2048);
        CHECK(selected==278 && hold.owner==7 && flower.skin.steps==2);
        CHECK(flower.skin.growth[278]>0);
        CHECK(fabsf(project_point.x-214)<0.001f && fabsf(project_point.y-559)<0.001f);
        break;
    case 4: case 5:
        CHECK(display_density==2 && triangles==8192);
        CHECK(selected==278);
        CHECK(hold.owner==7 && flower.skin.steps==(uint64_t)(frame-1));
        frozen=flower;
        break;
    case 6: case 7:
        CHECK(!hold.captured && !memcmp(&flower,&frozen,sizeof flower));
        break;
    case 8: CHECK(hold.owner==7 && !memcmp(&flower,&frozen,sizeof flower)); break;
    case 9: CHECK(flower.skin.steps==frozen.skin.steps+1); frozen=flower; break;
    case 10: CHECK(!hold.captured && sample.count==1 && sample.id[0]==19); break;
    case 11: CHECK(display_density==1 && triangles==2048); break;
    case 12: CHECK(contacts[0].role==MOVE); break;
    case 13: CHECK(contacts[0].role==LOOK); break;
    case 14: case 15:
        CHECK(display_density==1 && !hold.captured);
        if (height>960) CHECK(contacts[0].role==IGNORE);
        break;
    }
    if (frame>=10) CHECK(!memcmp(&flower,&frozen,sizeof flower));
    CHECK(fabsf(drawn_camera.position.x-still.position.x)<1e-5f);
    CHECK(fabsf(drawn_camera.position.y-still.position.y)<1e-5f);
    CHECK(fabsf(drawn_camera.position.z-still.position.z)<1e-5f);
    float tilt=fabsf(drawn_camera.target.y-still.target.y);
    CHECK(frame==17 ? tilt>0.01f : tilt<1e-5f);
    ++frame;
}
int main(void) {
    /* Absolute display pixels. The 720x1600 canvas starts at y=200. */
    const struct { int w,h; Vector2 mesh,margin,fly,look; } cases[]={
        {576,960,{501,40},{0,0},{120,840},{456,840}},
        {576,1152,{501,136},{501,48},{120,936},{456,936}},
        {720,1600,{626,250},{626,67},{150,1250},{570,1250}}
    };
    for (size_t i=0;i<sizeof cases/sizeof cases[0];i++) {
        width=cases[i].w; height=cases[i].h;
        mesh=cases[i].mesh; margin=cases[i].margin; fly=cases[i].fly; look=cases[i].look;
        center=(Vector2){width/2.0f,height/2.0f};
        frame=0; sample=(AInputEvent){0}; app=(struct android_app){&app,NULL,forward_input};
        CHECK(flower_app(0,NULL)==0 && frame==18);
        printf("PASS %dx%d hold, MESH 2048 -> 8192, focus, re-press, release and camera\n",width,height);
    }
    return 0;
}
