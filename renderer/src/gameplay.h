/* The caller has bound the scene shader and unit quad. The HUD font uses
   one 16 by 16 cell per character and stores face and shadow separately. */
static int gameplay_glyph[96];
static int gameplay_text_width(const char *text){
    int width=0;
    for(;*text;text++){
        unsigned code=(unsigned char)*text;
        if(code<32 || code>=128)continue;
        int glyph=gameplay_glyph[code-32];
        width+=glyph<0?4:hud_glyphs[glyph].advance;
    }
    return width;
}

static int gameplay_text_run_styled(int x,int y,const char *text,int right,int color,int command_colors){
    int face=color;
    for(;*text;text++){
        unsigned code=(unsigned char)*text;
        /* Combat brackets the command accelerator with gold (4) and normal (1). */
        if(command_colors && code==4)face=0;
        if(command_colors && code==1)face=color;
        if(code<32 || code>=128)continue;
        int index=gameplay_glyph[code-32];
        if(index<0){x+=4;continue;}
        const HudGlyph *glyph=&hud_glyphs[index];
        if(x+glyph->advance>right)break;
        glUniform4f(direct_scene.rect,x,y,glyph->advance,16);
        glUniform4f(direct_scene.atlas,glyph->u,glyph->v,face,0);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
        x+=glyph->advance;
    }
    return x;
}

static int gameplay_text_run(int x,int y,const char *text,int right,int color){
    return gameplay_text_run_styled(x,y,text,right,color,0);
}

static void gameplay_draw_text(int x,int y,const char *text){
    gameplay_text_run(x,y,text,scene.w,0);
}

static void gameplay_bar(int x,int y,int width,int hp,int maximum){
    if(maximum<=0 || width<=2)return;
    glUniform1i(direct_scene.pass,9);
    glUniform4f(direct_scene.rect,x,y,width,5);
    glUniform4f(direct_scene.atlas,min(1.f,max(0.f,(float)hp/maximum)),0,0,0);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
}

static void gameplay_button(int x,int y,int w,int h,int orc,const char *label){
    glUniform1i(direct_scene.pass,8);
    glUniform4f(direct_scene.rect,x,y,w,h);
    glUniform4f(direct_scene.atlas,orc,1,0,0);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    glUniform1i(direct_scene.pass,5);
    gameplay_draw_text(x+(w-gameplay_text_width(label))/2,y+(h-12)/2,label);
}

static void gameplay_resource_icon(int x,int y,int resource){
    glUniform1i(direct_scene.pass,10);
    glUniform4f(direct_scene.rect,x,y,RESOURCE_ICON_SIZE,RESOURCE_ICON_SIZE);
    glUniform4f(direct_scene.atlas,resource*64,1984,63,63);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    glUniform1i(direct_scene.pass,5);
}

/* Combat positions these controls within the bottom status bar. */
static void gameplay_command_status(const CommandStatus *status){
    const int left=176,top=scene.h-16,right=scene.w-16;
    glUniform1i(direct_scene.pass,5);
    gameplay_text_run_styled(left+status->title_x,top+status->title_y,status->title,
                      min(right,left+status->title_right),1,1);
    for(int i=0;i<3;i++){
        if(!status->cost[i].amount)continue;
        int x=left+status->cost[i].x,y=top+status->cost[i].y;
        char amount[16];
        snprintf(amount,sizeof(amount),"%u",status->cost[i].amount);
        gameplay_resource_icon(x,y,i);
        gameplay_text_run(x+18,y+2,amount,min(right,left+status->cost[i].right),1);
    }
}

