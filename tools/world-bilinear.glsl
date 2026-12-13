/*
	The following code is licensed under the MIT license: https://gist.github.com/TheRealMJP/bc503b0b87b643d3505d41eab8b332ae
	Ported from code: https://gist.github.com/TheRealMJP/c83b8c0f46b63f3a88a5986f4fa982b1
	Samples a texture with Catmull-Rom filtering, using 9 texture fetches instead of 16.
	See http://vec3.ca/bicubic-filtering-in-fewer-taps/ for more details
	ATENTION: This code only work using LINEAR filter sampling set on Retroarch!
    Modified to use 5 texture fetches
*/

#if defined(VERTEX)

#if __VERSION__ >= 130
#define COMPAT_VARYING out
#define COMPAT_ATTRIBUTE in
#else
#define COMPAT_VARYING varying
#define COMPAT_ATTRIBUTE attribute
#endif

#ifdef GL_ES
#define COMPAT_PRECISION mediump
precision COMPAT_PRECISION float;
#else
#define COMPAT_PRECISION
#endif

COMPAT_ATTRIBUTE vec4 VertexCoord;
COMPAT_ATTRIBUTE vec4 TexCoord;
COMPAT_VARYING vec4 TEX0;

uniform mat4 MVPMatrix;
uniform int DirectPass;
uniform vec4 DirectRect;
uniform vec2 InputSize;

void main()
{
    gl_Position = MVPMatrix * VertexCoord;
    TEX0.xy = TexCoord.xy;
    if(DirectPass==2 || DirectPass==4 || DirectPass==5 || DirectPass==6 || DirectPass==7 || DirectPass==8 || DirectPass==9 || DirectPass==10 || DirectPass==11 || DirectPass==12 || DirectPass==13 || DirectPass==14 || DirectPass==15 || DirectPass==17){
        vec2 corner=VertexCoord.xy*vec2(.5,-.5)+.5;
        vec2 pt=DirectRect.xy+corner*DirectRect.zw;
        gl_Position=vec4(pt/InputSize*vec2(2.,-2.)+vec2(-1.,1.),0.,1.);
        TEX0.xy=corner*DirectRect.zw;
    }
}

#elif defined(FRAGMENT)

#if __VERSION__ >= 130
#define COMPAT_VARYING in
#define COMPAT_TEXTURE texture
out mediump vec4 FragColor;
#else
#define COMPAT_VARYING varying
#define FragColor gl_FragColor
#define COMPAT_TEXTURE texture2D
#endif

#ifdef GL_ES
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
#define COMPAT_PRECISION mediump
#else
#define COMPAT_PRECISION
#endif

uniform COMPAT_PRECISION vec2 TextureSize;
uniform COMPAT_PRECISION vec2 InputSize;
uniform sampler2D Texture;
COMPAT_VARYING vec4 TEX0;


uniform sampler2D WorldLand, WorldUnits, WorldArt, WorldMasks, OrcSidebar;
uniform int WorldReady, DirectPass;
uniform vec4 DirectRect, DirectAtlas;
#ifndef D3D9_SHADER
// Positive z selects another building pose. Negative z animates ground details.
uniform vec4 DirectMotion;
#endif
uniform int DirectCommand;
uniform vec4 GameplayMinimap;
uniform vec2 GameplayView;
uniform vec4 BuildGuide;
uniform vec4 NativeDialog;
uniform int DialogFaction;
uniform sampler2D DialogArt, DialogMap;
uniform float WorldTime;
uniform int WaterTileset;
uniform sampler2D CombatPalette, WakePattern;
vec3 ownerColor(float team, float mask) {
    // Black unit clothing uses charcoal shades independent of the minimap palette.
    if(team==5.0)return vec3(mix(.045,.18,clamp(mask*4.0/3.0-1.0/6.0,0.0,1.0)));
    float light=.33+.78*mask;
    if(team==1.0)return light*vec3(.17,.43,1.0);
    if(team==2.0)return light*vec3(.17,.84,.68);
    if(team==3.0)return light*vec3(.70,.26,.91);
    if(team==4.0)return light*vec3(.99,.55,.12);
    if(team==6.0)return light*vec3(.91,.91,.91);
    if(team==7.0)return light*vec3(.96,.86,.18);
    return light*vec3(.93,.13,.10);
}
// Register the backdrop to Combat's minimap, status panel and command grid.
vec2 sidebarUV(vec2 pos) {
    float x = (pos.x - 60.0) * (51.5 / 56.0) + 55.5;
    float y = pos.y * (149.0 / 155.0);
    if (pos.y >= 155.0)
        y = 149.0 + (pos.y - 155.0) * (173.5 / 181.0);
    if (pos.y >= 336.0)
        y = 322.5 + (pos.y - 336.0) * (46.0 / 48.0);
    return vec2(x, y) / vec2(176.0, 464.0);
}
vec2 worldUV(vec4 entry,vec2 within) {
    float page=entry.b-1.0;
    float flags=mod(entry.a,16.0);
    if(flags>=8.0)within.x=1.0-within.x;
    return (vec2(mod(page,8.0),floor(page/8.0))+(entry.rg+within)/256.0)/8.0;
}
// The Remastered sprite shoreline uses the ship mask's alpha and the
// red distortion channel. Combat packs the ship alpha in WorldMasks.b.
vec4 shipWake(float mask,vec2 screenPos){
    float coverage=smoothstep(.5,1.,min(1.,mask*1.005));
    vec2 mapPixel=GameplayMinimap.yz*32.+screenPos-vec2(176.,16.);
    float distortion=COMPAT_TEXTURE(WakePattern,mapPixel*.05).r*.9;
    float phase=.5+.5*sin(6.2831853*(.2*floor(WorldTime*8.)/8.+distortion));
    float crest=.5+.5*sin(6.2831853*(phase+min(1.,mask*1.005)));
    // Forest, winter, swamp and expansion swamp have separate foam colors.
    vec3 color=vec3(.325,.7,.8);
    if(WaterTileset==1)color.b=.9;
    if(WaterTileset==2)color=vec3(.325,.5,.6);
    if(WaterTileset==3)color=vec3(.42,.44,.32);
    return vec4(color,.3*coverage*smoothstep(.5,1.,crest));
}
vec3 forestWater(vec2 pos){
    vec2 map=pos+GameplayMinimap.yz*32.;
    // Broad water faces, a second wind ripple and breaking tips travel at
    // different speeds. Each sample wraps continuously at the 60 second clock.
    vec2 wind=map*vec2(-1.,1.);
    float t=WorldTime/60.;
    float drift=COMPAT_TEXTURE(WakePattern,wind/384.+vec2(t,0)).b;
    vec2 swellUV=wind/193.+vec2(-t,2.*t)+vec2(.08,-.12)*drift;
    vec4 swell=COMPAT_TEXTURE(WakePattern,swellUV);
    float fine=COMPAT_TEXTURE(WakePattern,wind/81.+vec2(2.*t,3.*t)+swell.b*.10).b;
    // Share the map anchored ocean motion. Winter has colder reflected
    // sky, deep blue troughs and whiter crests against the ice shelves.
    bool polar=WaterTileset==1;
    vec3 water=polar?vec3(.012,.095,.196):vec3(.006,.054,.061);
    water*=.64+1.25*swell.b+.35*fine;
    water+=(polar?vec3(.125,.265,.37):vec3(.17,.23,.21))*smoothstep(.28,.71,swell.b+.17*fine);
    float tips=smoothstep(.10,.73,swell.r)*(.24+.76*smoothstep(.08,.42,drift+fine*.35));
    water+=(polar?vec3(.74,.85,.91):vec3(.75,.80,.65))*tips;

    if(WaterTileset==4)
        water+=vec3(.004,.075,.22)*(.57+swell.b+.28*fine);
#ifndef D3D9_SHADER
    if(WaterTileset==4 && DirectPass==3 && DirectMotion.x>0.){
        // The upper 600 pixels of the Summer detail page hold the sea.
        vec2 flow=fract(wind/364.+vec2(-t,2.*t)+.04*vec2(drift,fine));
        vec2 uv=worldUV(vec4(0.,0.,DirectMotion.x,0.),.12+119.76*flow);
        water=mix(water,COMPAT_TEXTURE(WorldArt,uv).rgb,.31);
    }
#endif
    return water;
}

