/* Cosmetic animals use only the published, visibility filtered map. They
   never allocate game units or consume simulation random numbers. */
enum { JAY, RABBIT, FOX, FROG, WILD_LIMIT=192 };
typedef struct { int x,y,roof; } WildPoint;
typedef struct {
    WildPoint from,to;
    unsigned species,seed;
    int heading,turn;
    double depart,arrive,rest;
} Animal;
static struct {
    Animal list[WILD_LIMIT];
    unsigned count,match;
    unsigned char surveyed[MAP_SIDE_LIMIT][MAP_SIDE_LIMIT];
    double scan;
} fauna;

static unsigned wild_mix(unsigned a){
    a^=a>>16;a*=0x7feb352du;a^=a>>15;a*=0x846ca68bu;
    return a^(a>>16);
}

static int seen_cell(int x,int y){
    const MinimapView *m=&units.minimap;
    if((unsigned)x>=m->side || (unsigned)y>=m->side)return -1;
    unsigned cell=m->cells[y*m->side+x];
    return !cell || (cell&0x8000)?-1:art_tile(cell);
}
static int wild_meadow(int tile){
    return (tile>=222 && tile<=253) || (tile>=340 && tile<=355);
}
static int wild_bank(int tile){return tile>=183 && tile<=214;}

static int perch_height(void){return native_tree_height()?20:28;}

/* Perch at the visible crown, with a small lateral offset from the trunk. */
static WildPoint wild_point(int x,int y,int bird){
    if(!bird)return (WildPoint){32*x+16,32*y+18,0};
    int cx,cy;
    unsigned seed=grove_anchor(x,y,&cx,&cy);
    int branch=native_tree_height()?(grove_pair(seed)?((seed&256)?5:-5):3):5;
    return (WildPoint){cx+branch,cy-perch_height(),0};
}

static int wild_species(int tile,unsigned roll){
    if(grove_tile(tile))return roll%100==0?JAY:-1;
    if(wild_bank(tile))return roll%67==0?FROG:-1;
    if(wild_meadow(tile)){
        if(roll%283==0)return FOX;
        if(roll%151==0)return RABBIT;
    }
    return -1;
}
static void wild_survey(const TerrainView *v){
    if(fauna.match!=units.match_generation){
        memset(&fauna,0,sizeof(fauna));
        fauna.match=units.match_generation;
    }
    if(grove.clock<fauna.scan)return;
    fauna.scan=grove.clock+450;
    for(unsigned i=0;i<v->rows*v->cols && fauna.count<WILD_LIMIT;i++){
        int x=units.minimap.camera_x+i%v->cols,y=units.minimap.camera_y+i/v->cols;
        if(fauna.surveyed[y][x] || v->dim[i] || v->dark[i])continue;
        int tile=seen_cell(x,y);
        if(tile<0)continue;
        fauna.surveyed[y][x]=1;
        unsigned seed=wild_mix((1+x+y*MAP_SIDE_LIMIT)^(fauna.match*0x9e3779b9u));
        int kind=wild_species(tile,seed);
        if(kind<0)continue;
        WildPoint point=wild_point(x,y,kind==JAY);
        Animal a={point,point,kind,seed,(seed&1)*4,0,grove.clock+2200+seed%5800,0,grove.clock};
        fauna.list[fauna.count++]=a;
    }
}

/* Use only roofs present in the current draw list. A remembered building
   under fog must never give the bird a destination. */
