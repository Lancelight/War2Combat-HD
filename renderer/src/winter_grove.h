/* The winter catalog retains its normal terrain at placement zero. An
   extended fir adds a snow base, four views with four recoil poses each,
   then 24 powder poses. All three backends use the fog aware sprite pass. */
#include <math.h>
enum { FIR_FIRST=2, POWDER_FIRST=18, GROVE_POSES=42, POWDER_MS=2000, BUILDING_POSE_MS=124 };
typedef struct {
    unsigned contact;
    double struck;
    int active;
} FirImpact;
static struct {
    FirImpact map[MAP_SIDE_LIMIT][MAP_SIDE_LIMIT];
    int enabled, fir_slot, powder_slot, breeze_page;
    double clock, previous;
} grove;

static int grove_tile(int id){
    return id>=86 && id<=(leafy_forest()?125:120) && id!=110 && id<scene.tile_count &&
           scene.frame[scene.tile[id]].poses==GROVE_POSES;
}

static double grove_time(void){
    static double milliseconds;
    LARGE_INTEGER stamp;
    if(!milliseconds){
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        milliseconds=1000.0/frequency.QuadPart;
    }
    QueryPerformanceCounter(&stamp);
    return stamp.QuadPart*milliseconds;
}

static void grove_reset(void){
    memset(&grove,0,sizeof(grove));
    if(original_terrain() || !grove_tile(86))return;
    Frame *r=&scene.frame[scene.tile[86]];
    if(strcmp(r->name,leafy_forest()?"forest_86":"iceland_86"))return;
    grove.enabled=1;
    grove.previous=grove_time();
}

/* Iceland's ni_tree.bin applies a 3 by 3 transition on harvest. Only the
   north and south entries (columns 2 and 8) can remove a second tree.
   These are the rows whose transition becomes stump 110 in each column.
   A neighboring tree that merely changes its edge art stays still. */
static int grove_removed_with_target(int id,int dy){
    /* Forest adds five edge variants. The matched Iceland shapes share
       their removal predicates, including the extra north or south hit. */
    if(leafy_forest() && id>=86 && id<=125)id=forest_to_winter[id];
    if(dy==-1)return id==88 || id==90 || id==91 || id==105 || (id>=113 && id<=115);
    if(dy==1)return id==86 || id==94 || id==107 || id==108 || id==111 || id==117 || id==118;
    return dy==0;
}

/* A tall fir covers more than its root cell. Suppress impacts at partial
   fog edges so a hidden hit cannot move the exposed tip. */
static int grove_visible(const TerrainView *view,unsigned i){
    return !view->dim[i] && (i<view->cols || !view->dim[i-view->cols]);
}

static void grove_strike(const TerrainView *view,int col,int row){
    for(int dy=-1;dy<=1;dy++){
        int y=row+dy;
        if((unsigned)y>=view->rows)continue;
        unsigned i=y*view->cols+col;
        int id=art_tile(view->ids[i]);
        if(!grove_tile(id) || !grove_visible(view,i) || !grove_removed_with_target(id,dy))continue;
        FirImpact *hit=&grove.map[units.minimap.camera_y+y][units.minimap.camera_x+col];
        if(!hit->active || scene.generation-hit->contact>1){
            hit->struck=grove.clock;
            hit->active=1;
        }
        hit->contact=scene.generation;
    }
}

/* Insert ground sprites bordering a fir just before that fir row. Indices are
   one based, zero is an ordinary sprite and -1 terminates each row. */
static struct {
    short first[MAP_SIDE_LIMIT],last[MAP_SIDE_LIMIT],next[UNIT_DRAW_LIMIT];
} grove_order;

static void gameplay_draw_body(const UnitDraw *d,int winter);