uniform int ShipCount;
uniform vec4 ShipBox[12], ShipAtlas[12];
uniform float ShipPhase[12];
vec3 shipWater(vec3 sea,vec2 pos){
#ifndef D3D9_SHADER
    for(int i=0;i<12;i++){
        if(i>=ShipCount)break;
        vec4 box=ShipBox[i], meta=ShipAtlas[i];
        vec2 p=(pos-box.xy)/box.zw;
        float t=ShipPhase[i];
        if(t<=0.){
            p.y=(p.y-.86)/.44;
            if(p.y<0. || p.y>1.)continue;
            p.x+=(sin(pos.y*.78+WorldTime*4.)+sin(pos.y*1.61-WorldTime*2.)*.4)*.028;
            p.y=1.-p.y;
        }else{
            p-=vec2(.5,.5+.23*t);
            float a=t*.36;
            p=mat2(cos(a),-sin(a),sin(a),cos(a))*p/(1.-.35*t)+.5;
            p.x+=.026*t*sin(pos.y*.65+WorldTime*3.);
        }
        if(any(lessThan(p,vec2(0.))) || any(greaterThanEqual(p,vec2(1.))))continue;
        if(meta.a>=8.)p.x=1.-p.x;
        vec2 uv=worldUV(vec4(meta.xy,meta.z,0.),p*box.zw);
        vec4 ink=COMPAT_TEXTURE(WorldArt,uv);
        float mask=COMPAT_TEXTURE(WorldMasks,uv).r;
        ink.rgb=mix(ink.rgb,ownerColor(mod(meta.a,8.),mask),smoothstep(.025,.18,mask));
        if(t<=0.)sea=mix(sea,ink.rgb*vec3(.54,.65,.70),ink.a*.44*p.y);
        else{
            float submerged=smoothstep(.98-1.3*t,1.13-1.3*t,p.y+.2*(p.x-.5));
            sea=mix(sea,ink.rgb*mix(vec3(1.),vec3(.10,.30,.34),submerged),ink.a*(1.-.5*submerged)*(1.-t*t));
        }
    }

#endif
    return sea;
}

// Continue the packed distance field past a coastal tile. Sample the facing
// edge of the actual adjacent map cell, never its physical atlas neighbor.
float shoreDistance(vec2 tile,vec2 local,vec2 stepTile,float edge){
    vec2 nextTile=tile+stepTile;
    if(edge>=9. || any(lessThan(nextTile,vec2(0.))) || any(greaterThanEqual(nextTile,GameplayView)))return 1.;
    vec2 cell=floor(COMPAT_TEXTURE(WorldLand,(nextTile+.5)/InputSize).rg*255.+.5);
    if(cell.g<1.)return 1.;
    vec2 base=32.*vec2(mod(cell.r,8.),floor(cell.r/8.));
    vec2 sampleAt=clamp(local-32.*stepTile,vec2(.101),vec2(31.899));
    vec2 uv=worldUV(vec4(base,cell.g,0.),sampleAt);
    float alpha=COMPAT_TEXTURE(WorldArt,uv).a;
    return (alpha>.952?.016:alpha)+edge*(7.25/255.);
}