static int wild_roof(WildPoint *target){
    for(int i=0;i<units.count;i++){
        const UnitDraw *d=&units.draws[i];
        if((unsigned)d->body>=BODY_TYPES || (unsigned)d->frame>=BODY_FRAMES ||
           !sprite_is_building(d->body))continue;
        int frame=unit_frame[d->body][d->frame];
        if(frame<0)continue;
        const Frame *r=&scene.frame[frame];
        if(r->w<48 || r->h<44 || !r->name || !strstr(r->name,"art/unit/"))continue;
        int x=d->center_x-176+32*units.minimap.camera_x;
        int y=d->y-r->crop_y-16+32*units.minimap.camera_y+r->h/4;
        if(x<0 || y<0 || seen_cell(x/32,y/32)<0)continue;
        if(target->roof && (x!=target->x || y!=target->y))continue;
        *target=(WildPoint){x,y,1};
        return 1;
    }
    return 0;
}
static int wild_target(Animal *a,WildPoint *out){
    int bird=a->species==JAY;
    int x=a->from.x/32,y=(a->from.y+(bird?perch_height():0))/32;
    unsigned n=0;
    if(bird){
        /* Reservoir sample across known trees, including the far side of
           a clearing. Only run on departure, never once per drawn frame. */
        int side=units.minimap.side;
        for(int j=0;j<side;j++)for(int i=0;i<side;i++){
            if((i==x && j==y) || !grove_tile(seen_cell(i,j)))continue;
            if(wild_mix(a->seed+i+side*j)%++n==0)*out=wild_point(i,j,1);
        }
        if(!n && (a->from.roof || !grove_tile(seen_cell(x,y)))) {
            return wild_roof(out) && (!a->from.roof || out->x!=a->from.x || out->y!=a->from.y);
        }
    }else{
        for(int j=y-1;j<=y+1;j++)for(int i=x-1;i<=x+1;i++){
            if(abs(i-x)+abs(j-y)!=1)continue;
            int id=seen_cell(i,j);
            if(a->species==FROG?!wild_bank(id):!wild_meadow(id))continue;
            if(wild_mix(a->seed+i+MAP_SIDE_LIMIT*j)%++n==0)*out=wild_point(i,j,0);
        }
    }
    return n>0;
}

/* Clockwise eighth turns from east. Both diagonals are also used while
   pivoting on the spot so a reversal never flips from left to right. */
enum { WILD_TURN_MS=62 };
static int wild_bearing(int dx,int dy){
    if(abs(dx)>=2*abs(dy))return dx<0?4:0;
    if(abs(dy)>=2*abs(dx))return dy<0?6:2;
    return dy<0?(dx<0?5:7):(dx<0?3:1);
}
static int wild_facing(const Animal *a,double now){
    if(!a->arrive || now>=a->depart)return a->heading;
    int left=(int)ceil((a->depart-now)/WILD_TURN_MS);
    return (a->heading+(a->turn>0?-left:left)+8)&7;
}
static int wild_update(Animal *a,double now){
    int bird=a->species==JAY;
    if(a->arrive>now)return 1;
    if(a->arrive){
        a->from=a->to;
        a->arrive=0;
        a->rest=now;
        a->depart=now+2800+a->seed%(bird?9000:5000);
    }
    int x=a->from.x/32,y=(a->from.y+(bird && !a->from.roof?perch_height():0))/32;
    int tile=seen_cell(x,y);
    if(tile<0)return 0;
    /* Offscreen roofs are absent from the draw list even while standing. */
    if(a->from.roof && ((unsigned)x-units.minimap.camera_x>=units.terrain.cols ||
                        (unsigned)y-units.minimap.camera_y>=units.terrain.rows))return 0;
    int lost=bird && (a->from.roof?!wild_roof(&a->from):!grove_tile(tile));
    if(!bird && !(a->species==FROG?wild_bank(tile):wild_meadow(tile)))return 0;
    if(!lost && now<a->depart)return 1;
    a->seed=wild_mix(a->seed+1);
    WildPoint target={0};
    if(!wild_target(a,&target)){
        a->rest=now;
        a->depart=now+4000;
        return !lost;
    }
    a->to=target;
    int heading=wild_bearing(target.x-a->from.x,target.y-a->from.y);
    a->turn=((heading-a->heading+12)&7)-4;
    a->heading=heading;
    int steps=lost?0:abs(a->turn);
    a->depart=now+(steps>1?(steps-1)*WILD_TURN_MS:0);
    double distance=hypot(target.x-a->from.x,target.y-a->from.y);
    a->arrive=a->depart+(bird?600+distance*13:a->species==FOX?1450:980);
    return 1;
}

/* Invert the crown shader at the toes. Its height is measured from
   the trunk. Only the tree's own visible strike may contribute. */
