"""Build shader model 3 variants of the remaster's shared scene passes."""
from pathlib import Path
import re
import sys

source = Path(__file__).with_name("world-bilinear.glsl").read_text()
source = source[source.index("vec3 ownerColor"):source.rindex("#endif")]
samplers = "Texture CombatPalette FootmanMap FootmanArt FootmanTeam HumanSidebar WorldLand WorldUnits WorldArt WorldMasks OrcSidebar HudFont WorldCharms WakePattern DialogArt DialogMap".split()
constants = "InputSize TextureSize DirectRect DirectAtlas GameplayMinimap GameplayView NativeDialog UnitMapSize DirectCommand WorldReady DialogFaction WorldTime WaterTileset FootmanEnabled ClassicGraphics PausedGrayscale BuildGuide".split()
header = """
#define D3D9_SHADER 1
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mod(x,y) ((x)-(y)*floor((x)/(y)))
#define mix lerp
#define fract frac
#define lessThan(a,b) ((a)<(b))
#define greaterThanEqual(a,b) ((a)>=(b))
#define COMPAT_TEXTURE tex2D
static float4 TEX0;
"""
for reg,name in enumerate(samplers):
    header += f"sampler2D {name} : register(s{reg});\n"
for reg,name in enumerate(constants):
    size = 2 if name in ("InputSize","TextureSize","GameplayView","UnitMapSize") else 4 if name in ("DirectRect","DirectAtlas","GameplayMinimap","NativeDialog","BuildGuide") else 1
    header += f"float{size if size != 1 else ''} {name} : register(c{reg});\n"
source = re.sub(r"^uniform .*?;", "", source, flags=re.M)
# HLSL requires every vector constructor component. A scalar cast broadcasts.
source = re.sub(r"vec([234])\(([-.\w]+)\)", r"((float\1)(\2))", source)
source = source.replace("vec3(dot(art.rgb,vec3(.30,.59,.11)))","((float3)dot(art.rgb,vec3(.30,.59,.11)))")
source = source.replace("vec3(dot(pixel.rgb,vec3(.30,.59,.11)))","((float3)dot(pixel.rgb,vec3(.30,.59,.11)))")
source = source.replace("vec3(mix(.045,.18,clamp(mask*4.0/3.0-1.0/6.0,0.0,1.0)))","((float3)mix(.045,.18,clamp(mask*4.0/3.0-1.0/6.0,0.0,1.0)))")
source = source.replace("vec3(dot(rgb,vec3(.30,.59,.11)))","((float3)dot(rgb,vec3(.30,.59,.11)))")
source = source.replace("void main(){","void render(out float4 FragColor){\nFragColor=0;")
source = re.sub(r"\b(point|linear)\b", r"local_\1",source)
# The legacy texture stores palette indices. Decode before filtering.
header += "float4 indexedColor(float2 uv){float i=floor(tex2D(Texture,uv).r*255.+.5);return tex2D(CombatPalette,float2((i+.5)/256.,.5/256.));}\n"
source=re.sub(r"COMPAT_TEXTURE\((Texture|Source),", "indexedColor(",source)
source += "\nfloat4 main(float2 uv:TEXCOORD0):COLOR0 {TEX0=float4(uv,0,0);float4 color;render(color);return color;}\n"
Path(sys.argv[1]).write_text(header+source)