vec4 worldLayer(vec4 entry,vec2 within,bool terrain) {
    // WATER_ORIGINAL. The RGB is the stock painting. Forest alpha stores
    // shore distances even on Original pages, never transparency or waves.
    bool original=WaterTileset<0;
    float flags=mod(entry.a,16.0);
    vec2 uv=worldUV(entry,within);
    if(flags>=8.0)within.x=1.0-within.x;
    // Clamp the mask at each terrain sample as well as the colour.
    // Otherwise bilinear filtering picks up water in the next atlas cell.
    if(terrain && (original || WaterTileset==1 || WaterTileset==4))uv+=(clamp(within,vec2(.101),vec2(.899))-within)/2048.;
    vec2 masks=COMPAT_TEXTURE(WorldMasks,uv).rg;
    // Keep water movement within the current native texel and its page.
    vec2 ripple=vec2(sin(WorldTime*2.5+entry.g*.45),cos(WorldTime*2.0+entry.r*.47));
    vec2 warped=clamp(within+ripple*.32*masks.g,vec2(.101),vec2(.899));
    vec2 sampleUV=uv+(warped-within)/2048.0;
    if(original || (terrain && (WaterTileset==1 || WaterTileset==4)))sampleUV=uv;
    vec4 art=COMPAT_TEXTURE(WorldArt,sampleUV);
    // Coastal masks also cover dry banks. Restrict the pass to blue water ink.
    float waterInk=art.b-max(art.r,art.g);
    if(terrain && original){
        art.a=1.;
    }else if(terrain && art.a<.952){
        // The packed forest alpha marks the coast. Use it only for coverage
        // at the land edge; every fully wet pixel uses the same ocean material.
        // Winter stores open water coverage, excluding frost and moving foam.
        float wet=WaterTileset==1?smoothstep(.02,.92,art.a):smoothstep(4./255.,9./255.,art.a);
        if(wet>0.){
            vec2 pos=TEX0.xy*TextureSize;
            vec3 sea=forestWater(pos);
            if(WaterTileset==4){
                // Forest alpha stores distance to dry pixels in native texels.
                float distanceToLand=art.a;
                if(DirectPass==3){
                    vec2 grid=pos-vec2(176.,16.);
                    vec2 tile=floor(grid/32.),local=mod(grid,32.);
                    vec2 edge=min(local,32.-local);
                    vec2 side=sign(local-16.);
                    distanceToLand=min(distanceToLand,shoreDistance(tile,local,vec2(side.x,0.),edge.x));
                    distanceToLand=min(distanceToLand,shoreDistance(tile,local,vec2(0.,side.y),edge.y));
                }
                float nearBank=1.-smoothstep(.035,.255,distanceToLand);
                sea+=nearBank*vec3(.025,.245,.15);
                wet=smoothstep(.018,.066,art.a);
            }
            art.rgb=mix(art.rgb,shipWater(sea,pos),wet);
        }
        art.a=1.;
    }else if(terrain && masks.g>0.0 && waterInk>.035){
        // Terrain slots and tiles start on a 32 texel grid. This phase joins
        // across tile edges and stays with the map as the camera moves.
        vec2 waveUV=(entry.rg+within)/32.0+vec2(-1.0,1.0)*(WorldTime/10.0);
        float crest=smoothstep(.045,.67,COMPAT_TEXTURE(WakePattern,waveUV).r);
        float light=dot(art.rgb,vec3(.2126,.7152,.0722));
        vec3 water=vec3(.008,.024,.032)+light*vec3(.22,.66,.72);
        water+=vec3(.20,.29,.28)*crest;
        // Preserve bright ice and painted shore foam at the waterline.
        // The original Iceland mask includes the entire ice shelf at
        // partial intensity. Only the high end denotes liquid water.
        float liquid=WaterTileset==1?smoothstep(.66,.94,masks.g):smoothstep(.02,.085,masks.g);
        float wet=liquid*smoothstep(.035,.11,waterInk)
                 *(1.0-smoothstep(.34,.75,light));
        art.rgb=mix(art.rgb,shipWater(water,TEX0.xy*TextureSize),wet);
    }
    art.rgb=mix(art.rgb,ownerColor(mod(flags,8.0),masks.r),smoothstep(.025,.18,masks.r));
    return art;
}

uniform sampler2D HudFont, WorldCharms;
vec3 drawCharm(vec4 charm,vec2 pos,vec3 background){
    if(charm.b<.5)return background;
    vec4 art=worldLayer(charm,fract(pos),false);
    return mix(background,art.rgb,art.a);
}
uniform sampler2D HumanSidebar;
uniform sampler2D FootmanArt, FootmanTeam, FootmanMap;
uniform int FootmanEnabled, ClassicGraphics;
// compatibility #defines
#define Source Texture
#define vTexCoord TEX0.xy

#define SourceSize vec4(TextureSize, 1.0 / TextureSize) //either TextureSize or InputSize

