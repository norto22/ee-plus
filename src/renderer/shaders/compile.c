/*
 * The build's HLSL compiler (tools/ci/shaders.py runs it, in Wine): compile.exe <list>
 * Each line of the list: source, entry point, target, output file, then NAME=VALUE macros, with tabs between them.
 * Uses the d3dcompiler_47.dll of the Windows it runs on. The exit code is the number of shaders that failed.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#define COBJMACROS
#include <d3dcompiler.h>

typedef HRESULT (WINAPI *compile_fn)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR,
                                     UINT, UINT, ID3DBlob **, ID3DBlob **);

static char text[1 << 20];

static int one(compile_fn compile, char *line)
{
    char *part[16] = { 0 };
    int n = 0;
    for (char *t = strtok(line, "\t\r\n"); t && n < 16; t = strtok(NULL, "\t\r\n")) part[n++] = t;
    if (!n) return 1;
    if (n < 4) { printf("bad line in the list\n"); return 0; }
    D3D_SHADER_MACRO m[13];
    int nm = 0;
    for (int i = 4; i < n; i++) {
        char *eq = strchr(part[i], '=');
        if (!eq) continue;
        *eq = 0;
        m[nm].Name = part[i]; m[nm++].Definition = eq + 1;
    }
    m[nm].Name = m[nm].Definition = NULL;
    FILE *f = fopen(part[0], "rb");
    if (!f) { printf("%s: cannot be read\n", part[0]); return 0; }
    size_t len = fread(text, 1, sizeof text, f);
    fclose(f);
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr = compile(text, len, part[0], m, NULL, part[1], part[2], D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
    if (FAILED(hr) || !code) {
        printf("%s: %s does not compile (%08lx)\n%s\n", part[0], part[1], (unsigned long)hr, err ? (const char *)ID3D10Blob_GetBufferPointer(err) : "");
        return 0;
    }
    f = fopen(part[3], "wb");
    int ok = f && fwrite(ID3D10Blob_GetBufferPointer(code), 1, ID3D10Blob_GetBufferSize(code), f) == ID3D10Blob_GetBufferSize(code);
    if (f && fclose(f)) ok = 0;
    if (!ok) printf("%s: cannot be written\n", part[3]);
    return ok;
}

int main(int argc, char **argv)
{
    HMODULE d = LoadLibraryA("d3dcompiler_47.dll");
    compile_fn compile = d ? (compile_fn)(void *)GetProcAddress(d, "D3DCompile") : NULL;
    if (!compile || argc != 2) { printf("%s\n", compile ? "usage: compile.exe <list>" : "d3dcompiler_47.dll not found"); return 255; }
    FILE *l = fopen(argv[1], "r");
    if (!l) { printf("%s: cannot be read\n", argv[1]); return 255; }
    static char line[4096];
    int bad = 0;
    while (fgets(line, sizeof line, l)) bad += !one(compile, line);
    fclose(l);
    fflush(stdout);
    return bad > 254 ? 254 : bad;
}
