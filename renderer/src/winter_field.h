/* Optional winter terrain placements. The normal snow remains at pose
   zero. Four page origins form one continuous field, followed by the
   decoration and weather pages. All layers use the shared HD scene. */
#include <math.h>
enum { FIELD_TILE=333, FIELD_DETAIL=4, FIELD_AIR=5, FIELD_PAGES=6 };
typedef struct {
    int slot[FIELD_PAGES], unavailable, effects_page, bank_page;
    const Frame *wildlife;
    const Placement *understory;
} Snowfield;

static int field_prepare(Snowfield *field){
    grove.breeze_page=field->effects_page=field->bank_page=0;
    field->wildlife=NULL;
    field->understory=NULL;
    if(field->unavailable || scene.tile_count<=FIELD_TILE)return 0;
    const Frame *r=&scene.frame[scene.tile[FIELD_TILE]];
    int actions=leafy_forest() && summer_art() && r->poses==15;
    if((!actions && r->poses!=FIELD_PAGES+1 && r->poses!=FIELD_PAGES+3 && r->poses!=FIELD_PAGES+4) || strcmp(r->name,leafy_forest()?"forest_333":"iceland_333"))return 0;
    for(int i=0;i<FIELD_PAGES;i++){
        int slot=page_slot(r->group,r->placements[i+1].page);
        if(slot<0){
            field->unavailable=1;
            log_event("Snowfield page unavailable, retaining paired winter terrain");
            return 0;
        }
        field->slot[i]=slot;
    }
    if(r->poses>=FIELD_PAGES+3){
        field->effects_page=1+page_slot(r->group,r->placements[7].page);
        const Placement *breeze=&r->placements[8];
        grove.breeze_page=1+page_slot(r->group,breeze->page);
        /* Older catalogs only name the wind page and have a zero origin.
           Short catalogs can also point to a 4 by 2 block of young trees. */
        if(native_tree_height() && grove.breeze_page && breeze->x==128 && breeze->y==192)
            field->understory=breeze;
    }
    /* Extra views are requested only for visible animals. */
    if(actions)field->wildlife=r;
    if(r->poses>=FIELD_PAGES+4)
        field->bank_page=1+page_slot(r->group,r->placements[9].page);
    return 1;
}

static int field_bank(const Snowfield *field,int id){
    if(leafy_forest())return field->bank_page && id>=254 && id<=283;
    return field->bank_page && id>=243 && id<=274;
}

static unsigned field_pose(int id,const Frame *r){
    if(grove_tile(id))return 1;
    if(((id>=183 && id<=214) || (id>=306 && id<=314)) && r->poses==8)
        return (unsigned)(grove.clock/135)%8;
    return 0;
}

static int field_ground(int id){
    if(leafy_forest())return (id>=222 && id<=253) || (id>=340 && id<=355) || id==110 || grove_tile(id);
    return (id>=215 && id<=242) || (id>=333 && id<=362) || id==110 || grove_tile(id);
}

/* Land references use eight columns per page. Keep a fixed phase in map
   space across scrolling and changes between tree, stump and snow. */
static unsigned field_cell(const Snowfield *field,const TerrainView *view,unsigned i){
    unsigned x=units.minimap.camera_x+i%view->cols;
    unsigned y=units.minimap.camera_y+i/view->cols;
    unsigned quadrant=((x>>3)&1)+2*((y>>3)&1);
    return (x&7)|((y&7)<<3)|((field->slot[quadrant]+1)<<8);
}

static void field_layer(int slot,int u,int v,int w,int h,float x,float y){
    glUniform4f(direct_scene.rect,x,y,w,h);
    glUniform4f(direct_scene.atlas,u,v,slot+1,0);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
}

static int field_detail(int id){
    if(leafy_forest())return -1;
    if(id==110)return 0;
    if(id>=336 && id<=347)return 1+id-336;
    if(id>=351 && id<=362)return 13+id-351;
    if(id>=243 && id<=272)return 25+id-243;
    return -1;
}

