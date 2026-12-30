#include "flower.h"
#include "flower_policy.h"
#include "flower_camera.h"
#include "flower_surface_shader.h"
#include "flower_default_policy.h"
#include "raylib.h"
#include "rlgl.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef FLOWER_HAVE_SUBPIXEL
#include "flower_diagram.h"
#include "flower_edge.h"
#endif

static Flower flower;
static FlowerHold hold;
static FlowerMesh display;
static FlowerPolicy policy;
static int display_density=1;
static bool show_rings=false;
static bool platform_active=true;
#ifdef FLOWER_HAVE_SUBPIXEL
static FlowerDiagram material_diagram;
static bool show_wireframe=false;
static int edge_sampling=0;
static FlowerEdge edge_renderer;
static void cycle_edge_sampling(void) {
    if (edge_sampling==0) edge_sampling=FLOWER_CURVE_3X3;
    else if (edge_sampling==FLOWER_CURVE_3X3) edge_sampling=FLOWER_CURVE_5X5;
    else edge_sampling=0;
    if (edge_sampling!=0 && material_diagram.model!=edge_sampling)
        flower_diagram_cycle_sampling(&material_diagram);
}
static void draw_wireframe(const FlowerMesh *surface, Camera3D camera) {
    /* Depth-tested display triangles, NOT additional material edges. */
    if (!show_wireframe || !surface) return;
    rlSetLineWidth(1.0f);
    rlBegin(RL_LINES);
    rlColor4ub(19,25,36,190);
    for (int i=0;i<surface->triangle_count;i++) {
        Vector3 v[3];
        for (int k=0;k<3;k++) {
            FlowerPoint p=surface->position[3*i+k];
            float dx=camera.position.x-p.x,dy=camera.position.y-p.y,
                  dz=camera.position.z-p.z;
            float length=sqrtf(dx*dx+dy*dy+dz*dz);
            float delta=length>1e-6f?0.004f/length:0;
            v[k]=(Vector3){p.x+dx*delta,p.y+dy*delta,p.z+dz*delta};
        }
        for (int k=0;k<3;k++) {
            Vector3 a=v[k],b=v[(k+1)%3];
            rlVertex3f(a.x,a.y,a.z);
            rlVertex3f(b.x,b.y,b.z);
        }
    }
    rlEnd();
    rlSetLineWidth(1.0f);
}
#endif
static void select_material(int node) {
#ifdef FLOWER_HAVE_SUBPIXEL
    material_diagram.selected_node=node;
#else
    (void)node;
#endif
}
/* One scene path both with and without the optional screen-space filter. */
static void draw_flower_scene(Camera3D camera,Mesh mesh,Material material) {
    BeginMode3D(camera); rlDisableBackfaceCulling();
    DrawMesh(mesh,material,(Matrix){.m0=1,.m5=1,.m10=1,.m15=1});
#ifdef FLOWER_HAVE_SUBPIXEL
    draw_wireframe(&display,camera);
    if (material_diagram.enabled && material_diagram.selected_node>=0 &&
        material_diagram.selected_node<flower.net.node_count) {
        FlowerPoint p=flower.skin.position[material_diagram.selected_node];
        DrawSphere((Vector3){p.x,p.y,p.z},0.035f,YELLOW);
    }
#endif
    rlEnableBackfaceCulling(); EndMode3D();
}
/* Four equally sized controls stay below the status/instruction row. */
static Rectangle top_button(int index) {
    float gap=8.0f,margin=10.0f;
    float width=((float)GetScreenWidth()-2*margin-3*gap)/4.0f;
    return (Rectangle){margin+index*(width+gap),72.0f,width,50.0f};
}
/* This control has its own touch role. The four chart controls keep
 * their coordinates, including on the narrower portrait screen. */
static Rectangle rings_button(void) {
    return (Rectangle){GetScreenWidth()-132.0f,8,122,52};
}
#if defined(PLATFORM_ANDROID)
#include <android_native_app_glue.h>
#include <android/native_window.h>
static FlowerQueue transitions;
/* Export present at the pinned raylib 5.5 commit; not assumed across versions. */
extern struct android_app *GetAndroidApp(void);
static void (*previous_command)(struct android_app *,int32_t);
static int32_t (*previous_input)(struct android_app *,AInputEvent *);
/* Test builds report material state only at input/lifecycle boundaries.
 * Hash the full Net and Skin, including relaxation state. No rendering data
 * or wall-clock time participates. No simulation mutations from inspection. */
