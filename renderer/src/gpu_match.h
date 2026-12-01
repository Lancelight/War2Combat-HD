/* One compute dispatch compares candidate sprites. The CPU keeps the original
   draw order and repeats comparisons whose inputs changed after dispatch. */
#define MATCH_CAPACITY 262144
typedef struct {int left,top,offset,shape;} MatchJob;
static struct {
    GLuint program,buffers[5];
    GLint dimensions;
    PFNGLDISPATCHCOMPUTEPROC dispatch;
    PFNGLMEMORYBARRIERPROC barrier;
    PFNGLBINDBUFFERBASEPROC bind_base;
    PFNGLGETBUFFERSUBDATAPROC read;
    PFNGLGETINTEGERVPROC get_integer;
    int era,offsets[MAX_RECORDS],count,collecting,available,dispatched;
    int buckets[MATCH_CAPACITY*2];
    MatchJob jobs[MATCH_CAPACITY];
    int results[MATCH_CAPACITY];
    Byte used[MATCH_CAPACITY];
    Byte *dirty;
    int columns,rows;
} matcher;

static void gpu_match_close(void){
    if(matcher.program)glDeleteProgram(matcher.program);
    if(matcher.buffers[0])glDeleteBuffers(5,matcher.buffers);
    free(matcher.dirty);
    memset(&matcher,0,sizeof(matcher));
}
static void gpu_match_init(void){
    /* Older contexts keep the CPU matcher. */
    const char *version=(const char *)glGetString(GL_VERSION);
    int major=0,minor=0;
    if(!version || sscanf(version,"%d.%d",&major,&minor)!=2 || major*10+minor<43)return;
    matcher.dispatch=(PFNGLDISPATCHCOMPUTEPROC)xwglGetProcAddress("glDispatchCompute");
    matcher.barrier=(PFNGLMEMORYBARRIERPROC)xwglGetProcAddress("glMemoryBarrier");
    matcher.bind_base=(PFNGLBINDBUFFERBASEPROC)xwglGetProcAddress("glBindBufferBase");
    matcher.read=(PFNGLGETBUFFERSUBDATAPROC)xwglGetProcAddress("glGetBufferSubData");
    matcher.get_integer=(PFNGLGETINTEGERVPROC)GetProcAddress(g_oglu_hmodule,"glGetIntegerv");
    if(!matcher.dispatch || !matcher.barrier || !matcher.bind_base || !matcher.read || !matcher.get_integer)return;
    FILE *f=fopen("WorldHD/sprite-match.comp","rb");
    if(!f)return;
    char source[16384];
    int size=(int)fread(source,1,sizeof(source),f);fclose(f);
    if(size==sizeof(source) || !size)return;
    GLuint shader=glCreateShader(GL_COMPUTE_SHADER);
    const char *code=source;
    glShaderSource(shader,1,&code,&size);glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(ok){
        matcher.program=glCreateProgram();
        glAttachShader(matcher.program,shader);glLinkProgram(matcher.program);
        glGetProgramiv(matcher.program,GL_LINK_STATUS,&ok);
    }
    if(!ok){
        char msg[512]={0};
        if(matcher.program)strcpy(msg,"GPU sprite matcher link failed");
        else glGetShaderInfoLog(shader,sizeof(msg),NULL,msg);
        log_event(msg);
    }
    glDeleteShader(shader);
    if(!ok){gpu_match_close();return;}
    matcher.columns=(scene.w+7)/8;matcher.rows=(scene.h+7)/8;
    matcher.dirty=calloc(matcher.columns,matcher.rows);
    if(!matcher.dirty){gpu_match_close();return;}
    matcher.dimensions=glGetUniformLocation(matcher.program,"dimensions");
    glGenBuffers(5,matcher.buffers);matcher.era=-1;
    log_event("GPU sprite matcher ready");
}
static void match_buffer(int slot,size_t bytes,const void *data,GLenum usage){
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,matcher.buffers[slot]);
    glBufferData(GL_SHADER_STORAGE_BUFFER,bytes,data,usage);
}
static int gpu_match_catalog(void){
    if(matcher.era==scene.era)return 1;
    size_t bytes=0;
    for(int i=0;i<scene.count;i++){
        Frame *r=&scene.frame[i];
        matcher.offsets[i]=(int)bytes;
        bytes+=(r->w*r->h+3u)&~3u;
    }
    Byte *pixels=calloc(1,bytes);
    if(!pixels)return 0;
    for(int i=0;i<scene.count;i++){
        Frame *r=&scene.frame[i];
        memcpy(pixels+matcher.offsets[i],r->pixels,r->w*r->h);
    }
    match_buffer(2,bytes,pixels,GL_STATIC_DRAW);free(pixels);
    memset(matcher.buckets,0,sizeof(matcher.buckets));matcher.count=0;
    matcher.era=scene.era;return 1;
}
static unsigned match_slot(const MatchJob *job){
    unsigned hash=(unsigned)job->left*73856093u ^ (unsigned)job->top*19349663u ^
        (unsigned)job->offset*83492791u ^ (unsigned)job->shape*2654435761u;
    return (hash^(hash>>16))%(MATCH_CAPACITY*2);
}
/* Periodically discard placements unused since the previous sweep, so scrolling does
   not fill the dispatch queue with candidates from an earlier viewport. */