static void gameplay_draw_resources(const GameplayHud *hud){
    char text[32];
    glUniform1i(direct_scene.pass,5);
    gameplay_button(5,2,78,18,hud->orc,"Menu");
    gameplay_button(88,2,78,18,hud->orc,"Pause");
    if(hud->multiplayer){
        gameplay_button(scene.w-184,1,79,14,hud->orc,"Allies");
        gameplay_button(scene.w-103,1,80,14,hud->orc,"Messages");
    }
    const unsigned amounts[]={hud->gold,hud->lumber,hud->oil};
    for(int i=0;i<4;i++){
        int x=hud->resource_x[i];
        if(!x)continue;
        gameplay_resource_icon(x,0,i);
        if(i==3){
            snprintf(text,sizeof(text),"%u",hud->food);
            int end=gameplay_text_run(x+18,2,text,scene.w,hud->food>hud->capacity?2:1);
            snprintf(text,sizeof(text),"/%u",hud->capacity);
            gameplay_text_run(end,2,text,scene.w,1);
        }else{
            snprintf(text,sizeof(text),"%u",amounts[i]);
            gameplay_text_run(x+18,2,text,scene.w,1);
        }
    }
}

/* Combat's game mode selects the owner of the display, including paused
   frames. Missing map data during a transition produces an empty match. */
int world_select_gameplay(const int *palette){
    int was_active=gameplay.active;
    gameplay.active=gameplay.enabled && sprite_gameplay_active();
    if(gameplay.active && palette)detect_era(palette);
    if(gameplay.match_generation!=units.match_generation)gameplay.terrain_changed=0;
    if(was_active!=gameplay.active || gameplay.match_generation!=units.match_generation){
        gameplay.match_generation=units.match_generation;
        gameplay.catalog_ready=0;
        gameplay.previous_map.side=0;
        direct_scene.previous.valid=0;
        scene.dialog_cached=0;
        scene.reported=0;
    }
    return gameplay.active;
}

/* Store Combat's resolution specific frame strips in unused parts of the HUD texture. */
static void gameplay_frame_strip(int orc,const char *part,int dx,int dy,unsigned width,unsigned height){
    char path[MAX_PATH];
    char race=orc?'o':'h';
    unsigned w=0,h=0;Byte *pixels=NULL;
    snprintf(path,sizeof(path),"Data/Art/%c_%s.bmp_%dx%d.png",race,part,scene.w,scene.h);
    if(lodepng_decode32_file(&pixels,&w,&h,path) || w!=width || h!=height){
        free(pixels);pixels=NULL;
        snprintf(path,sizeof(path),"Data/Art/%c_%s.bmp.png",race,part);
        if(lodepng_decode32_file(&pixels,&w,&h,path) || !w || !h){free(pixels);return;}
        Byte *scaled=malloc((size_t)width*height*4);
        if(!scaled){free(pixels);return;}
        for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++)
            memcpy(scaled+4*(y*width+x),pixels+4*((y*h/height)*w+x*w/width),4);
        free(pixels);pixels=scaled;
    }
    glTexSubImage2D(GL_TEXTURE_2D,0,dx,dy,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    free(pixels);
}

static void gameplay_index_font(void){
    memset(gameplay_glyph,-1,sizeof(gameplay_glyph));
    for(int i=0;i<hud_glyph_count;i++){
        int code=hud_glyphs[i].v+hud_glyphs[i].u/16;
        if(code>=0 && code<96)gameplay_glyph[code]=i;
    }
}