uniform int PausedGrayscale;
uniform vec2 UnitMapSize;
vec2 unitMapSize(){
    return UnitMapSize.y>0.0?UnitMapSize:InputSize;
}
vec4 commandTexel(float index){
    vec2 size=unitMapSize();
    vec2 point=vec2(mod(index,size.x),InputSize.y+floor(index/size.x));
    return floor(COMPAT_TEXTURE(WorldUnits,(point+0.5)/size)*255.0+0.5);
}
vec4 unitPlacement(vec4 owner,vec2 pixel){
    if(owner.b!=246.0)return owner;
    float command=owner.r+256.0*owner.g;
    vec4 origin=commandTexel(2.0*command);
    vec4 atlas=commandTexel(2.0*command+1.0);
    vec2 xy=origin.rb+256.0*origin.ga;
    xy-=65536.0*step(vec2(32768.0),xy);
    vec2 local=pixel-xy;
    if(mod(owner.a,16.0)>=8.0)local.x=atlas.a-local.x;
    return vec4(atlas.rg+local,atlas.b,owner.a);
}
void drawScene(out vec4 pixel)
{
    vec2 pos = TEX0.xy * TextureSize;
    if(ClassicGraphics!=0){pixel=COMPAT_TEXTURE(Texture,(floor(pos)+.5)/TextureSize);return;}
    vec4 entry = floor(COMPAT_TEXTURE(FootmanMap,(floor(pos)+0.5)/InputSize)*255.0+0.5);
    if(WorldReady!=0 && FootmanEnabled!=0){
        vec4 glyph=floor(COMPAT_TEXTURE(WorldUnits,(floor(pos)+.5)/unitMapSize())*255.0+.5);
        if(glyph.b==248.0){
            vec3 top=COMPAT_TEXTURE(CombatPalette,vec2(glyph.r+.5,.5)/256.0).rgb;
            vec3 bottom=COMPAT_TEXTURE(CombatPalette,vec2(glyph.g+.5,.5)/256.0).rgb;
            pixel=vec4(.25*(top+bottom),1.0);return;
        }
        if(glyph.b==247.0 || glyph.b==249.0 || glyph.b==251.0){
            float index=glyph.b==251.0?250.0:glyph.r;
            pixel=vec4(COMPAT_TEXTURE(CombatPalette,vec2(index+.5,.5)/256.0).rgb,1.0);return;
        }
        if(glyph.b==253.0){
            vec2 uv=sidebarUV(pos);
            pixel=glyph.a>.5?COMPAT_TEXTURE(OrcSidebar,uv):COMPAT_TEXTURE(HumanSidebar,uv);
            return;
        }
        if(glyph.b==254.0){
            float bg=floor(glyph.a*.5);
            vec3 back;
            if(bg==0.0)back=COMPAT_TEXTURE(HumanSidebar,sidebarUV(pos)).rgb;
            else if(bg==1.0)back=COMPAT_TEXTURE(OrcSidebar,sidebarUV(pos)).rgb;
            else if(bg==2.0 || bg==5.0){
                float index=floor(COMPAT_TEXTURE(WorldLand,(floor(pos)+.5)/InputSize).r*255.0+.5);
                back=COMPAT_TEXTURE(CombatPalette,vec2(index+.5,.5)/256.0).rgb;
            }
            else if(floor(pos.y)==319.0)back=vec3(0.0);
            else back=COMPAT_TEXTURE(CombatPalette,vec2(bg==3.0?186.5:99.5,.5)/256.0).rgb;
            vec2 ink=COMPAT_TEXTURE(HudFont,(glyph.rg+fract(pos))/256.0).rg;
            vec3 face=mod(glyph.a,2.0)>.5?vec3(.96,.88,.13):vec3(.99,.98,.94);
            back=mix(back,vec3(.035),ink.g);
            pixel=vec4(mix(back,face,ink.r),1.0);return;
        }
    }
    if (entry.r==255.0 && FootmanEnabled!=0) {
        // Match the top, minimap, status panel and command panel to Combat's controls.
        vec2 hudUV=sidebarUV(pos);
        pixel=vec4(COMPAT_TEXTURE(HumanSidebar,hudUV).rgb,1.0);
        return;
    }
    // Resolve fallback terrain once. Both sprite paths share this sample,
    // keeping the legacy pixel shader within its register budget.
    vec4 land=vec4(0.);
    vec3 ground=COMPAT_TEXTURE(Texture,TEX0.xy).rgb;
    if(WorldReady!=0 && FootmanEnabled!=0){
        land=floor(COMPAT_TEXTURE(WorldLand,(floor(pos)+.5)/InputSize)*255.0+.5);
        if(land.b>0.0)ground=worldLayer(land,fract(pos),true).rgb;
    }
    if (FootmanEnabled != 0 && entry.r > 0.0 && entry.r < 255.0) {
        float variant = entry.r-1.0;
        float frame = floor(variant*0.5);
        vec2 within = entry.gb+fract(pos);
        if (mod(variant,2.0)>0.5) within.x=72.0-within.x;
        vec2 atlasUV=(vec2(mod(frame,8.0),floor(frame/8.0))+within/72.0)/8.0;
        vec4 art=COMPAT_TEXTURE(FootmanArt,atlasUV);
        float mask=COMPAT_TEXTURE(FootmanTeam,atlasUV).r;
        vec3 rgb=mix(art.rgb,ownerColor(entry.a,mask),smoothstep(.025,.18,mask));
        vec3 composite=mix(ground,rgb,art.a);
        if(WorldReady!=0){
            vec4 charm=floor(COMPAT_TEXTURE(WorldCharms,(floor(pos)+.5)/InputSize)*255.0+.5);
            composite=drawCharm(charm,pos,composite);
        }
        pixel=vec4(composite,1.0);
        return;
    }
    if (WorldReady!=0 && FootmanEnabled!=0) {
        vec2 address=(floor(pos)+.5)/InputSize;
        vec4 unit=unitPlacement(floor(COMPAT_TEXTURE(WorldUnits,(floor(pos)+.5)/unitMapSize())*255.0+.5),floor(pos));
        if(unit.b==255.0){pixel=vec4(COMPAT_TEXTURE(OrcSidebar,sidebarUV(pos)).rgb,1.0);return;}
        vec4 charm=floor(COMPAT_TEXTURE(WorldCharms,address)*255.0+.5);
        if(unit.b==251.0 || unit.b==252.0){
            float index=unit.b==251.0?250.0:unit.r;
            vec3 native=COMPAT_TEXTURE(CombatPalette,vec2(index+.5,.5)/256.0).rgb;
            pixel=vec4(drawCharm(charm,pos,native),1.0);return;
        }
        if(charm.b>0.0 || unit.b>0.0 || (land.b>0.0 && (land.a==0.0 || land.a==16.0))) {
            vec3 back=COMPAT_TEXTURE(Texture,TEX0.xy).rgb;
            bool fire=mod(floor(charm.a/64.0),2.0)>0.5;
            // The native framebuffer already contains the opaque classic funnel here.
            bool whirlwindInk=mod(floor(charm.a/16.0),4.0)>2.5;
            if(land.b>0.0 && (!fire || whirlwindInk || unit.b>0.0 || land.a<128.0))back=ground;
            if(unit.b>0.0){
                vec2 uv=worldUV(unit,fract(pos));
                float wake=mod(floor(unit.a/64.0),2.0)>.5?COMPAT_TEXTURE(WorldMasks,uv).b:0.0;
                if(WaterTileset>=0 && wake>.49){
                    vec4 foam=shipWake(wake,pos);
                    back=mix(back,foam.rgb,foam.a);
                }
                vec4 front=worldLayer(unit,fract(pos),false);
                back=mix(back,front.rgb,front.a);
            }
            pixel=vec4(drawCharm(charm,pos,back),1.0);
            return;
        }
    }
    // We're going to sample a a 4x4 grid of texels surrounding the target UV coordinate. We'll do this by rounding
    // down the sample location to get the exact center of our "starting" texel. The starting texel will be at
    // location [1, 1] in the grid, where [0, 0] is the top left corner.
    vec2 samplePos = vTexCoord * SourceSize.xy;
    vec2 texPos1 = floor(samplePos - 0.5) + 0.5;

    // Compute the fractional offset from our starting texel to our original sample location, which we'll
    // feed into the Catmull-Rom spline function to get our filter weights.
    vec2 f = samplePos - texPos1;

    // Compute the Catmull-Rom weights using the fractional offset that we calculated earlier.
    // These equations are pre-expanded based on our knowledge of where the texels will be located,
    // which lets us avoid having to evaluate a piece-wise function.
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);

    // Work out weighting factors and sampling offsets that will let us use bilinear filtering to
    // simultaneously evaluate the middle 2 samples from the 4x4 grid.
    vec2 w12 = w1 + w2;
    vec2 offset12 = w2 / (w1 + w2);

    // Compute the final UV coordinates we'll use for sampling the texture
    vec2 texPos0  = texPos1 - 1.;
    vec2 texPos3  = texPos1 + 2.;
    vec2 texPos12 = texPos1 + offset12;

    texPos0  *= SourceSize.zw;
    texPos3  *= SourceSize.zw;
    texPos12 *= SourceSize.zw;

    float wtm = w12.x * w0.y;
    float wml = w0.x * w12.y;
    float wmm = w12.x * w12.y;
    float wmr = w3.x * w12.y;
    float wbm = w12.x * w3.y;

    vec3 result = vec3(0.0f);

    result += COMPAT_TEXTURE(Source, vec2(texPos12.x, texPos0.y)).rgb * wtm;
    result += COMPAT_TEXTURE(Source, vec2(texPos0.x, texPos12.y)).rgb * wml;
    result += COMPAT_TEXTURE(Source, vec2(texPos12.x, texPos12.y)).rgb * wmm;
    result += COMPAT_TEXTURE(Source, vec2(texPos3.x, texPos12.y)).rgb * wmr;
    result += COMPAT_TEXTURE(Source, vec2(texPos12.x, texPos3.y)).rgb * wbm;

    pixel = vec4(result * (1./(wtm+wml+wmm+wmr+wbm)), 1.0);
}
bool gameplayMask(float mask,vec2 local){
    if(mask<.5)return false;
    if(mask>15.5)return true;
    float bit=local.y*32.+local.x;
    vec2 addr=vec2(floor(bit/32.),GameplayView.y+mask);
    vec4 bytes=floor(COMPAT_TEXTURE(WorldLand,(addr+.5)/InputSize)*255.+.5);
    float lane=mod(floor(bit/8.),4.);
    float byteValue=lane<1.?bytes.r:lane<2.?bytes.g:lane<3.?bytes.b:bytes.a;
    return mod(floor(byteValue/exp2(mod(bit,8.))),2.)>.5;
}
// Interpolate coverage and covered color together so transparent texels
// never darken outlines. Both poses already carry their owner colors.
vec4 blendPoses(vec4 a,vec4 b,float f){
    float alpha=mix(a.a,b.a,f);
    return vec4(mix(a.rgb*a.a,b.rgb*b.a,f)/max(.00001,alpha),alpha);
}