static void grove_queue_ground(const TerrainView *view,int index,int building){
    const UnitDraw *d=&units.draws[index];
    int id=unit_frame[d->body][d->frame];
    if(id<0)return;
    const Frame *r=&scene.frame[id];
    int left=d->x-(d->flipped?(int)r->w-r->crop_x:r->crop_x)-176;
    int right=left+(int)r->w;
    unsigned row;
    if(building){
        /* Preserve the existing farm footprint and clipped building rule. */
        int bottom=d->y-r->crop_y+(int)r->h;
        if(bottom<=16)return;
        row=(bottom-16+16)/32;
    }else{
        /* Use the unit center for depth. The bounds of an axe or a cloak
           change with the pose. A 48 pixel fir overhangs its cell by up
           to 14 pixels including the variation in root position. */
        if(r->foreground || r->surface_ship || r->submerged || !r->w || !r->h)return;
        int y=d->center_y-16;
        if(y < -32)return;
        row=(unsigned)(y+32)/32;
        if(d->y-r->crop_y+(int)r->h<=16+(int)row*32+12-45)return;
        left-=14;
        right+=14;
    }
    if(row>=view->rows)return;
    if(right<=0 || left>=(int)view->cols*32)return;
    unsigned start=left<0?0:(unsigned)left/32;
    for(unsigned col=start;col<view->cols && col*32<(unsigned)right;col++){
        unsigned tile=row*view->cols+col;
        if(!grove_tile(art_tile(view->ids[tile])) ||
           (view->dim[tile]==16 && view->dark[tile]==16))continue;
        int tail=grove_order.last[row];
        if(tail)grove_order.next[tail-1]=index+1;
        else grove_order.first[row]=index+1;
        grove_order.last[row]=index+1;
        grove_order.next[index]=-1;
        return;
    }
}

/* The camera and worker centers are from the same published game snapshot.
   Never read game memory from the render thread. Held contact frames count
   once per tree, even when the renderer is faster than the simulation. */
static void grove_contacts(const TerrainView *view){
    static const int dx[]={0,1,1,1,0},dy[]={-1,-1,0,1,1};
    memset(grove_order.first,0,view->rows*sizeof(short));
    memset(grove_order.last,0,view->rows*sizeof(short));
    for(int i=0;i<units.count;i++){
        const UnitDraw *d=&units.draws[i];
        grove_order.next[i]=0;
        if(!d->subject || (unsigned)d->body>=BODY_TYPES || (unsigned)d->frame>=BODY_FRAMES)continue;
        int building=sprite_is_building(d->body);
        grove_queue_ground(view,i,building);
        /* A worker can be behind the tree it is striking. */
        if(building || d->frame<40 || d->frame>=50)continue;
        int frame=unit_frame[d->body][d->frame];
        if(frame<0 || !strstr(scene.frame[frame].name,"/peon.grp:"))continue;
        unsigned worker_x=(unsigned)(d->center_x-176)/32,worker_y=(unsigned)(d->center_y-16)/32;
        if(worker_x>=view->cols || worker_y>=view->rows || view->dim[worker_y*view->cols+worker_x])continue;
        int dir=d->frame%5;
        int x=d->center_x-176+32*dx[dir]*(d->flipped?-1:1);
        int y=d->center_y-16+32*dy[dir];
        if((unsigned)x>=32*view->cols || (unsigned)y>=32*view->rows)continue;
        unsigned i_tile=(y/32)*view->cols+x/32;
        if(!grove_tile(art_tile(view->ids[i_tile])) || view->dim[i_tile])continue;
        grove_strike(view,x/32,y/32);
    }
}