static void wild_perch(const TerrainView *v,WildPoint p,double weight,double *x,double *y){
    if(p.roof || weight<=0 || !grove.breeze_page)return;
    unsigned mx=p.x/32,my=(p.y+perch_height())/32;
    unsigned col=mx-units.minimap.camera_x,row=my-units.minimap.camera_y;
    if(col>=v->cols || row>=v->rows || !grove_tile(seen_cell(mx,my)))return;
    unsigned i=row*v->cols+col;
    if(!grove_visible(v,i) || v->dark[i])return;
    int cx,cy;
    unsigned seed=grove_anchor(mx,my,&cx,&cy);
    /* A newly exposed edge can pull the perch back into its own tile. */
    if(native_tree_height())*x+=weight*(wild_point(mx,my,1).x-p.x);
    FirImpact *hit=&grove.map[my][mx];
    DWORD age=hit->active?grove.clock-hit->struck:POWDER_MS;
    double wind=grove_phase(mx,my,seed,age<270,age)-2.5;
    double h=(cy-p.y)/39.;
    double bend=h*h*weight;
    *x-=2.85*wind*bend;
    *y-=.22*wind*bend;
}

/* Integrate the acceleration, cruise and landing parts of the stride.
   This is also the reference used to plant paws in the offline rig. */
static double wild_ramp(double t,double a,double b){
    double first=fmax(0.,t-a),last=fmax(0.,t-b);
    return (first*first-last*last)/(b-a);
}
static double wild_travel(double t,double a,double b,double c,double d){
    return (wild_ramp(t,a,b)-wild_ramp(t,c,d))/(c+d-a-b);
}
static double wild_distance(int kind,double u){
    if(kind==RABBIT){
        int hop=u>=.5;
        return .5*(hop+wild_travel(2*u-hop,.105,.315,.718,.915));
    }
    if(kind==FOX)return wild_travel(u,0.,.18,.82,1.);
    if(kind==FROG)return wild_travel(u,.115,.265,.735,.885);
    return u*u*(3.-2.*u);
}
/* Atlas contact points are in HD texels. Apply the ballistic part of a
   jump to the whole quad at display rate. The shadow stays on the grass. */
static double wild_anchor(int species,int view,double u){
    if(species==JAY)return 56.;
    if(species==RABBIT){
        int hop=u>=.5;
        double p=fmin(1.,fmax(0.,(2.*u-hop-.302)/.453));
        return (view?57.:60.)+(view?.72:.8)*.866025403784*(14+2*hop)*4.*p*(1.-p);
    }
    if(species==FROG){
        double p=fmin(1.,fmax(0.,(u-.216)/.568));
        return (view?47.:53.)+.68*31.*4.*p*(1.-p);
    }
    return view?(view>0?56.:62.):65.;
}
static double wild_pose(const Animal *a,double now,double u){
    if(a->arrive>now){
        if(now<a->depart)return 0.;
        if(a->species==JAY){
            double ms=now-a->depart,span=a->arrive-a->depart;
            /* Launch on poses 0..12, repeat 12..48, then brake and fold.
               The branch and roof may be close or a whole map apart. */
            if(ms<160.)return 12.*ms/160.;
            if(ms>=span-208.)return 64.-16.*(span-ms)/208.;
            double sky=span-368.,strokes=fmax(1.,floor(sky/235.+.5));
            double phase=strokes*(ms-160.)/sky;
            return 12.+36.*(phase-floor(phase));
        }
        return 64.*u;
    }
    /* Always return to the neutral pose before setting off. */
    double span=fmax(1.,a->depart-a->rest);
    double repeats=fmax(1.,floor(.5+span/2200.));
    return 32.*repeats*(now-a->rest)/span;
}

/* Placement indices in forest_333. The field's bottom half carries
   side views at rest. One 80 pixel cell includes its own transparent rim. */
enum { WILD_SIDE=10, WILD_NORTH, WILD_SOUTH, WILD_REST, WILD_ANGLE };
typedef struct {int page,row,count,flip;double sample,anchor;} WildPose;

