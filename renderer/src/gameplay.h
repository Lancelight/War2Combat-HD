/* The caller has bound the scene shader and unit quad. The HUD font uses
   one 16 by 16 cell per character and stores face and shadow separately. */
static void gameplay_draw_text(int x,int y,const char *text){
    while(*text){
        int code=(unsigned char)*text++-32;
        if(code<0 || code>=96)continue;
        int u=(code%16)*16,v=(code/16)*16;
        int advance=4;
        for(int i=0;i<hud_glyph_count;i++){
            const HudGlyph *glyph=&hud_glyphs[i];
            if(glyph->u!=u || glyph->v!=v)continue;
            advance=glyph->advance;
            glUniform4f(direct_scene.rect,x,y,advance,16);
            glUniform4f(direct_scene.atlas,u,v,0,0);
            glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
            break;
        }
        x+=advance;
    }
}

static void gameplay_draw_resources(const GameplayHud *hud){
    char text[32];
    glUniform1i(direct_scene.pass,5);
    snprintf(text,sizeof(text),"Gold %u",hud->gold);
    gameplay_draw_text(180,0,text);
    snprintf(text,sizeof(text),"Lumber %u",hud->lumber);
    gameplay_draw_text(285,0,text);
    snprintf(text,sizeof(text),"Oil %u",hud->oil);
    gameplay_draw_text(395,0,text);
    snprintf(text,sizeof(text),"Food %u/%u",hud->food,hud->capacity);
    gameplay_draw_text(480,0,text);
}

/* Combat's game mode selects the owner of the display, including paused
   frames. Missing map data during a transition produces an empty match. */
int world_select_gameplay(const int *palette){
    int was_active=gameplay.active;
    gameplay.active=gameplay.enabled && sprite_gameplay_active();
    if(gameplay.active && palette)detect_era(palette);
    if(was_active!=gameplay.active){
        gameplay.catalog_ready=0;
        gameplay.previous_map.side=0;
        direct_scene.previous.valid=0;
        scene.dialog_cached=0;
        scene.reported=0;
    }
    return gameplay.active;
}

static void gameplay_index_art(int era){
    memset(gameplay.portrait,-1,sizeof(gameplay.portrait));
    for(int i=0;i<scene.count;i++){
        Frame *r=&scene.frame[i];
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
       !memcmp(prev->cells,map->cells,bytes))return;
    prev->side=map->side;prev->camera_x=map->camera_x;prev->camera_y=map->camera_y;
    memcpy(prev->cells,map->cells,bytes);
    gameplay.previous_cols=view->cols;gameplay.previous_rows=view->rows;
    for(unsigned i=0;i<map->side*map->side;i++){
        unsigned cell=map->cells[i];
        int tile=(int)(cell&2047)-16;
        uint32_t rgb=tile>=0 && tile<scene.tile_count?gameplay.tile_colors[tile]:0;
        gameplay.map_pixels[i]=(cell&0x8000)?(rgb&0xfefefe)>>1:rgb;
    }
    for(unsigned dy=0;dy<view->rows;dy++)for(unsigned dx=0;dx<view->cols;dx++){
        if(dx && dy && dx+1!=view->cols && dy+1!=view->rows)continue;
        if(map->camera_y+dy>=map->side || map->camera_x+dx>=map->side)continue;
        gameplay.map_pixels[(map->camera_y+dy)*map->side+map->camera_x+dx]=0xffffff;
    }
    glActiveTexture(GL_TEXTURE0+12);glBindTexture(GL_TEXTURE_2D,scene.textures[6]);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,map->side,map->side,GL_RGBA,GL_UNSIGNED_BYTE,gameplay.map_pixels);
}

static void gameplay_draw_selection(const GameplayHud *hud){
    for(unsigned i=0;i<hud->selected_count;i++){
        const SelectedUnit *s=&hud->selected[i];
        if(s->frame>=256 || gameplay.portrait[s->frame]<0)continue;
        Frame *r=&scene.frame[gameplay.portrait[s->frame]];
        Placement p=r->placements[0];
        int slot=page_slot(r->group,p.page);
        if(slot<0)continue;
        int x=8+54*(i%3),y=166+48*(i/3);
        glUniform1i(direct_scene.pass,6);
        glUniform4f(direct_scene.rect,x,y,r->w,r->h);
        glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,s->team);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
        int left=176+32*(s->tile_x-(int)units.minimap.camera_x);
        int top=16+32*(s->tile_y-(int)units.minimap.camera_y);
        glUniform1i(direct_scene.pass,7);
        glUniform4f(direct_scene.rect,left,top,32*s->width,32*s->height);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
        if(hud->selected_count==1){
            char text[32];
            snprintf(text,sizeof(text),"%d/%d",s->hp,s->max_hp);
            glUniform1i(direct_scene.pass,5);
            gameplay_draw_text(x,y+r->h+2,text);
            gameplay_draw_text(60,y+8,s->name);
        }
    }
}