#if defined(FLOWER_TRACE_HOLDS) && defined(FLOWER_HAVE_SUBPIXEL)
static void trace_material(const char *event,int pointer) {
    const unsigned char *bytes=(const unsigned char *)&flower;
    uint64_t state=UINT64_C(14695981039346656037);
    for (size_t i=0;i<sizeof flower;i++) state=(state^bytes[i])*UINT64_C(1099511628211);
    int node=material_diagram.selected_node;
    TraceLog(LOG_INFO,"Flower hold %s ptr=%d node=%d steps=%llu state=%016llx density=%d wire=%d edge=%d",
        event,pointer,node,(unsigned long long)flower.skin.steps,(unsigned long long)state,
        display_density,show_wireframe,edge_sampling);
    if (node<0 || node>=flower.net.node_count || flower.net.boundary[node] || !flower.skin.steps ||
        strcmp(event,"released")!=0) return;
    /* A one-ring snapshot lets the emulator check all six incident faces
     * independently, without reading the computed in-app metric. */
    int n=flower.net.slices, r=node/n, s=node%n;
    int prev=r*n+(s+n-1)%n, next=r*n+(s+1)%n;
    int ids[]={node,next,node+n,prev+n,prev,node-n,next-n};
    for (int i=0;i<7;i++) {
        int j=ids[i];
        FlowerPoint a=flower.skin.reference[j], b=flower.skin.position[j];
        TraceLog(LOG_INFO,"Flower local %d %d %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g",
            i,j,a.x,a.y,a.z,b.x,b.y,b.z,flower.skin.growth[j],flower.skin.radial_growth[j]);
    }
}
#else
#define trace_material(event,pointer) ((void)0)
#endif
static void on_command(struct android_app *app,int32_t command) {
    if (command==APP_CMD_LOST_FOCUS || command==APP_CMD_PAUSE || command==APP_CMD_STOP || command==APP_CMD_TERM_WINDOW) {
        trace_material("inactive",hold.owner);
        platform_active=false; flower_hold_cancel(&hold);
        flower_enqueue(&transitions,(FlowerEvent){.transition=FLOWER_CANCEL});
    }
    if (previous_command) previous_command(app,command);
    if (command==APP_CMD_GAINED_FOCUS) { platform_active=true; trace_material("active",hold.owner); }
}
static int32_t on_input(struct android_app *app,AInputEvent *event) {
    if (AInputEvent_getType(event)==AINPUT_EVENT_TYPE_MOTION) {
        int action=AMotionEvent_getAction(event), kind=action&AMOTION_EVENT_ACTION_MASK;
        if (kind==AMOTION_EVENT_ACTION_CANCEL || !platform_active || !app->window) {
            flower_enqueue(&transitions,(FlowerEvent){.transition=FLOWER_CANCEL});
        } else if (kind==AMOTION_EVENT_ACTION_UP || kind==AMOTION_EVENT_ACTION_POINTER_UP ||
                   kind==AMOTION_EVENT_ACTION_DOWN || kind==AMOTION_EVENT_ACTION_POINTER_DOWN) {
            size_t index=(action&AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
            int width=ANativeWindow_getWidth(app->window), height=ANativeWindow_getHeight(app->window);
            if (index>=AMotionEvent_getPointerCount(event) || width<1 || height<1)
                flower_enqueue(&transitions,(FlowerEvent){.transition=FLOWER_CANCEL});
            else {
                FlowerTransition edge=kind==AMOTION_EVENT_ACTION_DOWN?FLOWER_FIRST:
                    kind==AMOTION_EVENT_ACTION_POINTER_DOWN?FLOWER_JOIN:
                    kind==AMOTION_EVENT_ACTION_UP?FLOWER_LAST:FLOWER_LEAVE;
                flower_enqueue(&transitions,(FlowerEvent){edge,AMotionEvent_getPointerId(event,index),
                    AMotionEvent_getX(event,index)/width,AMotionEvent_getY(event,index)/height});
            }
        }
    }
    return previous_input? previous_input(app,event):0;
}
static void lifecycle_install(void) {
    struct android_app *app=GetAndroidApp();
    previous_command=app->onAppCmd; previous_input=app->onInputEvent;
    app->onAppCmd=on_command; app->onInputEvent=on_input;
}
#else
static void lifecycle_install(void) {}
#endif

static FlowerPoint point_from_vector(Vector3 p) { return (FlowerPoint){p.x,p.y,p.z}; }
static Vector3 vector_from_point(FlowerPoint p) { return (Vector3){p.x,p.y,p.z}; }
static FlowerCamera camera_state(Camera3D camera) {
    return (FlowerCamera){point_from_vector(camera.position),point_from_vector(camera.target),point_from_vector(camera.up)};
}
static void camera_store(Camera3D *camera,FlowerCamera state) {
    camera->position=vector_from_point(state.position); camera->target=vector_from_point(state.target); camera->up=vector_from_point(state.up);
}
static void camera_turn(Camera3D *camera,float yaw,float pitch,float roll) {
    FlowerCamera state=camera_state(*camera); flower_camera_turn(&state,yaw,pitch,roll); camera_store(camera,state);
}
static void camera_move(Camera3D *camera,float rightward,float forwardward,float upward) {
    FlowerCamera state=camera_state(*camera); flower_camera_move(&state,rightward,forwardward,upward); camera_store(camera,state);
}
static FlowerHit pick(Vector2 point,Camera3D camera) {
#ifdef FLOWER_HAVE_SUBPIXEL
    if (flower_construction_pane_contains(material_diagram.enabled,GetScreenWidth(),point.x,point.y))
        return (FlowerHit){0};
#endif
    Ray ray=GetScreenToWorldRay(point,camera);
    return flower_mesh_pick(&display,(FlowerPoint){ray.position.x,ray.position.y,ray.position.z},
                      (FlowerPoint){ray.direction.x,ray.direction.y,ray.direction.z});
}

/* The position and normal move with the skin. Only a change in density
 * changes the vertex-to-chart mapping, so UVs are uploaded once per mesh. */
static void mesh_refresh(Mesh *mesh,bool uploaded) {
    flower_mesh_free(&display);
    if (!flower_mesh_build(&flower,display_density,&display)) {
        TraceLog(LOG_FATAL,"Flower display allocation failed"); exit(1);
    }
    for (int index=0;index<display.vertex_count;index++) {
        FlowerPoint position=display.position[index], normal=display.normal[index];
        mesh->vertices[3*index]=position.x; mesh->vertices[3*index+1]=position.y; mesh->vertices[3*index+2]=position.z;
        mesh->normals[3*index]=normal.x; mesh->normals[3*index+1]=normal.y; mesh->normals[3*index+2]=normal.z;
        if (!uploaded) {
            mesh->texcoords[2*index]=display.material_radius[index];
            mesh->texcoords[2*index+1]=0.0f;
        }
    }
    if (uploaded) {
        UpdateMeshBuffer(*mesh,0,mesh->vertices,display.vertex_count*3*(int)sizeof(float),0);
        UpdateMeshBuffer(*mesh,2,mesh->normals,display.vertex_count*3*(int)sizeof(float),0);
    }
}
static Mesh mesh_create(void) {
    Mesh mesh={0}; mesh.triangleCount=flower.net.cell_count*2*display_density*display_density;
    mesh.vertexCount=mesh.triangleCount*3;
    mesh.vertices=MemAlloc(mesh.vertexCount*3*sizeof(float));
    mesh.normals=MemAlloc(mesh.vertexCount*3*sizeof(float));
    mesh.texcoords=MemAlloc(mesh.vertexCount*2*sizeof(float));
    if (!mesh.vertices || !mesh.normals || !mesh.texcoords) {
        TraceLog(LOG_FATAL,"Flower mesh allocation failed"); exit(1);
    }
    mesh_refresh(&mesh,false); UploadMesh(&mesh,true); return mesh;
}

#if defined(PLATFORM_ANDROID)
enum { UNUSED,GROW,LOOK,MOVE,LIFT,LOWER,ROLL_LEFT,ROLL_RIGHT,IGNORE,DENSITY,RINGS
#ifdef FLOWER_HAVE_SUBPIXEL
       ,DIAGRAM,SAMPLING,WIRE,PANE
#endif
};
typedef struct { int id,role; bool seen; Vector2 start,last; } Contact;
static Contact contacts[8];
static Rectangle pad(int role) {
    float width=(float)GetScreenWidth(),height=(float)GetScreenHeight();
    if (role==MOVE) return (Rectangle){0,height*0.82f,width*0.41f,height*0.16f};
    if (role==LOOK) return (Rectangle){width*0.59f,height*0.82f,width*0.41f,height*0.16f};
    return (Rectangle){width*0.42f,height*(0.82f+0.04f*(role-LIFT)),width*0.16f,height*0.038f};
}
static int role_at(Vector2 point) {
    if (CheckCollisionPointRec(point,rings_button())) return RINGS;
    if (CheckCollisionPointRec(point,top_button(2))) return DENSITY;
#ifdef FLOWER_HAVE_SUBPIXEL
    if (CheckCollisionPointRec(point,top_button(1))) return SAMPLING;
    if (CheckCollisionPointRec(point,top_button(0))) return DIAGRAM;
    if (CheckCollisionPointRec(point,top_button(3))) return WIRE;
    if (flower_construction_pane_contains(material_diagram.enabled,GetScreenWidth(),point.x,point.y))
        return PANE;
    if (edge_sampling && CheckCollisionPointRec(point,(Rectangle){11,141,162,184})) return IGNORE;
#endif
    for (int role=LOOK;role<=ROLL_RIGHT;role++) if (CheckCollisionPointRec(point,pad(role))) return role;
    return GROW;
}
static float clamp(float value) { return fmaxf(-1,fminf(1,value)); }
static bool touch_frame(Camera3D *camera,float camera_seconds,double growth_seconds,bool focused) {
    int count=GetTouchPointCount();
    if (!focused || count>8) {
        flower_hold_cancel(&hold); memset(contacts,0,sizeof(contacts));
        transitions.used=0; return false;
    }
    for (int index=0;index<8;index++) contacts[index].seen=false;
    /* Only a native DOWN acquires a role. A sampled position never does. */
    for (int index=0;index<transitions.used;index++) {
        FlowerEvent event=transitions.events[index];
        if (event.transition==FLOWER_LAST || (event.transition==FLOWER_LEAVE && event.id==hold.owner))
            trace_material("released",event.id);
        if (event.transition==FLOWER_CANCEL) trace_material("cancel",hold.owner);
        flower_transition(&hold,event);
        if (event.transition==FLOWER_FIRST || event.transition==FLOWER_LAST ||
            event.transition==FLOWER_CANCEL) memset(contacts,0,sizeof(contacts));
        if (event.transition==FLOWER_LEAVE) {
            for (int k=0;k<8;k++) if (contacts[k].id==event.id) contacts[k].role=UNUSED;
        }
        if (event.transition!=FLOWER_FIRST && event.transition!=FLOWER_JOIN) continue;
        int slot=0;
        while (slot<8 && contacts[slot].role) slot++;
        if (slot==8) { flower_hold_cancel(&hold); continue; }
        Vector2 point={event.x*GetScreenWidth(),event.y*GetScreenHeight()};
        contacts[slot]=(Contact){.id=event.id,.role=role_at(point),.start=point,.last=point};
        if (contacts[slot].role==RINGS) show_rings=!show_rings;
        if (contacts[slot].role==DENSITY) display_density=3-display_density;
#ifdef FLOWER_HAVE_SUBPIXEL
        if (contacts[slot].role==DIAGRAM) flower_diagram_toggle(&material_diagram);
        if (contacts[slot].role==SAMPLING) cycle_edge_sampling();
        if (contacts[slot].role==WIRE) show_wireframe=!show_wireframe;
        if (contacts[slot].role==PANE)
            flower_diagram_select(&material_diagram,&flower,GetScreenWidth(),point.x,point.y);
#endif
        if (contacts[slot].role==GROW) {
            FlowerHit start=pick(point,*camera);
            if (!flower_hold_begin(&hold,event.id,true,true,start)) contacts[slot].role=IGNORE;
            else { select_material(start.node); growth_seconds=0; trace_material("pressed",event.id); }
        }
    }
    transitions.used=0;
    for (int index=0;index<count;index++) {
        int id=GetTouchPointId(index), slot=-1;
        Vector2 point=GetTouchPosition(index);
        for (int candidate=0;candidate<8;candidate++) if (contacts[candidate].role && contacts[candidate].id==id) slot=candidate;
        if (slot<0) continue;
        Contact *contact=&contacts[slot]; contact->seen=true;
#ifdef FLOWER_HAVE_SUBPIXEL
        if (contact->role==PANE)
            flower_diagram_select(&material_diagram,&flower,GetScreenWidth(),point.x,point.y);
#endif
        if (contact->role==LOOK) camera_turn(camera,-(point.x-contact->last.x)*0.004f,-(point.y-contact->last.y)*0.004f,0);
        if (contact->role==MOVE) camera_move(camera,clamp((point.x-contact->start.x)/70)*camera_seconds,
                                            -clamp((point.y-contact->start.y)/70)*camera_seconds,0);
        if (contact->role==LIFT || contact->role==LOWER) camera_move(camera,0,0,(contact->role==LIFT?1:-1)*camera_seconds);
        if (contact->role==ROLL_LEFT || contact->role==ROLL_RIGHT) camera_turn(camera,0,0,(contact->role==ROLL_LEFT?1:-1)*camera_seconds);
        contact->last=point;
    }
    for (int index=0;index<8;index++) if (contacts[index].role && !contacts[index].seen) {
        flower_hold_release(&hold,contacts[index].id); contacts[index].role=UNUSED;
    }
    if (count==0) { flower_hold_all_released(&hold); return false; }
    bool changed=false;
    for (int index=0;index<8;index++) if (contacts[index].role==GROW && contacts[index].seen) {
        FlowerHit hit=role_at(contacts[index].last)==GROW?pick(contacts[index].last,*camera):(FlowerHit){0};
        if (hold.captured && hit.hit) select_material(hit.node);
        changed=flower_hold_frame_policy(&flower,&hold,contacts[index].id,true,true,hit,growth_seconds,&policy)||changed;
    }
    return changed;
}
static void draw_touch_controls(void) {
    const char *names[]={"","","LOOK","FLY","UP","DOWN","ROLL <","ROLL >"};
    for (int role=LOOK;role<=ROLL_RIGHT;role++) {
        Rectangle rectangle=pad(role);
        DrawRectangleRec(rectangle,(Color){29,32,40,230});
        DrawRectangleLinesEx(rectangle,1,(Color){100,103,112,255});
        int size=role>=LIFT?14:20;
        DrawText(names[role],(int)rectangle.x+8,(int)rectangle.y+8,size,LIGHTGRAY);
    }
}
#endif

int main(int argc,char **argv) {
    (void)argc; (void)argv;
    flower_init(&flower); flower_hold_init(&hold);
#ifdef FLOWER_HAVE_SUBPIXEL
    flower_diagram_init(&material_diagram);
#endif
    policy=flower_policy_default(); char policy_error[256];
    if (!flower_policy_lua(&policy,flower_default_policy,policy_error,sizeof(policy_error))) {
        fprintf(stderr,"Flower policy failed: %s\n",policy_error); return 1;
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(576,960,"Flower - hold a region to grow");
    SetTargetFPS(60); lifecycle_install();
    Camera3D camera={.position={0,2.8f,3.2f},.target={0,0,0},.up={0,1,0},.fovy=50,.projection=CAMERA_PERSPECTIVE};
    camera_turn(&camera,0,0,0);
    Mesh mesh=mesh_create(); Material material=LoadMaterialDefault();
    Shader surface_shader=LoadShaderFromMemory(flower_surface_vertex_shader,flower_surface_fragment_shader);
    int rings_uniform=-1;
    bool shader_ok=IsShaderValid(surface_shader);
    if (shader_ok) rings_uniform=GetShaderLocation(surface_shader,"u_rings");
    if (!shader_ok || rings_uniform<0 ||
        surface_shader.locs[SHADER_LOC_MATRIX_MVP]<0 ||
        surface_shader.locs[SHADER_LOC_MATRIX_NORMAL]<0 ||
        GetShaderLocationAttrib(surface_shader,"vertexNormal")<0 ||
        GetShaderLocationAttrib(surface_shader,"vertexTexCoord")<0) {
        TraceLog(LOG_ERROR,"Flower two-sided intrinsic surface shader unavailable");
        flower_mesh_free(&display); UnloadShader(surface_shader); UnloadMaterial(material); UnloadMesh(mesh); CloseWindow();
        return 2;
    }
    material.shader=surface_shader;
    int last_rings=-1;
    while (!WindowShouldClose()) {
        double seconds=GetFrameTime();
        bool focused=platform_active && IsWindowFocused();
        float camera_seconds=isfinite(seconds)?(float)fmax(0,fmin(seconds,0.05)):0;
        bool changed=false;
#if defined(PLATFORM_ANDROID)
        changed=touch_frame(&camera,camera_seconds,seconds,focused);
#else
        if (!focused) flower_hold_cancel(&hold);
        if (focused) {
            float speed=camera_seconds*(IsKeyDown(KEY_LEFT_SHIFT)?3:1);
            camera_move(&camera,(IsKeyDown(KEY_D)-IsKeyDown(KEY_A))*speed,
                        (IsKeyDown(KEY_W)-IsKeyDown(KEY_S))*speed,(IsKeyDown(KEY_E)-IsKeyDown(KEY_Q))*speed);
            camera_turn(&camera,0,0,(IsKeyDown(KEY_Z)-IsKeyDown(KEY_X))*camera_seconds);
            if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
                Vector2 delta=GetMouseDelta(); camera_turn(&camera,-delta.x*0.004f,-delta.y*0.004f,0);
            }
            camera_move(&camera,0,GetMouseWheelMove()*0.25f,0);
        }
        bool down=IsMouseButtonDown(MOUSE_BUTTON_LEFT), pressed=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        FlowerHit hit=pick(GetMousePosition(),camera);
        bool ring_control=CheckCollisionPointRec(GetMousePosition(),rings_button());
        if (ring_control) hit=(FlowerHit){0};
        if (focused && ((ring_control && pressed) || IsKeyPressed(KEY_R))) show_rings=!show_rings;
        bool density_control=CheckCollisionPointRec(GetMousePosition(),top_button(2));
#ifdef FLOWER_HAVE_SUBPIXEL
        bool diagram_control=CheckCollisionPointRec(GetMousePosition(),top_button(0));
        bool sampling_control=CheckCollisionPointRec(GetMousePosition(),top_button(1));
        bool wire_control=CheckCollisionPointRec(GetMousePosition(),top_button(3));
        bool pane_control=flower_construction_pane_contains(material_diagram.enabled,
                      GetScreenWidth(),GetMousePosition().x,GetMousePosition().y);
        if (density_control || diagram_control || sampling_control ||
            wire_control || pane_control || (edge_sampling && CheckCollisionPointRec(GetMousePosition(),(Rectangle){11,141,162,184}))) hit=(FlowerHit){0};
        if (pressed && focused && diagram_control) flower_diagram_toggle(&material_diagram);
        if (pressed && focused && sampling_control) cycle_edge_sampling();
        if (pressed && focused && wire_control) show_wireframe=!show_wireframe;
        if (down && focused && pane_control)
            flower_diagram_select(&material_diagram,&flower,GetScreenWidth(),
                                  GetMousePosition().x,GetMousePosition().y);
#else
        if (density_control) hit=(FlowerHit){0};
#endif
        if (pressed && focused && density_control) display_density=3-display_density;
        if (!down && focused) flower_hold_all_released(&hold);
        if (pressed) flower_hold_begin(&hold,-2,true,focused,hit);
        if (hold.captured && down && hit.hit) select_material(hit.node);
        changed=flower_hold_frame_policy(&flower,&hold,-2,down,focused,hit,pressed?0:seconds,&policy);
        if (IsKeyPressed(KEY_T)) display_density=3-display_density;
#ifdef FLOWER_HAVE_SUBPIXEL
        if (focused && IsKeyPressed(KEY_P)) flower_diagram_toggle(&material_diagram);
        if (focused && IsKeyPressed(KEY_O)) cycle_edge_sampling();
        if (focused && IsKeyPressed(KEY_G)) show_wireframe=!show_wireframe;
#endif
#endif
#ifdef FLOWER_HAVE_SUBPIXEL
        /* Zero allocations or samples when the optional diagram is disabled.
         * A chart failure disables only the chart, never the flower simulation. */
        if (!flower_diagram_update(&material_diagram,&flower)) {
            TraceLog(LOG_ERROR,"Optional material diagram unavailable");
            flower_diagram_free(&material_diagram);
        }
#endif
        if (display.density!=display_density) { UnloadMesh(mesh); mesh=mesh_create(); }
        else if (changed) mesh_refresh(&mesh,true);
        if (last_rings!=(int)show_rings) {
            float strength=show_rings?1.0f:0.0f;
            SetShaderValue(surface_shader,rings_uniform,&strength,SHADER_UNIFORM_FLOAT);
            last_rings=(int)show_rings;
        }
        bool filtering=false;
#ifdef FLOWER_HAVE_SUBPIXEL
        if (edge_sampling!=0)
            filtering=flower_edge_prepare(&edge_renderer,GetScreenWidth(),GetScreenHeight());
#endif
        BeginDrawing();
#ifdef FLOWER_HAVE_SUBPIXEL
        if (filtering) {
            BeginTextureMode(edge_renderer.target);
            ClearBackground((Color){14,16,22,255});
            draw_flower_scene(camera,mesh,material);
            EndTextureMode();
            ClearBackground((Color){14,16,22,255});
            flower_edge_draw(&edge_renderer,edge_sampling,GetScreenWidth(),GetScreenHeight());
        } else
#endif
        {
            ClearBackground((Color){14,16,22,255});
            draw_flower_scene(camera,mesh,material);
        }
#ifdef FLOWER_HAVE_SUBPIXEL
        flower_diagram_draw(&material_diagram,&flower);
#endif
        /* UI never overlaps itself, including on the narrower A1 viewport. */
        DrawRectangle(0,0,GetScreenWidth(),130,(Color){18,21,28,244});
        DrawText(changed?"GROWING":"PAUSED",12,10,24,LIGHTGRAY);
        DrawText(GetScreenWidth()<480?"Hold to grow":"Hold flower to grow. Release to freeze.",12,43,16,LIGHTGRAY);
        Rectangle rings=rings_button();
        DrawRectangleRec(rings,show_rings?(Color){43,53,65,245}:(Color){29,32,40,238});
        DrawRectangleLinesEx(rings,1,(Color){100,103,112,255});
        DrawText(show_rings?"RINGS ON":"RINGS OFF",(int)rings.x+10,25,18,LIGHTGRAY);
        for (int i=0;i<4;i++) {
            const char *label=NULL;
            bool active=false;
            if (i==2) label=display_density==1?"MESH 1x":"MESH 2x";
#ifdef FLOWER_HAVE_SUBPIXEL
            if (i==0) {
                label=!material_diagram.enabled?"NET OFF":
                   material_diagram.view==FLOWER_INSPECTION_GROWTH?"NET GROW":"NET STR";
                active=material_diagram.enabled;
            }
            if (i==1) {
                label=edge_renderer.failed?"EDGE ERR":edge_sampling==0?"EDGE OFF":
                      edge_sampling==FLOWER_CURVE_3X3?"EDGE 3x3":"EDGE 5x5";
                active=edge_sampling!=0;
            }
            if (i==3) {label=show_wireframe?"WIRE ON":"WIRE OFF";active=show_wireframe;}
#endif
            if (!label) continue;
            Rectangle rect=top_button(i);
            DrawRectangleRec(rect,active?(Color){43,53,65,245}:(Color){29,32,40,238});
            DrawRectangleLinesEx(rect,1,(Color){100,103,112,255});
            DrawText(label,(int)rect.x+7,(int)rect.y+16,18,LIGHTGRAY);
        }
#if defined(PLATFORM_ANDROID)
        draw_touch_controls();
#else
        DrawText("WASD: fly  Q/E: down/up  right drag: look  Z/X: roll  T: mesh",18,GetScreenHeight()-28,15,LIGHTGRAY);
#ifdef FLOWER_HAVE_SUBPIXEL
        DrawText("P: Net views  O: edge mode  G: display wires  R: rings",18,GetScreenHeight()-48,15,LIGHTGRAY);
#endif
#endif
        EndDrawing();
    }
#ifdef FLOWER_HAVE_SUBPIXEL
    flower_diagram_free(&material_diagram);
    flower_edge_free(&edge_renderer);
#endif
    flower_mesh_free(&display); UnloadMaterial(material); UnloadMesh(mesh); CloseWindow(); return 0;
}