// Distance outside the actual build rectangle in native map pixels.
float buildGap(vec2 pt){
    vec2 beyond=abs(pt-BuildGuide.xy-.5*BuildGuide.zw)-.5*BuildGuide.zw;
    return max(beyond.x,beyond.y);
}

// Draw only the exposed forest boundary. Keep the gold ticks on the tree
// side of the edge so the neighboring ground and footprint stay clear.
vec4 guideInk(vec2 pt){
    vec2 tile=floor(TEX0.xy/32.);
    float edges=floor(COMPAT_TEXTURE(WorldLand,(DirectAtlas.xy+tile+.5)/InputSize).g*255.+.5);
    if(edges<.5)discard;
    vec2 local=mod(TEX0.xy,32.);
    vec2 sides=min(local,32.-local);
    vec4 bits=mod(floor(edges/vec4(1.,2.,4.,8.)),2.);
    vec4 dist=vec4(local,32.-local)+64.*(1.-bits);
    float side=min(dist.x,dist.z),cap=min(dist.y,dist.w);
    float rim=min(side,cap);
    float tick=1.-smoothstep(.52,.90,side<cap?sides.y:sides.x);
    float width=1.05+tick*1.45;
    if(rim>=width+1.)discard;
    float fade=1.-smoothstep(32.,64.,buildGap(pt));
    vec3 shade=vec3(.065,.048,.022);
    float gold=1.-smoothstep(width-.20,width+.15,rim);
    return vec4(mix(shade,vec3(1.,.79,.29),gold),.95*fade*(1.-smoothstep(width+.32,width+1.,rim)));
}

