/* Compile the HLSL emitted by build_d3d9_shaders.py once at build time. */
#define COBJMACROS
#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>

int wmain(int argc, wchar_t **argv)
{
    if (argc != 3) return 2;
    ID3DBlob *shaders[18] = {0};
    for (int pass = 0; pass < 18; ++pass) {
        /* Pass 1 belongs to the older framebuffer sprite experiment. D3D9
           gameplay submits the camera and each sprite through passes 3 and 4. */
        if (pass == 1) continue;
        char value[8];
        snprintf(value, sizeof(value), "%d", pass);
        D3D_SHADER_MACRO defines[] = {{"DirectPass", value}, {NULL, NULL}};
        ID3DBlob *messages = NULL;
        HRESULT result = D3DCompileFromFile(argv[1], defines, NULL, "main", "ps_3_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &shaders[pass], &messages);
        if (messages) {
            if (FAILED(result)) fprintf(stderr, "Pass %d: %s\n", pass, (char *)ID3D10Blob_GetBufferPointer(messages));
            ID3D10Blob_Release(messages);
        }
        if (FAILED(result)) return 1;
    }
    FILE *out = _wfopen(argv[2], L"wb");
    if (!out) return 1;
    fprintf(out, "/* Shader model 3 bytecode for Combat scene draws. */\n");
    for (int pass = 0; pass < 18; ++pass) {
        if (!shaders[pass]) continue;
        DWORD *words = ID3D10Blob_GetBufferPointer(shaders[pass]);
        size_t count = ID3D10Blob_GetBufferSize(shaders[pass]) / sizeof(*words);
        fprintf(out, "static const DWORD shader%d[]={\n", pass);
        for (size_t i = 0; i < count; ++i) {
            if (i % 8 == 0) fputs("    ", out);
            fprintf(out, "0x%08lx,", (unsigned long)words[i]);
            if (i % 8 == 7 || i + 1 == count) fputc('\n', out);
        }
        fputs("};\n", out);
        ID3D10Blob_Release(shaders[pass]);
    }
    fputs("static const DWORD *const scene_shaders[]={", out);
    for (int pass = 0; pass < 18; ++pass)
        fprintf(out, "%sshader%d", pass ? "," : "", pass == 1 ? 0 : pass);
    fputs("};\n", out);
    return fclose(out) == 0 ? 0 : 1;
}