static WildPose wild_cell(const Snowfield *field,const Animal *a,double now,double u,int moving){
    static const int views[8]={0,1,2,1,0,-1,-2,-1};
    int heading=wild_facing(a,now),kind=a->species;
    int view=views[heading],flip=heading>=3 && heading<=5;
    WildPose p={field->effects_page,8+2*kind,32,flip,wild_pose(a,now,u),wild_anchor(kind,view,u)};
    const Frame *f=field->wildlife;
    if(!f){
        /* Older Summer atlases store alternating rest and travel rows. */
        p.row+=moving;
        p.count=16;
        p.anchor=kind==JAY?56.:65.;
        p.sample=16.*(moving?(kind==JAY?(now-a->depart)*.005:u*(kind==FOX?3:2)):(now+a->seed%2000)*.00048);
        return p;
    }
    int slot=0;
    if(moving){
        p.row=4*kind;
        p.count=64;
        if(!view)slot=WILD_SIDE;
        else if(abs(view)==2)slot=view>0?WILD_SOUTH:WILD_NORTH;
        else{
            /* Only the jay can travel diagonally. */
            slot=WILD_ANGLE;
            p.row=view>0?4:0;
        }
    }else if(abs(view)==2){
        slot=WILD_REST;
        p.row=2*kind+(view>0?8:0);
    }else if(view){
        slot=WILD_ANGLE;
        p.row=8+2*kind+(view>0);
        p.count=16;
        p.sample*=.5;
    }
    if(slot)p.page=1+page_slot(f->group,f->placements[slot].page);
    return p;
}
static void wild_draw(const Snowfield *field,const TerrainView *v,int birds){
    const MinimapView *m=&units.minimap;
    if(!summer_art() || !field->effects_page ||
       !v->visibility_valid || !m->side || m->side>MAP_SIDE_LIMIT ||
       m->camera_x+v->cols>m->side || m->camera_y+v->rows>m->side)return;
    if(!birds)wild_survey(v);
    double now=grove.clock;
    for(unsigned i=0;i<fauna.count;i++){
        Animal *a=&fauna.list[i];
        if((a->species==JAY)!=birds || !wild_update(a,now))continue;
        int moving=a->arrive>now && now>=a->depart;
        double u=moving?(now-a->depart)/(a->arrive-a->depart):0;
        double t=field->wildlife?wild_distance(a->species,u):u*u*(3-2*u);
        double x=a->from.x+(a->to.x-a->from.x)*t-32*m->camera_x;
        double y=a->from.y+(a->to.y-a->from.y)*t-32*m->camera_y;
        if(birds){
            wild_perch(v,a->from,1-t,&x,&y);
            if(moving)wild_perch(v,a->to,t,&x,&y);
        }
        if(birds && moving)y-=sin(3.14159265*u)*(29+4*sin(12.56637*u));
        if(x<0 || y<0 || x>=32*v->cols || y>=32*v->rows)continue;
        unsigned cell=(int)(y/32)*v->cols+(int)(x/32);
        if(v->dim[cell] || v->dark[cell] ||
           seen_cell(m->camera_x+(unsigned)(x/32),m->camera_y+(unsigned)(y/32))<0)continue;
        WildPose pose=wild_cell(field,a,now,u,moving);
        if(!pose.page)continue;
        int page=pose.page,row=pose.row,count=pose.count;
        double sample=pose.sample;
        int frame=(int)sample&(count-1),next=(frame+1)&(count-1);
        const float size=16.f; /* One cell is 80 HD pixels, including its gutter. */
        /* Each moving pose already covers about one refresh. Crossfading
           fast limbs gives them a transparent double edge. Idle motion
           still benefits from fractional poses. */
        int blend=direct_scene.motion>=0 && !(field->wildlife && moving);
        if(!blend && sample-floor(sample)>=.5)frame=next;
        glUniform4f(direct_scene.rect,x+176-size*.5,y+16-pose.anchor*.2,size,size);
        glUniform4f(direct_scene.atlas,16*(frame%16),16*(row+frame/16),page,pose.flip?8:0);
        if(blend)
            glUniform4f(direct_scene.motion,16*(next%16),16*(row+next/16),page,sample-floor(sample));
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
        if(blend)glUniform4f(direct_scene.motion,0,0,0,0);
    }
}