void main(){
    if(DirectPass==13){
        vec2 edge=min(TEX0.xy,DirectRect.zw-TEX0.xy);
        float border=min(edge.x,edge.y);
        float index=TEX0.y<DirectRect.w*.5?98.:101.;
        if(TEX0.x-3.<floor((DirectRect.z-6.)*DirectAtlas.x))index=149.;
        if(border<3.)index=194.;
        if(border>=1. && border<2.)index=TEX0.y<2.?197.:195.;
        FragColor=vec4(COMPAT_TEXTURE(CombatPalette,vec2(index+.5,.5)/256.).rgb,1.);
        return;
    }
    if(DirectPass==12){
        vec2 pt=DirectRect.xy+TEX0.xy;
        if(any(lessThan(pt,vec2(176.,16.))) || any(greaterThanEqual(pt,InputSize-16.)))discard;
        if(DirectAtlas.w>.5){FragColor=guideInk(pt);return;}
        if(mod(floor(TEX0.x)+floor(TEX0.y),2.)<1.)discard;
        FragColor=vec4(COMPAT_TEXTURE(CombatPalette,vec2(DirectAtlas.x+.5,.5)/256.).rgb,.8);return;
    }
    if(DirectPass==11){
        vec2 edge=min(TEX0.xy,DirectRect.zw-TEX0.xy);
        float border=min(edge.x,edge.y);
        vec3 fill=TEX0.x-2.<(DirectRect.z-4.)*DirectAtlas.x?vec3(52.,112.,164.):vec3(52.);
        FragColor=vec4((border<1.?vec3(245.,241.,233.):border<2.?vec3(0.):fill)/255.,1.);
        return;
    }
    if(DirectPass==10){
        vec2 uv=clamp(TEX0.xy/DirectRect.zw*DirectAtlas.zw,vec2(.5),DirectAtlas.zw-.5);
        FragColor=COMPAT_TEXTURE(DialogArt,(DirectAtlas.xy+uv)/2048.);return;
    }
    if(DirectPass==9){
        vec2 edge=min(TEX0.xy,DirectRect.zw-TEX0.xy);
        vec3 hp=DirectAtlas.x>.66?vec3(.16,.64,.02):DirectAtlas.x>.33?vec3(.95,.7,.02):vec3(.86,.03,.02);
        FragColor=vec4(min(edge.x,edge.y)<1.?vec3(.02):TEX0.x<DirectRect.z*DirectAtlas.x?hp:vec3(.25),1.);
        return;
    }
    if(DirectPass==8){
        vec2 uv=TEX0.xy/DirectRect.zw;
        vec2 coords=DirectAtlas.y>.5?vec2(DirectAtlas.x*1024.+uv.x*1024.,1024.+uv.y*128.):vec2(DirectAtlas.x+uv.x,uv.y)*1024.;
        FragColor=COMPAT_TEXTURE(DialogArt,coords/2048.);return;
    }
    if(DirectPass==7 || DirectPass==14){
        vec2 pt=DirectRect.xy+TEX0.xy;
        if(any(lessThan(pt,vec2(176.,16.))) || any(greaterThanEqual(pt,InputSize-16.)))discard;
        vec2 edge=min(TEX0.xy,DirectRect.zw-TEX0.xy);
        if(min(edge.x,edge.y)>=1.)discard;
        FragColor=DirectPass==14?vec4(COMPAT_TEXTURE(CombatPalette,vec2(DirectAtlas.x+.5,.5)/256.).rgb,1.):vec4(0.,1.,0.,1.);
        return;
    }
    if(DirectPass==6 || DirectPass==15 || DirectPass==17){
        vec2 local=TEX0.xy;
        if(DirectPass==17){
            vec2 opposite=DirectRect.zw-local;
            float lightEdge=min(local.x,local.y), shadeEdge=min(opposite.x,opposite.y);
            float edge=min(lightEdge,shadeEdge);
            if(edge<2.){
                float silver=edge<.5?.12:(lightEdge<shadeEdge?.81:.38);
                FragColor=vec4(vec3(silver),1.);
                return;
            }
            if(DirectAtlas.w>=16. && edge<3.){
                FragColor=vec4(0.,1.,0.,1.);
                return;
            }
            local-=2.;
        }
        if(DirectPass==15){
            vec2 farEdge=DirectRect.zw-local;
            float edge=min(min(local.x,local.y),min(farEdge.x,farEdge.y));
            if(edge<2.){
                float index=edge<1.?0.:min(local.x,local.y)<2.?246.:248.;
                FragColor=vec4(COMPAT_TEXTURE(CombatPalette,vec2(index+.5,.5)/256.).rgb,1.);
                return;
            }
            local-=2.;
        }
        FragColor=worldLayer(vec4(DirectAtlas.xy+floor(local),DirectAtlas.zw),fract(local),false);
        return;
    }
    if(DirectPass==5){
        vec2 ink=COMPAT_TEXTURE(HudFont,(DirectAtlas.xy+TEX0.xy)/256.).rg;
        float alpha=ink.r+(1.-ink.r)*ink.g;
        vec3 face=DirectAtlas.z>1.5?vec3(1.,.06,.02):DirectAtlas.z>.5?vec3(1.):vec3(.99,.83,.14);
        vec3 rgb=mix(vec3(.035),face,ink.r/max(alpha,.0001));
        FragColor=vec4(rgb,alpha);return;
    }
    if(DirectPass==3 || DirectPass==4){
        vec2 pt=DirectPass==3?TEX0.xy*TextureSize:DirectRect.xy+TEX0.xy;
        vec2 grid=pt-vec2(176.,16.);
        if(any(lessThan(grid,vec2(0.))) || any(greaterThanEqual(pt,InputSize-16.))){
            if(DirectPass==4)discard;
            if(GameplayMinimap.x>0. && all(greaterThanEqual(pt,vec2(24.,24.))) &&
               all(lessThan(pt,vec2(152.,152.)))){
                vec2 cell=floor(pt-24.);
                vec4 sampleMap=COMPAT_TEXTURE(WorldCharms,(cell+.5)/InputSize);
                vec3 color=sampleMap.a>.5?COMPAT_TEXTURE(CombatPalette,vec2(floor(sampleMap.r*255.+.5)+.5,.5)/256.).rgb:sampleMap.rgb;
                FragColor=vec4(color,1.);
                return;
            }
            if(pt.x>=InputSize.x-16. || (pt.y>=InputSize.y-16. && pt.x>=176.)){
                vec2 pixel=floor(pt);
                vec2 uv=pt.x>=InputSize.x-16.
                    ?vec2(pixel.x-16.+16.*float(DirectCommand),pixel.y)
                    :vec2(pixel.x-176.,160.+16.*float(DirectCommand)+pixel.y-(InputSize.y-16.));
                FragColor=vec4(COMPAT_TEXTURE(WorldCharms,(uv+.5)/InputSize).rgb,1.);return;
            }
            if(pt.y<16. && pt.x>=176. && pt.x<InputSize.x-16.){
                float column=floor(pt.x)-176.;
                if(column>=320.)column=pt.x>=InputSize.x-176.?floor(pt.x)-(InputSize.x-464.):288.+mod(column,32.);
                vec2 uv=vec2(column,128.+16.*float(DirectCommand)+floor(pt.y));
                float index=floor(COMPAT_TEXTURE(WorldCharms,(uv+.5)/InputSize).r*255.+.5);
                FragColor=vec4(COMPAT_TEXTURE(CombatPalette,vec2(index+.5,.5)/256.).rgb,1.);return;
            }
            if(pt.x<176. && pt.y>=0.){
                vec2 uv=sidebarUV(pt);
                if(pt.y>=480.)uv=sidebarUV(vec2(pt.x,175.+mod(pt.y-480.,112.)));
                else if(pt.y>=336.)uv.y=(322.5+(pt.y-336.)*(141.5/144.))/464.;
                FragColor=DirectCommand==1?COMPAT_TEXTURE(OrcSidebar,uv):COMPAT_TEXTURE(HumanSidebar,uv);
            }else FragColor=vec4(0.,0.,0.,1.);
            return;
        }
        vec2 tile=floor(grid/32.),local=mod(floor(grid),32.);
        if(any(greaterThanEqual(tile,GameplayView))){
            if(DirectPass==4)discard;
            FragColor=vec4(0.,0.,0.,1.);return;
        }
        vec4 cell=floor(COMPAT_TEXTURE(WorldLand,(tile+.5)/InputSize)*255.+.5);
        float masks=cell.b+256.*cell.a;
        bool dim=gameplayMask(mod(masks,32.),local);
        if(cell.g<1. || (dim && gameplayMask(floor(masks/32.),local))){
            if(DirectPass==4)discard;
            FragColor=vec4(0.,0.,0.,1.);return;
        }
        vec4 art;
        if(DirectPass==3){
            vec2 origin=32.*vec2(mod(cell.r,8.),floor(cell.r/8.));
            art=worldLayer(vec4(origin+local,cell.g,0.),fract(pt),true);
            art.a=1.;
        }else if(DirectAtlas.w<0.){
            // Follow the crown between Blender poses before blending needles.
            // The root and its shadow stay fixed. Sample within each cell.
            float wind=-1.-DirectAtlas.w;
            float f=fract(wind);
            vec2 base=DirectAtlas.xy;
            vec2 nextPose=base.x>=192.?vec2(0.,base.y+64.):base+vec2(48.,0.);
            // Bend from the root. Use the continuous phase across all four
            // poses so the crown keeps moving when the atlas cell changes.
            float height=clamp((45.-TEX0.y)/39.,0.,1.);
            float bend=height*height;
            vec2 localFir=TEX0.xy+vec2(2.85,.22)*(wind-1.5)*bend;
            vec2 delta=vec2(-.86,-.11)*bend;
            vec2 limit=vec2(47.88,63.88);
            vec2 posA=clamp(localFir-delta*f,vec2(.12),limit);
            vec2 posB=clamp(localFir+delta*(1.-f),vec2(.12),limit);
            vec4 firA=COMPAT_TEXTURE(WorldArt,worldUV(vec4(base,DirectAtlas.z,0.),posA));
            vec4 firB=COMPAT_TEXTURE(WorldArt,worldUV(vec4(nextPose,DirectAtlas.z,0.),posB));
            art=blendPoses(firA,firB,f);
            // Only the moving, visible crown has this branch. Keep the tree
            // rooted, and soften overhangs nearest the proposed building.
            if(BuildGuide.z>0. && !dim){
                vec2 root=floor((DirectRect.xy+vec2(24.,45.)-vec2(176.,16.))/32.);
                vec2 outside=abs(grid-32.*root-16.)-16.;
                float overhang=smoothstep(-3.,4.,max(outside.x,outside.y));
                art.a*=1.-.76*overhang*(1.-smoothstep(12.,60.,buildGap(pt)));
            }
#ifndef D3D9_SHADER
        }else if(DirectMotion.z<0.){
            vec2 pos=TEX0.xy;
            if(DirectMotion.z== -1.){
                // Match the painted blades' phase (0.022 radians per HD pixel).
                float angle=pos.x*.11;
                float sway=dot(DirectMotion.xy,vec2(cos(angle),sin(angle)));
                pos.x-=.27*max(0.,18.2-pos.y)*sway;
            }else{
                // Fold the two wings about the body in the center of the card.
                pos.x=16.1+(pos.x-16.1)*DirectMotion.x;
            }
            vec2 uv=worldUV(vec4(DirectAtlas.xyz,0.),clamp(pos,vec2(.11),vec2(31.89)));
            art=COMPAT_TEXTURE(WorldArt,uv);
#endif
        }else{
            vec2 uv=floor(TEX0.xy);
            if(mod(DirectAtlas.a,16.)>=8.)uv.x=DirectRect.z-1.-uv.x;
            vec4 entry=vec4(DirectAtlas.xy+uv,DirectAtlas.zw);
            art=worldLayer(entry,fract(TEX0.xy),false);
#ifndef D3D9_SHADER
            if(DirectMotion.z>0.){
                vec4 nextEntry=vec4(DirectMotion.xy+uv,DirectMotion.z,DirectAtlas.w);
                vec4 nextArt=worldLayer(nextEntry,fract(TEX0.xy),false);
                art=blendPoses(art,nextArt,DirectMotion.w);
            }
#endif
            if(WaterTileset>=0 && DirectAtlas.a>=64.){
                vec2 atlasUV=worldUV(entry,fract(TEX0.xy));
                float mask=COMPAT_TEXTURE(WorldMasks,atlasUV).b;
                if(mask>.49){
                    vec4 foam=shipWake(mask,pt);
                    float exposed=(1.-art.a)*foam.a;
                    art.rgb=(art.rgb*art.a+foam.rgb*exposed)/max(.00001,art.a+exposed);
                    art.a+=exposed;
                }
            }
        }
#ifndef D3D9_SHADER
        // Both native coast tiles and cutout bank overlays use map UVs.
        if(WaterTileset==4 && DirectMotion.x>0. && (DirectPass==3 || DirectMotion.w<0.)){
            float soil=smoothstep(.03,.13,art.r-art.g)*smoothstep(.01,.12,art.g-art.b);
            if(soil>0.){
                vec2 mapUV=fract((pt+GameplayMinimap.yz*32.)/147.);
                vec2 dirt=worldUV(vec4(124.,0.,DirectMotion.x,0.),.12+119.76*mapUV);
                art.rgb=mix(art.rgb,COMPAT_TEXTURE(WorldArt,dirt).rgb,soil*.48);
            }
        }
#endif
        if(dim)art.rgb*=.5;
        if(PausedGrayscale!=0)art.rgb=vec3(dot(art.rgb,vec3(.30,.59,.11)));
        FragColor=art;return;
    }
    if(DirectPass==2){
        vec2 pt=DirectRect.xy+TEX0.xy;
        if(any(lessThan(pt,vec2(176.,16.))) || any(greaterThanEqual(pt,InputSize-16.)))discard;
        vec2 pixel=floor(pt);
        vec4 owner=floor(COMPAT_TEXTURE(WorldUnits,(pixel+.5)/unitMapSize())*255.+.5);
        if(owner.b!=246. || owner.r+256.*owner.g!=float(DirectCommand))discard;
        vec2 address=(pixel+.5)/InputSize;
        vec4 land=floor(COMPAT_TEXTURE(WorldLand,address)*255.+.5);
        if(land.b<1. || mod(floor(owner.a/64.),2.)>.5 || COMPAT_TEXTURE(WorldCharms,address).b>0.)discard;
        vec2 local=floor(TEX0.xy);
        if(DirectAtlas.a>=8.)local.x=DirectRect.z-1.-local.x;
        vec4 art=worldLayer(vec4(DirectAtlas.xy+local,DirectAtlas.zw),fract(TEX0.xy),false);
        vec3 rgb=mix(worldLayer(land,fract(pt),true).rgb,art.rgb,art.a);
        if(mod(floor(land.a/16.),2.)>.5)rgb*=.5;
        if(PausedGrayscale!=0)rgb=vec3(dot(rgb,vec3(.30,.59,.11)));
        FragColor=vec4(rgb,1.);
        return;
    }
    vec2 pos=floor(TEX0.xy*TextureSize);
    if(DirectPass==1 && ClassicGraphics==0 && all(greaterThanEqual(pos,vec2(176.,16.))) &&
       all(lessThan(pos,InputSize-16.))){
        vec2 address=(pos+.5)/InputSize;
        vec4 owner=floor(COMPAT_TEXTURE(WorldUnits,(pos+.5)/unitMapSize())*255.+.5);
        if(owner.b==246. && mod(floor(owner.a/64.),2.)<.5 &&
           COMPAT_TEXTURE(WorldLand,address).b>0. && COMPAT_TEXTURE(WorldCharms,address).b==0.){
            FragColor=vec4(0.,0.,0.,1.);
            return;
        }
    }
    if(WorldReady!=0 && ClassicGraphics==0 && all(greaterThanEqual(pos,NativeDialog.xy)) &&
       all(lessThan(pos,NativeDialog.xy+NativeDialog.zw))){
        vec2 local=pos-NativeDialog.xy;
        vec2 within=fract(TEX0.xy*TextureSize);
        vec3 rgb=COMPAT_TEXTURE(Texture,(pos+.5)/TextureSize).rgb;
        if(DialogFaction>0){
            vec2 address=(local+.5)/vec2(384.0,704.0);
            vec4 cell=floor(COMPAT_TEXTURE(DialogMap,address)*255.0+.5);
            float column=float(DialogFaction-1)*1024.0;
            if(cell.a==1.0 || cell.a>=5.0){
                vec2 uv=clamp((local+within)/NativeDialog.zw*1024.0,vec2(.5),vec2(1023.5));
                rgb=COMPAT_TEXTURE(DialogArt,(vec2(column,0.0)+uv)/2048.0).rgb;
            }else if(cell.a>=2.0){
                vec2 uv=clamp((cell.rg+within)/vec2(cell.b,28.0)*vec2(1024.0,128.0),vec2(.5),vec2(1023.5,127.5));
                rgb=COMPAT_TEXTURE(DialogArt,(vec2(column,1024.0+(cell.a-2.0)*128.0)+uv)/2048.0).rgb;
            }
            if(cell.a>=5.0){
                vec2 uv=clamp((cell.rg+within)/vec2(cell.b,17.0)*vec2(256.0,64.0),vec2(.5),vec2(255.5,63.5));
                vec2 offset=vec2(1536.0+column*.25,1408.0+(cell.a-5.0)*64.0);
                vec4 widget=COMPAT_TEXTURE(DialogArt,(offset+uv)/2048.0);
                rgb=mix(rgb,widget.rgb,widget.a);
            }
            vec4 glyph=floor(COMPAT_TEXTURE(DialogMap,address+vec2(0.0,.5))*255.0+.5);
            if(glyph.b==254.0){
                vec2 ink=glyph.a>=12.0?COMPAT_TEXTURE(HudFont,(glyph.rg+within)/256.0).rg:COMPAT_TEXTURE(DialogArt,(vec2(0.0,1408.0)+(glyph.rg+within)*6.0)/2048.0).rg;
                rgb=mix(mix(rgb,vec3(.035),ink.g),mod(glyph.a,2.0)>.5?vec3(.99,.83,.14):vec3(.99,.98,.94),ink.r);
            }
        }
        FragColor=vec4(rgb,1.0);
        return;
    }
    if(DirectPass==16)discard;
    vec4 pixel;
    drawScene(pixel);
    if(WorldReady!=0 && FootmanEnabled!=0 && ClassicGraphics==0){
        vec2 address=(floor(TEX0.xy*TextureSize)+.5)/InputSize;
        float flags=floor(COMPAT_TEXTURE(WorldLand,address).a*255.0+.5);
        if(mod(floor(flags/16.0),2.0)>0.5 && floor(TEX0.x*TextureSize.x)>=176.0 &&
           floor(TEX0.y*TextureSize.y)>=16.0 && floor(TEX0.y*TextureSize.y)<InputSize.y-16.0)
            pixel.rgb*=.5;
    }
    if(PausedGrayscale!=0 && ClassicGraphics==0)
        pixel.rgb=vec3(dot(pixel.rgb,vec3(.30,.59,.11)));
    FragColor=pixel;
}
#endif