/* Sample the same seed as the tree above the roots. Floes stay in the
   open part of their cell and never cross a bank or a fog boundary. */
static void field_debris(const Snowfield *field,const TerrainView *view,unsigned i,int id){
    int x,y;
    unsigned seed=(id==110 || grove_tile(id)) ?
        grove_origin(i%view->cols,i/view->cols,&x,&y) :
        field_origin(i%view->cols,i/view->cols,&x,&y);
    int slot=field->effects_page-1,u=32*(seed&7);
    double t=.001*grove.clock;
    if(id==110 || grove_tile(id)){
        /* Short crowns are rooted at the bottom of the tile. Keep their
           ground debris under the stand, out of the next row. */
        if(id!=110 && field->understory){
            const Placement *p=field->understory;
            unsigned patch=(seed>>10)&7;
            int left=176+32*(i%view->cols),top=16+32*(i/view->cols);
            /* Use a single recessed sapling along the sides. Keep the
               exposed quarter of a diagonal corner clear. */
            unsigned edge=grove_edge(id);
            if(grove_corner(edge))return;
            if(edge){
                patch=(seed&64)?5:7;
                left+=(patch==5?-5:6)+(edge&OPEN_W?4:edge&OPEN_E?-4:0);
                top+=edge&OPEN_N?7:edge&OPEN_S?0:4;
            }else field_layer(slot,u,32,32,32,left,top);
            field_layer(grove.breeze_page-1,p->x+32*(patch%4),p->y+32*(patch/4),32,32,left,top);
            return;
        }
        field_layer(slot,u,id==110?0:32,32,32,x-16,y-(id==110?16:7));
    }else if(leafy_forest()){
        if(!summer_art() || !field_ground(id) || seed%9)return;
        unsigned mx=units.minimap.camera_x+i%view->cols,my=units.minimap.camera_y+i/view->cols;
        int visible=view->visibility_valid && !view->dim[i] && !view->dark[i];
        double wind=summer_phase(mx,my,.29);
        int continuous=visible && direct_scene.motion>=0;
        /* Use the first blade card as the rest pose. The shader bends its
           tips while keeping the stem bases fixed in map space. */
        float unused;
        int frame=visible && !continuous?summer_pose(wind,&unused):0;
        if(continuous)glUniform4f(direct_scene.motion,sin(wind),cos(wind)-1,-1,0);
        field_layer(slot,32*frame,64,32,32,x-16,y-16);
        if(visible && seed%99==0){
            double phase=t*.9+(seed&31);
            if(continuous){
                double flap=cos(t*12.566370614359172);
                glUniform4f(direct_scene.motion,1./sqrt(.05+.95*flap*flap),0,-2,0);
            }
            int wing=continuous?0:((int)(t*16)&7);
            field_layer(slot,32*wing,96,32,32,x-16+6*sin(phase),y-19+3*cos(phase*2));
        }
        if(continuous)glUniform4f(direct_scene.motion,0,0,0,0);
    }
    else if(((id>=275 && id<=305) || (id>=309 && id<=311)) && seed%11==0){
        field_layer(slot,u,64,32,32,x-16+4*sin(.49*t+seed),y-16+2*sin(t+seed));
    }else if(id>=121 && id<=158 && seed%5==0){
        /* Powder pushed off a ridge in the direction of the field wind. */
        field_layer(slot,0,96,96,32,x-63-19*sin(t*.65+seed),y-23+3*cos(t+seed));
    }
}

/* Draw the original rocks, stumps and bank contours before the tree
   shadows. The lower right corner of the page holds the projected fir. */
