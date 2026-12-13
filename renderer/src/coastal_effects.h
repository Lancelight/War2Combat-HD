/* Transient graphics are scoped to the current view. Positions are kept in
   map space so camera movement cannot leave a reflection or wreck behind. */
enum { EFFECT_LIMIT=12 };
typedef struct {
    unsigned identity, seen;
    int frame,left,top,flags,hp;
    DWORD sank;
} ShipEffect;
static ShipEffect fleet[EFFECT_LIMIT];
static GLfloat ship_boxes[EFFECT_LIMIT][4],ship_atlas[EFFECT_LIMIT][4],ship_phase[EFFECT_LIMIT];
static GLint box_loc,atlas_loc,phase_loc,ship_count_loc;
static int ship_count;
static void collect_ship(unsigned key,int frame,int x,int y,int flags,int hp){
    ShipEffect *available=NULL;
    for(int i=0;i<EFFECT_LIMIT;i++){
        ShipEffect *s=&fleet[i];
        if(s->identity==key){available=s;break;}
        if(!available && !s->identity)available=s;
    }
    if(!available || available->sank)return;
    *available=(ShipEffect){key,scene.generation,frame,x+units.camera_x,y+units.camera_y,flags,hp,0};
}
static void collect_coastal_effects(void){
    DWORD now=GetTickCount();
    static int previous_era=-1,previous_look=-1;
    if(previous_era!=scene.era || previous_look!=scene.look){
        memset(fleet,0,sizeof(fleet));
        previous_era=scene.era;previous_look=scene.look;
    }
    ship_count=0;
    /* The two winter catalogs share era 1. Drop pending wrecks as well
       as reflections on a live switch, even when the era stays the same. */
    if(box_loc<0 || !units.valid || scene.era<0 || original_terrain()){
        memset(fleet,0,sizeof(fleet));
        return;
    }
    for(int i=0;i<units.count;i++){
        const UnitDraw *d=&units.draws[i];
        if((unsigned)d->body>=DRAW_TYPES || (unsigned)d->frame>=BODY_FRAMES)continue;
        int id=unit_frame[d->body][d->frame];
        if(id<0 || id>=scene.count || !d->subject)continue;
        Frame *r=&scene.frame[id];
        if(r->surface_ship){
            int x=d->x-(d->flipped?(int)r->w-r->crop_x:r->crop_x);
            collect_ship((unsigned)(uintptr_t)d->subject,id,x,d->y-r->crop_y,d->team+8*d->flipped,d->hp);
        }
    }
    for(int i=0;i<EFFECT_LIMIT;i++){
        ShipEffect *s=&fleet[i];
        if(!s->identity)continue;
        Frame *r=&scene.frame[s->frame];
        int x=s->left-units.camera_x,y=s->top-units.camera_y;
        if(!s->sank && s->seen!=scene.generation){
            /* A ship can also leave view or enter fog. Require a visible
               destruction effect at its last location or a zero HP draw. */
            int burst=0;
            for(int j=0;j<blast_count;j++)
                if(abs(x+(int)r->w/2-blast_xy[j][0])<22 && abs(y+(int)r->h/2-blast_xy[j][1])<22)burst=1;
            if(!s->hp || burst)s->sank=now;
            else {s->identity=0;continue;}
        }
        float age=s->sank?(now-s->sank)/3200.f:0;
        if(age>=1){s->identity=0;continue;}
        Placement p=r->placements[0];int slot=page_slot(r->group,p.page);
        if(slot<0)continue;
        int n=ship_count++;
        GLfloat *b=ship_boxes[n],*a=ship_atlas[n];
        b[0]=x;b[1]=y;b[2]=r->w;b[3]=r->h;
        a[0]=p.x;a[1]=p.y;a[2]=slot+1;a[3]=s->flags;
        ship_phase[n]=s->sank?max(.001f,age):0;
    }
}
