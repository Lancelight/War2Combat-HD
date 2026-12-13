/* The build cursor and TerrainView use the same 32 pixel grid. A two tile
   margin shows a gap and the tree on its far side, even for a 4 by 4 hall.
   Keep unknown cells distinct from visible ground. Ground here says nothing
   about buildability. Combat owns the red and green placement mask. */
enum { GUIDE_MARGIN=2, GUIDE_SIDE=4+2*GUIDE_MARGIN, GUIDE_TEXTURE_X=32 };
enum { GUIDE_LEFT=1, GUIDE_TOP=2, GUIDE_RIGHT=4, GUIDE_BOTTOM=8 };
typedef struct {
    unsigned char visible,edges,tree,pad;
} GuideCell;
typedef struct {
    GuideCell cells[GUIDE_SIDE][GUIDE_SIDE];
} PlacementGuide;

static int guide_cell(const TerrainView *view,int x,int y){
    if((unsigned)x>=view->cols || (unsigned)y>=view->rows)return 0;
    unsigned i=y*view->cols+x;
    if(view->dim[i] || view->dark[i])return 0;
    int id=art_tile(view->ids[i]);
    if(id<0 || id>=scene.tile_count)return 0;
    return grove_tile(id)?2:1;
}

static int placement_guide(PlacementGuide *guide,const TerrainView *view,const GameplayHud *hud){
    int w=hud->placement.cols,h=hud->placement.rows;
    if(!view->visibility_valid || w<1 || w>4 || h<1 || h>4 || native_tree_height())return 0;
    int x=hud->placement.x-176,y=hud->placement.y-16;
    if(x%32 || y%32)return 0;
    int left=x/32,top=y/32;
    if(left+w<=0 || top+h<=0 || left>=(int)view->cols || top>=(int)view->rows)return 0;
    memset(guide,0,sizeof(*guide));
    int trees=0;
    for(int row=0;row<h+2*GUIDE_MARGIN;row++)for(int col=0;col<w+2*GUIDE_MARGIN;col++){
        int tx=left+col-GUIDE_MARGIN,ty=top+row-GUIDE_MARGIN;
        int kind=guide_cell(view,tx,ty);
        if(!kind)continue;
        GuideCell *cell=&guide->cells[row][col];
        cell->visible=1;
        if(kind!=2)continue;
        cell->tree=1;
        trees++;
        /* Only a known nonforest neighbor makes an exposed edge. */
        if(guide_cell(view,tx-1,ty)==1)cell->edges|=GUIDE_LEFT;
        if(guide_cell(view,tx,ty-1)==1)cell->edges|=GUIDE_TOP;
        if(guide_cell(view,tx+1,ty)==1)cell->edges|=GUIDE_RIGHT;
        if(guide_cell(view,tx,ty+1)==1)cell->edges|=GUIDE_BOTTOM;
    }
    return trees!=0;
}