static int grove_prepare(const TerrainView *view){
    if(!grove.enabled || !view->visibility_valid ||
       units.minimap.camera_x>MAP_SIDE_LIMIT-view->cols ||
       units.minimap.camera_y>MAP_SIDE_LIMIT-view->rows)return 0;
    double now=grove_time();
    if(!scene.grayscale)grove.clock+=now-grove.previous;
    grove.previous=now;
    Frame *r=&scene.frame[scene.tile[86]];
    grove.fir_slot=page_slot(r->group,r->placements[FIR_FIRST].page);
    grove.powder_slot=page_slot(r->group,r->placements[GROVE_POSES-1].page);
    if(grove.fir_slot<0 || grove.powder_slot<0){
        grove.enabled=0;
        log_event("Winter animation unavailable, using original winter tiles");
        return 0;
    }
    grove_contacts(view);
    return 1;
}

static void grove_layer(Placement p,int slot,int x,int y){
    glUniform4f(direct_scene.rect,x-24,y-45,48,64);
    glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,0);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
}

static unsigned field_origin(unsigned col,unsigned row,int *x,int *y){
    unsigned mx=units.minimap.camera_x+col,my=units.minimap.camera_y+row;
    unsigned seed=hash(mx+my*MAP_SIDE_LIMIT);
    *x=176+32*col+14+(seed%5);
    *y=16+32*row+15+((seed>>4)%5);
    return seed;
}

/* Both Short catalogs put single crowns in the fir slots and small pairs
   on the breeze page. The map seed owns the silhouette, even after a chop. */
static int grove_pair(unsigned seed){return (seed&7)<2;}
static int grove_known_tree(unsigned x,unsigned y){
    const MinimapView *m=&units.minimap;
    if(x>=m->side || y>=m->side)return 0;
    unsigned cell=m->cells[y*m->side+x];
    return cell && !(cell&0x8000) && grove_tile(art_tile(cell));
}

/* Only allow a wide lateral stagger into another visible tree. Use map
   coordinates so scrolling never changes the layout at viewport edges. */
static unsigned grove_anchor(unsigned mx,unsigned my,int *x,int *y){
    unsigned seed=hash(mx+my*MAP_SIDE_LIMIT);
    unsigned z=seed*0x9e3779b9u;
    z=(z^(z>>16))*0x85ebca6bu;
    z^=z>>13;
    if(native_tree_height()){
        /* Heights include the two pixels below the anchor. The packer
           verifies the actual painted bounds of all eight silhouettes. */
        static const int heights[8]={32,29,30,27,26,27,25,27};
        static const int slack[8]={0,1,3,2,1,1,1,1};
        unsigned shape=((z>>8)&3)+4*grove_pair(z);
        int dx=(int)((z>>16)%15)-7;
        if(abs(dx)>slack[shape] && !grove_known_tree(mx+(dx<0?-1:1),my))
            dx=dx<0?-slack[shape]:slack[shape];
        *x=32*mx+16+dx;
        *y=32*my+30-(int)((z>>3)%(33-heights[shape]));
        return z&65535u;
    }
    *x=32*mx+10+(z%13);
    *y=32*my+12+((z>>16)%11);
    return z&65535u;
}

static unsigned grove_origin(unsigned col,unsigned row,int *x,int *y){
    unsigned mx=units.minimap.camera_x,my=units.minimap.camera_y;
    unsigned seed=grove_anchor(mx+col,my+row,x,y);
    *x+=176-(int)(32*mx);
    *y+=16-(int)(32*my);
    return seed;
}

/* Continuous wind in world coordinates, independent of camera, simulation
   ticks and render rate. Neighbouring firs see the gust at different times. */
static double grove_wind(unsigned mx,unsigned my,unsigned seed,double t){
    double phase=.21*mx+.08*my+.003*(seed&255);
    return 1.5+1.01*sin(1.16*t+phase)+.33*sin(2.08*t+phase)+.15*sin(3.14*t+seed);
}

/* The canopy and every attachment must use exactly the same phase,
   including the brief impact pulse while the trunk is still standing. */
static float grove_phase(unsigned mx,unsigned my,unsigned seed,int pose,DWORD age){
    float phase=(float)(1.0+grove_wind(mx,my,seed,grove.clock*.001));
    if(pose){
        double q=age/270.;
        phase+=(float)(1.25*sin(7*q)*(1-q));
        if(phase<1)phase=1;
        if(phase>3.99f)phase=3.99f;
    }
    return phase;
}