static void gameplay_index_art(int era){
    gameplay_index_font();
    glActiveTexture(GL_TEXTURE0+12);glBindTexture(GL_TEXTURE_2D,scene.textures[6]);
    for(int orc=0;orc<2;orc++){
        gameplay_frame_strip(orc,"btm",0,160+16*orc,scene.w-192,16);
        gameplay_frame_strip(orc,"rgt",scene.w-32+16*orc,0,16,scene.h);
    }
    if(scene.strip_ready){
        glTexSubImage2D(GL_TEXTURE_2D,0,0,128,448,32,GL_RED,GL_UNSIGNED_BYTE,scene.resource_strip);
    }
    memset(gameplay.portrait,-1,sizeof(gameplay.portrait));
    for(int i=0;i<scene.count;i++){
        Frame *r=&scene.frame[i];
        if(r->kind==0){
            int frame,find_origin=0;
            if(strstr(r->name,"/shadow.grp:")){
                frame=atoi(strrchr(r->name,':')+1);
                if(frame>=0 && frame<BODY_FRAMES){
                    unit_frame[AIR_SHADOW][frame]=i;find_origin=1;
                }
            }else if(sscanf(r->name,"art/unit/other/charms.grp:%d",&frame)==1 && frame>=0 && frame<5){
                unit_frame[SPELL_CHARM][frame]=i;
            }else{
                char path[256];
                const char *name=r->group?terrain_sprite_path(r->name,era,scene.era,path,sizeof(path)):r->name;
                for(unsigned e=0;e<EFFECT_TYPES;e++){
                    if(!sprite_effect_frame(name,e,&frame))continue;
                    unit_frame[BODY_TYPES+e][frame]=i;find_origin=1;
                }
            }
            if(find_origin){
                r->crop_x=r->w;r->crop_y=r->h;
                for(unsigned y=0;y<r->h;y++)for(unsigned x=0;x<r->w;x++)if(r->pixels[y*r->w+x]){
                    r->crop_x=min(r->crop_x,(int)x);r->crop_y=min(r->crop_y,(int)y);
                }
            }
        }
        if(r->kind!=2)continue;
        const char *sep=strrchr(r->name,':');
        if(!sep)continue;
        int id=atoi(sep+1);
        if(id>=0 && id<256)gameplay.portrait[id]=i;
    }
    for(int i=0;i<scene.tile_count;i++){
        const Frame *r=&scene.frame[scene.tile[i]];
        unsigned sums[3]={0};
        for(int p=0;p<1024;p++){
            const Byte *color=scene.palettes[era]+3*r->pixels[p];
            for(int c=0;c<3;c++)sums[c]+=color[c];
        }
        uint32_t rgb=0;
        for(int c=0;c<3;c++)rgb|=(sums[c]/256)<<(8*c);
        gameplay.tile_colors[i]=rgb;
    }
}

static void gameplay_minimap(const MinimapView *map,const TerrainView *view){
    glUniform4f(gameplay.map_uniform,map->side,map->camera_x,map->camera_y,0);
    if(!map->side)return;
    size_t bytes=map->side*map->side*sizeof(map->cells[0]);
    MinimapView *prev=&gameplay.previous_map;
    if(prev->side==map->side && prev->camera_x==map->camera_x && prev->camera_y==map->camera_y &&
       gameplay.previous_cols==view->cols && gameplay.previous_rows==view->rows &&
       !memcmp(prev->cells,map->cells,bytes) && !memcmp(prev->markers,map->markers,sizeof(map->markers)))return;
    memcpy(prev->markers,map->markers,sizeof(map->markers));
    prev->side=map->side;prev->camera_x=map->camera_x;prev->camera_y=map->camera_y;
    memcpy(prev->cells,map->cells,bytes);
    gameplay.previous_cols=view->cols;gameplay.previous_rows=view->rows;
    for(unsigned i=0;i<128*128;i++){
        unsigned cell=map->cells[(i/128*map->side/128)*map->side+(i%128)*map->side/128];
        int tile=art_tile(cell);
        uint32_t rgb=tile>=0 && tile<scene.tile_count?gameplay.tile_colors[tile]:0;
        gameplay.map_pixels[i]=map->markers[i]?0xff000000u|map->markers[i]:(cell&0x8000)?(rgb&0xfefefe)>>1:rgb;
    }
    unsigned left=map->camera_x*128/map->side,top=map->camera_y*128/map->side;
    unsigned right=min(128,(map->camera_x+view->cols)*128/map->side);
    unsigned bottom=min(128,(map->camera_y+view->rows)*128/map->side);
    for(unsigned y=top;y<bottom;y++)for(unsigned x=left;x<right;x++){
        if(x==left || x+1==right || y==top || y+1==bottom)gameplay.map_pixels[y*128+x]=0xffffff;
    }
    glActiveTexture(GL_TEXTURE0+12);glBindTexture(GL_TEXTURE_2D,scene.textures[6]);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,128,128,GL_RGBA,GL_UNSIGNED_BYTE,gameplay.map_pixels);
}