/* This pass consumes camera and sprite commands only. The two small texture
   rectangles hold atlas coordinates and the packed native visibility masks. */
void world_draw_gameplay(void){
    const TerrainView *view=&units.terrain;
    if(!units.valid || !view->cols || view->cols!=(unsigned)(scene.w-192)/32 ||
       !view->rows || view->rows!=(unsigned)(scene.h-32)/32 || view->era>=4){
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    int era=(int)view->era;
    if(era!=scene.era){
        free_records(scene.common_count);
        scene.era=-1;
        if(!load_group(era+1)){glClear(GL_COLOR_BUFFER_BIT);return;}
        scene.era=era;index_records();gameplay.catalog_ready=0;
    }else if(commands_indexed!=units.valid)index_records();
    if(!gameplay.catalog_ready){
        gameplay_index_art(era);gameplay.catalog_ready=1;gameplay.previous_map.side=0;
    }
    scene.generation++;
    for(unsigned i=0;i<view->rows*view->cols;i++){
        unsigned fog=view->visibility_valid?view->dim[i]:16;
        unsigned dark=view->visibility_valid?view->dark[i]:16;
        unsigned coverage=(fog&31)|((dark&31)<<5);
        int id=(view->ids[i]&2047)-16;
        uint32_t value=0;
        if(id>=0 && id<scene.tile_count){
            Frame *r=&scene.frame[scene.tile[id]];
            Placement p=r->placements[0];
            int slot=page_slot(r->group,p.page);
            /* Tile origins are multiples of 32 in a 256 pixel atlas page. */
            if(slot>=0)value=(p.x/32)|((p.y/32)<<3)|((slot+1)<<8)|(coverage<<16);
        }
        gameplay.tile[i]=value;
    }
    glActiveTexture(GL_TEXTURE0+6);glBindTexture(GL_TEXTURE_2D,scene.textures[0]);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,view->cols,view->rows,GL_RGBA,GL_UNSIGNED_BYTE,gameplay.tile);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,view->rows,32,16,GL_RGBA,GL_UNSIGNED_BYTE,view->edges);
    gameplay_minimap(&units.minimap,view);
    glUniform1i(direct_scene.command,units.hud.orc);
    glUniform1i(direct_scene.pass,3);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    glUniform1i(direct_scene.pass,4);
    glEnable(GL_BLEND);gameplay.blend(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    for(int i=0;units.valid && i<units.count;i++){
        const UnitDraw *d=&units.draws[i];
        int id=unit_frame[d->body][d->frame];
        if(id<0)continue;
        Frame *r=&scene.frame[id];
        Placement p=r->placements[(GetTickCount()/140)%r->poses];
        int slot=page_slot(r->group,p.page);
        if(slot<0)continue;
        int x=d->x-(d->flipped?(int)r->w-r->crop_x:r->crop_x);
        glUniform4f(direct_scene.rect,x,d->y-r->crop_y,r->w,r->h);
        glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,d->team+(d->flipped?8:0));
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    }
    gameplay_draw_selection(&units.hud);
    for(unsigned i=0;i<units.hud.command_count;i++){
        int id=gameplay.portrait[units.hud.commands[i].frame];
        if(id<0)continue;
        Frame *r=&scene.frame[id];
        Placement p=r->placements[0];
        int slot=page_slot(r->group,p.page);
        if(slot<0)continue;
        glUniform1i(direct_scene.pass,6);
        glUniform4f(direct_scene.rect,units.hud.commands[i].x,units.hud.commands[i].y,r->w,r->h);
        glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,units.hud.command_team);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    }
    gameplay_draw_resources(&units.hud);
    gameplay.disable(GL_BLEND);
    glUniform1i(direct_scene.pass,0);
    glActiveTexture(GL_TEXTURE0);
    if(!scene.reported){log_event("Gameplay drew camera and sprite commands without a screen image");scene.reported=1;}
}