static void field_understory(const Snowfield *field,const TerrainView *view){
    int slot=field->slot[FIELD_DETAIL];
    glUniform1i(direct_scene.pass,4);
    for(unsigned i=0;i<view->cols*view->rows;i++){
        if(view->dim[i]==16 && view->dark[i]==16)continue;
        int id=art_tile(view->ids[i]);
        if(field->effects_page){
            field_debris(field,view,i,id);
            if(id==110)continue;
        }
        if(field_bank(field,id)){
            int n=id-(leafy_forest()?254:243);
            int painted=summer_art() && direct_scene.motion>=0;
            if(painted)glUniform4f(direct_scene.motion,slot+1,0,0,-1);
            field_layer(field->bank_page-1,32*(n%8),32*(n/8),32,32,
                        176+32*(i%view->cols),16+32*(i/view->cols));
            if(painted)glUniform4f(direct_scene.motion,0,0,0,0);
            continue;
        }
        int n=field_detail(id);
        if(n<0)continue;
        if(n>=40)n+=3*((n-40)/5);
        field_layer(slot,32*(n%8),32*(n/8),32,32,176+32*(i%view->cols),16+32*(i/view->cols));
    }
    for(unsigned i=0;i<view->cols*view->rows;i++){
        if(!grove_tile(art_tile(view->ids[i])) || (view->dim[i]==16 && view->dark[i]==16))continue;
        int x,y;
        grove_origin(i%view->cols,i/view->cols,&x,&y);
        field_layer(slot,160,160,96,64,x-24,y-44);
    }
}

/* Each band slides continuously through world space. Stagger the rows
   and vary their horizontal speed so the flurries do not move as a grid.
   The same view and fog clipping used for the firs applies to every quad. */
typedef struct {
    int u,v,w,h,stride_x,stride_y;
    float vx,vy,sway;
} SnowBand;

static void field_weather(const Snowfield *field,const TerrainView *view){
    static const SnowBand bands[]={
        {0,0,256,64,310,118,-32,4,13},
        {0,64,128,64,234,162,-45,7,10},
        {128,64,128,64,296,184,-37,5,9},
        {0,128,128,128,144,141,-7,15,4},
        {128,128,128,128,170,162,-11,23,6},
        /* A loose front with long gaps between successive snow squalls. */
        {0,128,128,128,144,682,-18,27,11},
        {128,128,128,128,143,682,-22,27,12}
    };
    double t=grove.clock*.001;
    /* Integrate the speed modulation so the wind never jumps or reverses. */
    double wind=field->effects_page?t+.86*sin(.43*t)+.14*sin(1.27*t):t;
    unsigned count=sizeof(bands)/sizeof(bands[0]);
    if(leafy_forest() || !field->effects_page)count-=2;
    glUniform1i(direct_scene.pass,4);
    for(unsigned i=0;i<count;i++){
        const SnowBand *b=&bands[i];
        double top=32.*units.minimap.camera_y-b->vy*t-i*43.;
        /* Include a margin for vertical offsets on either viewport edge. */
        int row=(int)floor((top-30)/b->stride_y);
        double y=row*b->stride_y-top;
        for(;y<view->rows*32+30;y+=b->stride_y,row++){
            if(y+b->h+30<=0)continue;
            unsigned seed=hash((unsigned)row*349u+739u*i);
            double phase=(seed&255)*.025;
            double movement=b->vx*wind*(.92+((seed>>8)&15)*.01)+b->sway*sin(.83*t+phase);
            double left=32.*units.minimap.camera_x-movement-(seed%997);
            int col=(int)floor((left-12)/b->stride_x);
            double x=col*b->stride_x-left;
            for(;x<view->cols*32+12;x+=b->stride_x,col++){
                unsigned patch=hash(seed+127u*(unsigned)col);
                double px=x+((int)(patch%17)-8)+3*sin(t+patch);
                double py=y+((int)((patch>>4)%49)-24)+5*sin(t*.59+patch);
                if(px+b->w<=0 || px>=view->cols*32 || py+b->h<=0 || py>=view->rows*32)continue;
                field_layer(i>=5?field->effects_page-1:field->slot[FIELD_AIR],b->u,b->v,b->w,b->h,176+px,16+py);
            }
        }
    }
}
