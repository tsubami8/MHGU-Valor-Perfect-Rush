#pragma once
/* World-space history of the active sword tip or shield rim. Reproject every point with
 * the current view, including when the player moves the camera mid-swing. */
enum { WAKE_MAX=16 };
typedef struct {float h[3],axis[3],frame;} BladePoint;
typedef struct {ImVec2 root,tip; float fade,scale; bool visible;} BladeStrip;
static struct {
    BladePoint path[WAKE_MAX];
    BladeStrip screen[WAKE_MAX];
    unsigned swing,n;
    float last, landing;
    bool landed, drawn;
} wake;

enum { EDGE, SHIELD, POINT, INVERTED };
typedef struct {
    RushStage stage;
    unsigned start,stop,life,kind,width;
} WakeWindow;
static const WakeWindow windows[]={
    {RUSH_INACTIVE,0,0,0,0,0},
    {RUSH_ENTRY_SLASH,46,55,13,EDGE,10},
    {RUSH_FIRST,3,14,9,SHIELD,12},
    {RUSH_FIRST,18,27,11,EDGE,10},
    {RUSH_FIRST,42,51,13,EDGE,12},
    {RUSH_SECOND,7,18,12,SHIELD,14},
    {RUSH_THRUST,21,30,11,POINT,8},
    {RUSH_SCALING_SLASH,33,45,12,EDGE,11},
    {RUSH_JUMPING_SLASH,10,23,13,EDGE,12},
    {RUSH_FALLING_BASH,34,255,11,SHIELD,15},
    {RUSH_PLUNGING_THRUST,23,255,11,INVERTED,9},
    {RUSH_LATCH_AND_EJECT,22,34,11,EDGE,12},
};

static unsigned blade_window(RushStage stage,float f) {
    for(unsigned i=1;i<sizeof windows/sizeof *windows;i++){
        const WakeWindow *w=&windows[i];
        if(stage==w->stage && f>=w->start && f<w->stop+w->life)return i;
    }
    return 0;
}

static void sample_blade(const float *view,const float *proj) {
    float f=rush.stage<=RUSH_THRUST ? read_float(actor+PL_MOTION_FRAME) : ground.frame;
    // Preserve the last few world points across the native landing frame reset.
    bool ground_tail=ground.landed && (rush.stage==RUSH_FALLING_BASH || rush.stage==RUSH_PLUNGING_THRUST);
    if(ground_tail){
        if(!wake.landed) wake.landing=wake.last;
        f+=wake.landing;
    }
    wake.landed=ground_tail;
    unsigned id=!recovering && (!ground.landed || ground_tail) ? blade_window(rush.stage,f) : 0;
    if (wake.swing!=id || f<wake.last){wake.n=0;wake.drawn=false;}
    wake.swing=id;
    wake.last=f;
    if(!id)return;
    const WakeWindow *w=&windows[id];
    float life=w->life;
    bool shield=w->kind==SHIELD;
    bool track=ground_tail ? (shield && ground.frame<=4) : f<=w->stop;
    if(track && (!wake.n || f-wake.path[wake.n-1].frame>=.65f)) {
        const float *m=bone_matrix(actor,shield?11:8);
        if(!m){wake.n=0;return;}
        if(wake.n==WAKE_MAX){
            for(unsigned i=1;i<WAKE_MAX;i++) wake.path[i-1]=wake.path[i];
            wake.n--;
        }
        BladePoint *p=&wake.path[wake.n++];
        p->frame=f;
        for(unsigned j=0;j<3;j++){p->h[j]=m[12+j];p->axis[j]=m[8+j];}
        if(shield){
            const float *hand=bone_matrix(actor,12);
            if(hand)for(unsigned j=0;j<3;j++)p->axis[j]=(hand[12+j]-p->h[j])/25.f;
        }else if(w->kind==INVERTED){
            // Same wrist-space rotation as plunge_grip, applied to local +Z.
            const float *q=grip_118[0];
            float x=2*(q[0]*q[2]+q[3]*q[1]),y=2*(q[1]*q[2]-q[3]*q[0]),z=1-2*(q[0]*q[0]+q[1]*q[1]);
            for(unsigned j=0;j<3;j++)p->axis[j]=x*m[j]+y*m[4+j]+z*m[8+j];
        }
    }
    if(wake.n && f-wake.path[wake.n-1].frame>=life)wake.n=0;
    for(unsigned i=0;i<wake.n;i++) {
        BladePoint *p=&wake.path[i];
        BladeStrip *s=&wake.screen[i];
        float fade=1-(f-p->frame)/life;
        s->visible=false;
        if(!(fade>0 && fade<=1))continue;
        s->fade=fade;
        for(unsigned end=0;end<2;end++) {
            float dist=shield ? (end?32.f:6.f) : (end?108.f:50.f);
            float x=p->h[0]+dist*p->axis[0], y=p->h[1]+dist*p->axis[1], z=p->h[2]+dist*p->axis[2];
            float depth=-(x*view[2]+y*view[6]+z*view[10]+view[14]);
            if(!(depth>35))break;
            ImVec2 *v=end?&s->tip:&s->root;
            v->x=(x*view[0]+y*view[4]+z*view[8]+view[12])*proj[0]/depth;
            v->y=(x*view[1]+y*view[5]+z*view[9]+view[13])*proj[5]/depth;
            if(!(v->x>-1.2f&&v->x<1.2f&&v->y>-1.2f&&v->y<1.2f))break;
            if(end){s->visible=true;s->scale=proj[5]/depth;}
        }
    }
}