static void gameplay_draw_selection_boxes(const GameplayHud *hud){
    glUniform1i(direct_scene.pass,7);
    for(unsigned i=0;i<hud->selected_count;i++){
        const SelectedUnit *s=&hud->selected[i];
        if(s->draw_index<0 || s->draw_index>=units.count)continue;
        const UnitDraw *draw=&units.draws[s->draw_index];
        if(unit_frame[draw->body][draw->frame]<0)continue;
        /* Combat centers the inclusive edge span, then steps back one pixel. */
        glUniform4f(direct_scene.rect,
                    draw->center_x-(s->box_width+1)/2,
                    draw->center_y-(s->box_height+1)/2,
                    s->box_width,s->box_height);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    }
}

static void gameplay_draw_portrait(int frame,int team,int hp,int max_hp,int x,int y){
    if(frame<0 || frame>=256 || gameplay.portrait[frame]<0)return;
    Frame *r=&scene.frame[gameplay.portrait[frame]];
    Placement p=r->placements[0];
    int slot=page_slot(r->group,p.page);
    if(slot<0)return;
    glUniform1i(direct_scene.pass,15);
    glUniform4f(direct_scene.rect,x-2,y-2,r->w+4,r->h+4);
    glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,team);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    gameplay_bar(x-2,y+r->h+2,r->w+4,hp,max_hp);
}

static void gameplay_draw_selected_portraits(const GameplayHud *hud){
    for(unsigned i=0;i<hud->selected_count;i++){
        const SelectedUnit *s=&hud->selected[i];
        gameplay_draw_portrait(s->frame,s->team,s->hp,s->max_hp,8+54*(i%3),166+48*(i/3));
    }
}

static void gameplay_draw_icon(int frame,int x,int y,int pass,int active){
    if(frame<0 || frame>=256)return;
    int id=gameplay.portrait[frame];
    if(id<0)return;
    Frame *r=&scene.frame[id];
    Placement p=r->placements[0];
    int slot=page_slot(r->group,p.page);
    if(slot<0)return;
    const int rim=2;
    glUniform1i(direct_scene.pass,pass);
    glUniform4f(direct_scene.rect,x-rim,y-rim,r->w+2*rim,r->h+2*rim);
    glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,units.hud.command_team+16*active);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
}

static void gameplay_draw_status(void){
    static GameDialog status;
    sprite_snapshot_status(&status);
    glUniform1i(direct_scene.pass,5);
    for(int i=0;i<status.count;i++){
        const DialogControl *c=&status.controls[i];
        if(c->progress>=0){
            glUniform1i(direct_scene.pass,13);
            glUniform4f(direct_scene.rect,c->x-3,c->y+157,c->w+6,c->h+6);
            glUniform4f(direct_scene.atlas,c->progress/256.f,0,0,0);
            glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
            glUniform1i(direct_scene.pass,5);
            gameplay_text_run(c->x+(c->w-gameplay_text_width(c->text))/2,c->y+160,c->text,c->x+c->w,1);
            continue;
        }
        if(c->passenger.frame>=0){
            gameplay_draw_portrait(c->passenger.frame,c->passenger.team,c->passenger.hp,
                                   c->passenger.max_hp,c->x+4,c->y+164);
            glUniform1i(direct_scene.pass,5);
            continue;
        }
        if(c->activity_icon>=0){
            gameplay_draw_icon(c->activity_icon,c->x+4,c->y+164,15,0);
            glUniform1i(direct_scene.pass,5);
            continue;
        }
        if(c->type>=9 && c->type<=11 && c->text[0]){
            int width=gameplay_text_width(c->text);
            int offset=c->type==10?(c->w-width)/2:c->type==11?c->w-width:0;
            if(c->mana_bar && units.hud.selected_count==1){
                glUniform1i(direct_scene.pass,11);
                glUniform4f(direct_scene.rect,c->x-1,c->y+160,c->w+1,c->h);
                glUniform4f(direct_scene.atlas,units.hud.selected[0].mana/255.f,0,0,0);
                glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
                glUniform1i(direct_scene.pass,5);
                gameplay_text_run(c->x+(c->w-width)/2,c->y+160,c->text,scene.w,1);
            }else gameplay_draw_text(c->x+max(0,offset),c->y+160,c->text);
        }
    }

}

#include "winter_grove.h"
#include "placement_guide.h"
#include "winter_field.h"
#include "summer_wildlife.h"