static void match_prune(void){
    int next=0;
    memset(matcher.buckets,0,sizeof(matcher.buckets));
    for(int i=0;i<matcher.count;i++){
        if(!matcher.used[i])continue;
        matcher.jobs[next]=matcher.jobs[i];
        unsigned slot=match_slot(&matcher.jobs[next]);
        while(matcher.buckets[slot])slot=(slot+1)%(MATCH_CAPACITY*2);
        matcher.buckets[slot]=++next;
    }
    matcher.count=next;
    memset(matcher.used,0,next);
}
static int match_index(const Link *l,int left,int top){
    Frame *r=&scene.frame[l->frame];
    MatchJob job={left,top,matcher.offsets[l->frame],(int)(r->w|(r->h<<9)|(l->flipped<<18)|((r->kind==2)<<19))};
    unsigned slot=match_slot(&job);
    while(matcher.buckets[slot]){
        int id=matcher.buckets[slot]-1;
        if(!memcmp(&job,&matcher.jobs[id],sizeof(job))){matcher.used[id]=1;return id;}
        slot=(slot+1)%(MATCH_CAPACITY*2);
    }
    if(!matcher.collecting || matcher.count==MATCH_CAPACITY)return -1;
    int id=matcher.count++;matcher.jobs[id]=job;matcher.buckets[slot]=id+1;matcher.used[id]=1;
    return id;
}
/* Only pixels the CPU matcher would exclude invalidate an otherwise
   reusable GPU result. Group these pixels in small cells for cheap queries. */
static void match_cover(int x,int y){
    if(matcher.available)matcher.dirty[(y/8)*matcher.columns+x/8]=1;
}
static int match_region(int left,int top,int right,int bottom){
    for(int y=top/8;y<=(bottom-1)/8;y++){
        const Byte *row=matcher.dirty+y*matcher.columns+left/8;
        if(memchr(row,1,(right-1)/8-left/8+1))return 1;
    }
    return 0;
}
static int match_begin(void){
    matcher.available=0;
    if(!matcher.program || !gpu_match_catalog())return 0;

    memset(matcher.dirty,0,matcher.columns*matcher.rows);
    return 1;
}
static void match_dispatch(const Byte *screen,int pitch){
    if(!(scene.generation%8))match_prune();
    matcher.dispatched=matcher.count;matcher.collecting=1;
    if(!matcher.count || (scene.w&3) || (pitch&3))return;
    GLint previous=0;matcher.get_integer(GL_CURRENT_PROGRAM,&previous);
    match_buffer(0,(size_t)pitch*scene.h,screen,GL_STREAM_DRAW);
    match_buffer(1,(size_t)scene.w*scene.h,scene.fog,GL_STREAM_DRAW);
    match_buffer(3,matcher.count*sizeof(MatchJob),matcher.jobs,GL_STREAM_DRAW);
    match_buffer(4,matcher.count*sizeof(int),NULL,GL_STREAM_READ);
    for(int i=0;i<5;i++)matcher.bind_base(GL_SHADER_STORAGE_BUFFER,i,matcher.buffers[i]);
    glUseProgram(matcher.program);
    GLint dims[]={scene.w,scene.h,pitch,matcher.count};
    glUniform4iv(matcher.dimensions,1,dims);
    matcher.dispatch((matcher.count+63)/64,1,1);
    matcher.barrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    matcher.read(GL_SHADER_STORAGE_BUFFER,0,matcher.count*sizeof(int),matcher.results);
    glUseProgram(previous);
    if(glGetError()==GL_NO_ERROR)matcher.available=1;
    else{log_event("GPU matching unavailable; using CPU");gpu_match_close();}
}