static float wake_sqrt(float v) {
    float out;
    __asm__("vsqrt.f32 %0, %1":"=t"(out):"t"(v));
    return out;
}
static ImVec2 wake_edge(ImVec2 p, ImVec2 n,float r) {
    return (ImVec2){p.x+n.x*r,p.y+n.y*r};
}
static void draw_blade(void) {
    if(!actor || wake.n<2 || !wake.swing) return;
    const ImGuiViewport *v=igGetMainViewport();
    if(!v || v->size.y<200)return;
    void *list=igGetForegroundDrawList_Nil();
    if(!list)return;
    static const struct {float a,b;unsigned rgb,alpha;} bands[]={
        {-1.28f,1.28f,0x2012ef,32},{-.88f,.88f,0x1717ff,62},
        {-.57f,.57f,0x262fff,94},{-.32f,.32f,0x4592ff,160},
        {-.095f,.095f,0xe5ffff,255},{.67f,.72f,0x71caff,176}
    };
    unsigned first=0,n=wake.n;
    while(first<n && !wake.screen[first].visible) first++;
    if(first+1>=n || !wake.screen[n-1].visible)return;
    const WakeWindow *w=&windows[wake.swing];
    bool pierce=w->kind==POINT || w->kind==INVERTED;
    ImVec2 pt[WAKE_MAX];
    float len[WAKE_MAX]={0};
    unsigned count=0;
    for(unsigned j=first;j<n;j++){
        const BladeStrip *s=&wake.screen[j];
        if(!s->visible){count=0;continue;}
        ImVec2 p={v->pos.x+(1+s->tip.x)*.5f*v->size.x,v->pos.y+(1-s->tip.y)*.5f*v->size.y};
        if(count){
            float dx=p.x-pt[count-1].x,dy=p.y-pt[count-1].y;
            float d=wake_sqrt(dx*dx+dy*dy);
            if(d<.003f*v->size.y)continue;
            if(!(d<.54f*v->size.y)){count=0;len[0]=0;}
            if(count>1) {
                float ux=pt[count-1].x-pt[count-2].x,uy=pt[count-1].y-pt[count-2].y;
                if(dx*ux+dy*uy < -.40f*d*(len[count-1]-len[count-2])){
                    pt[0]=pt[count-1];count=1;
                }
            }
            len[count]=count?len[count-1]+d:0;
        }
        pt[count++]=p;
    }
    // Foreshortened stabs can project almost all samples to the same pixel.
    // Use the last projected blade itself and a small glint at its actual tip.
    if(pierce && count && len[count-1]<.095f*v->size.y){
        const BladeStrip *s=&wake.screen[n-1];
        ImVec2 tip={v->pos.x+(1+s->tip.x)*.5f*v->size.x,v->pos.y+(1-s->tip.y)*.5f*v->size.y};
        ImVec2 root={v->pos.x+(1+s->root.x)*.5f*v->size.x,v->pos.y+(1-s->root.y)*.5f*v->size.y};
        float dx=tip.x-root.x,dy=tip.y-root.y,d=wake_sqrt(dx*dx+dy*dy);
        float glow=(1-len[count-1]/(.095f*v->size.y))*s->fade;
        float r=v->size.y*.016f*glow;
        ImDrawList_AddCircleFilled(list,tip,r*1.45f,((unsigned)(80*glow)<<24)|0x193aff,16);
        ImDrawList_AddCircleFilled(list,tip,r*.66f,((unsigned)(195*glow)<<24)|0x409fff,12);
        ImDrawList_AddCircleFilled(list,tip,r*.29f,((unsigned)(255*glow)<<24)|0xe5ffff,10);
        ImDrawList_AddQuadFilled(list,(ImVec2){tip.x-2*r,tip.y+r*.4f},
            (ImVec2){tip.x,tip.y-r*.17f},(ImVec2){tip.x+2*r,tip.y-r*.4f},
            (ImVec2){tip.x,tip.y+r*.17f},((unsigned)(235*glow)<<24)|0xbbffff);
        if(d>len[count-1]){
            pt[0]=root;pt[1]=tip;len[1]=d;count=2;
        }
    }
    if(count<2 || len[count-1]<.012f*v->size.y)return;
    if(count==2){
        pt[2]=pt[1];len[2]=len[1];
        pt[1]=(ImVec2){(pt[0].x+pt[2].x)*.5f,(pt[0].y+pt[2].y)*.5f};
        len[1]*=.5f;count=3;
    }
    if(!wake.drawn){forge_log(1,"[valor-rush] blade trail %u frame %u",wake.swing,(unsigned)wake.last);wake.drawn=true;}
    float inv=1/len[count-1];
    float life=wake.screen[n-1].fade;
    float width=v->size.y*wake.screen[n-1].scale*w->width;
    if(width>v->size.y*.065f)width=v->size.y*.065f;
    if(width>len[count-1]*.10f)width=len[count-1]*.10f;
    ImVec2 last=pt[0],normal={0,0};
    /* Quadratic spans meet at their midpoints for a continuous tangent. */
    for(unsigned i=1;i+1<count;i++){
        float l=i==1?0:.5f,r=i+2==count?1:.5f;
        ImVec2 a=pt[i-1],b=pt[i],c=pt[i+1];
        float start=len[i-1]*(1-l)+len[i]*l,end=len[i]*(1-r)+len[i+1]*r;
        a=(ImVec2){a.x*(1-l)+b.x*l,a.y*(1-l)+b.y*l};
        c=(ImVec2){b.x*(1-r)+c.x*r,b.y*(1-r)+c.y*r};
        unsigned parts=(unsigned)((end-start)*inv*22)+2;
        for(unsigned j=1;j<=parts;j++){
            float t=(float)j/parts,u=1-t;
            float f=(u*u*start+2*t*u*len[i]+t*t*end)*inv;
            float amp=pierce ? 6.75f*f*f*(1-f) : 4*f*(1-f);
            ImVec2 p={u*u*a.x+2*u*t*b.x+t*t*c.x,u*u*a.y+2*u*t*b.y+t*t*c.y};
            float dx=u*(b.x-a.x)+t*(c.x-b.x),dy=u*(b.y-a.y)+t*(c.y-b.y);
            float m=width*amp*life/wake_sqrt(1+dx*dx+dy*dy);
            ImVec2 next={-dy*m,dx*m};
            for(unsigned k=0;k<sizeof(bands)/sizeof(*bands);k++) {
                unsigned alpha=(unsigned)(bands[k].alpha*life*(.35f+.65f*amp));
                float lo=bands[k].a,hi=bands[k].b;
                ImDrawList_AddQuadFilled(list,wake_edge(last,normal,lo),wake_edge(last,normal,hi),
                   wake_edge(p,next,hi),wake_edge(p,next,lo),(alpha<<24)|bands[k].rgb);
            }
            last=p;normal=next;
        }
    }
}