static void gameplay_draw_body(const UnitDraw *d,int winter){
    int id=unit_frame[d->body][d->frame];
    if(id<0)return;
    Frame *r=&scene.frame[id];
    /* Extended winter farm cycles use the same pause aware clock as roof drips. */
    DWORD tick=winter && r->group==2 && (r->poses==8 || r->poses==48) ?
        grove.clock/BUILDING_POSE_MS : GetTickCount()/140;
    float weight=0;
    if(summer_art() && r->group==1 && r->poses==8){
        unsigned mx=(d->center_x+units.camera_x)/32,my=(d->center_y+units.camera_y)/32;
        tick=summer_pose(summer_building_phase(mx,my,r->cloth),&weight);
    }
    Placement p=r->placements[tick%r->poses];
    int slot=page_slot(r->group,p.page);
    if(slot<0)return;
    if(d->target_color){
        glUniform1i(direct_scene.pass,14);
        glUniform4f(direct_scene.atlas,d->target_color,0,0,0);
        glUniform4f(direct_scene.rect,d->center_x-(d->target_width+1)/2,
                    d->center_y-(d->target_height+1)/2,d->target_width,d->target_height);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
        glUniform1i(direct_scene.pass,4);
    }
    int x=d->x-(d->flipped?(int)r->w-r->crop_x:r->crop_x);
    int y=d->y-r->crop_y;
    glUniform4f(direct_scene.rect,x,y,r->w,r->h);
    glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,d->team+(d->flipped?8:0)+(r->surface_ship?64:0));
    /* The next pose may live on another atlas page. Resolve it through the
       ordinary frame cache. A missing neighbor still leaves the current art. */
    int blend=0;
    if(weight>0 && direct_scene.motion>=0){
        Placement next=r->placements[(tick+1)%r->poses];
        int other=next.page==p.page?slot:page_slot(r->group,next.page);
        if(other>=0){
            glUniform4f(direct_scene.motion,next.x,next.y,other+1,weight);
            blend=1;
        }
    }
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    if(blend)glUniform4f(direct_scene.motion,0,0,0,0);
}

int world_continuous_winter(void){
    return gameplay.catalog_ready && grove.enabled && grove.breeze_page && !scene.grayscale;
}

static int gameplay_view_valid(const TerrainView *view){
    return units.valid && view->cols && view->cols<=(unsigned)(scene.w-192)/32 &&
           view->rows && view->rows<=(unsigned)(scene.h-32)/32 && view->era<4;
}

/* Render the last published commands once, before the menu is composited.
   The caller saves this clean frame for subsequent dialog paints. */
int world_refresh_paused_terrain(void){
    if(!gameplay.terrain_changed || !gameplay.enabled || !scene.ready ||
       !scene.dialog_w || !scene.dialog_h || !gameplay_view_valid(&units.terrain) ||
       scene.era!=(int)units.terrain.era || units.hud.multiplayer)return 0;
    world_draw_gameplay();
    return !gameplay.terrain_changed;
}

/* This pass consumes camera and sprite commands only. The two small texture
   rectangles hold atlas coordinates and the packed native visibility masks. */