/* The same travelling wave as the dominant crown motion, delayed by height. */
static double summer_phase(unsigned mx,unsigned my,double lag){
    return 1.16*grove.clock*.001+.21*mx+.08*my-lag;
}

/* Cloth uses the Winter pose interval. Crops and the shipyard keep the
   slower field wave. Each building retains its local phase and smooth blend. */
static double summer_building_phase(unsigned mx,unsigned my,int cloth){
    if(!cloth)return summer_phase(mx,my,.42);
    return grove.clock*(6.283185307179586/(8*BUILDING_POSE_MS))+.21*mx+.08*my-.42;
}

/* Preserve the fraction through the last pose and the wrap back to zero.
   Split in double precision before passing the weight to the shader. */
static unsigned summer_pose(double phase,float *weight){
    double sample=phase*(8./6.283185307179586);
    double first=floor(sample);
    *weight=(float)(sample-first);
    return (unsigned)(int)first&7;
}

static void grove_draw(const TerrainView *view){
    glUniform1i(direct_scene.pass,4);
    for(unsigned row=0;row<view->rows;row++){
        for(int n=grove_order.first[row];n>0;n=grove_order.next[n-1])
            gameplay_draw_body(&units.draws[n-1],1);
        for(unsigned col=0;col<view->cols;col++){
            unsigned i=row*view->cols+col;
            unsigned mx=units.minimap.camera_x+col,my=units.minimap.camera_y+row;
            FirImpact *hit=&grove.map[my][mx];
            int id=art_tile(view->ids[i]);
            if(!grove_tile(id) || (view->dim[i]==16 && view->dark[i]==16)){
                hit->active=0;
                continue;
            }
            DWORD age=hit->active?grove.clock-hit->struck:POWDER_MS;
            if(age>=POWDER_MS || !grove_visible(view,i))hit->active=0;
            int x,y;
            unsigned seed=grove_origin(col,row,&x,&y);
            int pose=!hit->active || age>=270?0:age<90?1:age<175?2:3;
            Placement *p=scene.frame[scene.tile[id]].placements;
            int variant=(seed>>8)&3;
            int compact=native_tree_height();
            int pair=compact && grove_pair(seed) && grove.breeze_page;
            int crown_slot=pair?grove.breeze_page-1:grove.fir_slot;
            if(leafy_forest() && !compact){
                /* Mix flowering crowns sparingly. Keep a few evergreen pockets. */
                if(summer_art() && variant==2 && (seed&1))variant=0;
                if(scene.look==LOOK_SPRING && variant==1 && (seed&3))variant=0;
                if(scene.look==LOOK_AUTUMN && variant==2 && (seed&1))variant=0;
            }
            /* Explored trees keep the same wind phase through fog changes.
               The shader still dims and clips each pixel by visibility. */
            if(grove.breeze_page && (!pose || leafy_forest() || compact)){
                /* Use the same rounded phase for the atlas cell and the shader
                   so both cross pose boundaries on exactly the same frame. */
                float phase=grove_phase(mx,my,seed,pose,age);
                unsigned n=4*variant+(unsigned)phase-1;
                glUniform4f(direct_scene.rect,x-24,y-45,48,64);
                glUniform4f(direct_scene.atlas,48*(n%5),64*(n/5),compact?crown_slot+1:grove.breeze_page,-phase);
                glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
            }else grove_layer(p[FIR_FIRST+4*variant+pose],crown_slot,x,y);
            if(hit->active){
                Placement snow=p[POWDER_FIRST+age*24/POWDER_MS];
                int slot=snow.page==p[FIR_FIRST].page?grove.fir_slot:grove.powder_slot;
                grove_layer(snow,slot,x,y);
            }
        }
    }
}