void world_draw_gameplay(void){
    static Snowfield field;
    static PlacementGuide uploaded;
    const TerrainView *view=&units.terrain;
    if(!gameplay_view_valid(view)){
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    int era=(int)view->era;
    if(catalog_changed(era)){
        free_records(scene.common_count);
        scene.era=-1;
        if(!load_group(era+1)){glClear(GL_COLOR_BUFFER_BIT);return;}
        scene.era=era;index_records();gameplay.catalog_ready=0;
    }else if(commands_indexed!=units.valid)index_records();
    if(!gameplay.catalog_ready){
        gameplay_index_art(art_base());gameplay.catalog_ready=1;gameplay.previous_map.side=0;gameplay.terrain_rows=0;
        grove_reset();
        memset(&fauna,0,sizeof(fauna));
        field.unavailable=0;
    }
    scene.generation++;
    blast_count=0;
    glUniform1i(scene.water_tileset_uniform,water_material());
    collect_coastal_effects();
    upload_ship_effects();
    int winter=grove_prepare(view);
    int snow=winter && field_prepare(&field);
    int layout_changed=gameplay.terrain_cols!=view->cols || gameplay.terrain_rows!=view->rows;
    int tiles_changed=layout_changed;
    for(unsigned i=0;i<view->rows*view->cols;i++){
        unsigned fog=view->visibility_valid?view->dim[i]:16;
        unsigned dark=view->visibility_valid?view->dark[i]:16;
        unsigned coverage=(fog&31)|((dark&31)<<5);
        int id=art_tile(view->ids[i]);
        uint32_t value=0;
        if(snow && (field_ground(id) || field_bank(&field,id))){
            value=field_cell(&field,view,i)|(coverage<<16);
        }else if(id>=0 && id<scene.tile_count){
            Frame *r=&scene.frame[scene.tile[id]];
            Placement p=r->placements[winter?field_pose(id,r):0];
            int slot=page_slot(r->group,p.page);
            /* Tile origins are multiples of 32 in a 256 pixel atlas page. */
            if(slot>=0)value=(p.x/32)|((p.y/32)<<3)|((slot+1)<<8)|(coverage<<16);
        }
        if(gameplay.tile[i]!=value){gameplay.tile[i]=value;tiles_changed=1;}
    }
    glActiveTexture(GL_TEXTURE0+6);glBindTexture(GL_TEXTURE_2D,scene.textures[0]);
    if(tiles_changed)
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,view->cols,view->rows,GL_RGBA,GL_UNSIGNED_BYTE,gameplay.tile);
    if(layout_changed || memcmp(gameplay.terrain_edges,view->edges,sizeof(view->edges))){
        glTexSubImage2D(GL_TEXTURE_2D,0,0,view->rows,32,16,GL_RGBA,GL_UNSIGNED_BYTE,view->edges);
        memcpy(gameplay.terrain_edges,view->edges,sizeof(view->edges));
    }
    /* Use the vacant texels to the right of the fog masks. An older shader
       has no BuildGuide uniform and keeps the stock placement preview. */
    PlacementGuide guide;
    /* Live frames bypass the dialog capture. Its cached width can survive
       closing the menu. Use the current frame owner for every footprint. */
    int guiding=winter && gameplay.active && !scene.grayscale && gameplay.guide_uniform>=0 &&
                units.hud.placement.cols && placement_guide(&guide,view,&units.hud);
    if(guiding){
        if(layout_changed || memcmp(&guide,&uploaded,sizeof(guide))){
            glTexSubImage2D(GL_TEXTURE_2D,0,GUIDE_TEXTURE_X,view->rows,GUIDE_SIDE,GUIDE_SIDE,
                            GL_RGBA,GL_UNSIGNED_BYTE,guide.cells);
            uploaded=guide;
        }
        glUniform4f(gameplay.guide_uniform,units.hud.placement.x,units.hud.placement.y,
                    32*units.hud.placement.cols,32*units.hud.placement.rows);
    }else if(layout_changed)memset(&uploaded,0,sizeof(uploaded));
    gameplay.terrain_cols=view->cols;gameplay.terrain_rows=view->rows;
    GLfloat visible_tiles[]={(float)view->cols,(float)view->rows};
    glUniform2fv(gameplay.view_uniform,1,visible_tiles);
    gameplay_minimap(&units.minimap,view);
    glUniform1i(direct_scene.command,units.hud.orc);
    glUniform1i(direct_scene.pass,3);
    int summer_surface=snow && summer_art() && direct_scene.motion>=0;
    if(summer_surface)glUniform4f(direct_scene.motion,field.slot[FIELD_DETAIL]+1,0,0,0);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    if(summer_surface)glUniform4f(direct_scene.motion,0,0,0,0);
    glEnable(GL_BLEND);gameplay.blend(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    if(snow)field_understory(&field,view);
    if(snow)wild_draw(&field,view,0);
    if(winter)grove_draw(view);
    if(snow)field_weather(&field,view);
    gameplay_draw_selection_boxes(&units.hud);
    glUniform1i(direct_scene.pass,4);
    for(int i=0;units.valid && i<units.count;i++){
        if(winter && grove_order.next[i])continue;
        gameplay_draw_body(&units.draws[i],winter);
    }
    if(snow)wild_draw(&field,view,1);
    const GameplayHud *hud=&units.hud;
    if(hud->placement.cols){
        glUniform1i(direct_scene.pass,12);
        for(int row=0;row<hud->placement.rows;row++)for(int col=0;col<hud->placement.cols;col++){
            int index=hud->placement.cells[4*row+col]?10:150;
            glUniform4f(direct_scene.atlas,index,0,0,0);
            glUniform4f(direct_scene.rect,hud->placement.x+32*col,hud->placement.y+32*row,32,32);
            glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
        }
        if(guiding){
            int margin=32*GUIDE_MARGIN;
            glUniform4f(direct_scene.atlas,GUIDE_TEXTURE_X,view->rows,0,1);
            glUniform4f(direct_scene.rect,hud->placement.x-margin,hud->placement.y-margin,
                        32*hud->placement.cols+2*margin,32*hud->placement.rows+2*margin);
            glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
            glUniform4f(gameplay.guide_uniform,0,0,0,0);
        }
    }
    gameplay_draw_selected_portraits(&units.hud);
    for(unsigned i=0;i<units.hud.command_count;i++){
        gameplay_draw_icon(units.hud.commands[i].frame,units.hud.commands[i].x,units.hud.commands[i].y,17,units.hud.commands[i].active);
    }
    if(units.hud.dragging){
        glUniform1i(direct_scene.pass,7);
        glUniform4f(direct_scene.rect,units.hud.drag_x,units.hud.drag_y,units.hud.drag_w,units.hud.drag_h);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    }
    glUniform1i(direct_scene.pass,5);
    for(int i=0;i<14;i++)if(units.hud.messages[i][0])
        gameplay_draw_text(186,units.hud.chat_y+i*units.hud.chat_spacing,units.hud.messages[i]);
    if(units.hud.input.active){
        const GameplayHud *hud=&units.hud;
        int y=scene.h-16+hud->input.y;
        int x=gameplay_text_run(176,y,hud->input.prompt,scene.w-16,1);
        x=max(x,176+hud->input.x);
        int right=min(scene.w-16,176+hud->input.x+hud->input.width);
        x=gameplay_text_run(x,y,hud->input.text,right,1);
        gameplay_text_run(x,y,"_",right,0);
    }
    gameplay_draw_resources(&units.hud);
    gameplay_draw_status();
    gameplay_command_status(&units.hud.command_status);
    gameplay.terrain_changed=0;
    gameplay.disable(GL_BLEND);
    glUniform1i(direct_scene.pass,0);
    glActiveTexture(GL_TEXTURE0);
    if(!scene.reported){
        char info[128];
        snprintf(info,sizeof(info),"Gameplay drew camera and sprite commands without a screen image (%s, %u tiles per side)",
                 folders[era+1],(unsigned)units.minimap.side);
        log_event(info);
        scene.reported=1;
    }
}

/* Use the same faction button and font as the HUD. Stay outside Combat's
   native 256 by 288 panel so none of its controls lose their hit areas. */
void world_winter_button(int menu){
    int era=-1;
    if(menu && scene.ready && gameplay.enabled && sprite_match_modal() && scene.h>=340)
        era=scene.era;
    if(!graphics_terrain_panel(era))return;
    if(!gameplay.catalog_ready)gameplay_index_font();
    glEnable(GL_BLEND);
    gameplay.blend(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    RECT box=graphics_winter_rect(scene.w,scene.h);
    int look=graphics_terrain_look(era);
    const char *style=terrain_styles[look].name;
    char label[64];
    const char *context=graphics_terrain_observing()?"Obs":terrain_names[era];
    snprintf(label,sizeof(label),"%s (W)   %s",context,style);
    if(gameplay_text_width(label)>box.right-box.left-12)
        snprintf(label,sizeof(label),"(W)   %s",style);
    gameplay_button(box.left,box.top,box.right-box.left,box.bottom-box.top,units.hud.orc,label);
    gameplay.disable(GL_BLEND);
    glUniform1i(direct_scene.pass,0);
}
