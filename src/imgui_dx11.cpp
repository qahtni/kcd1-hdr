// Dear ImGui's own D3D11 backend, unchanged; its two D3DCompile() calls get our ready bytecode.
#define D3DCompile kcdhdr_bytecode
#include "backends/imgui_impl_dx11.cpp"
#undef D3DCompile
#include "shaders_ui.h"
struct Code : ID3DBlob {
    const void *p; SIZE_T n; Code(const void *a, SIZE_T b) : p(a), n(b) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **o) override { *o = nullptr; return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    LPVOID STDMETHODCALLTYPE GetBufferPointer() override { return (LPVOID)p; }
    SIZE_T STDMETHODCALLTYPE GetBufferSize() override { return n; }
};
extern "C" HRESULT WINAPI kcdhdr_bytecode(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR target, UINT, UINT, ID3DBlob **code, ID3DBlob **)
{
    static Code vs(sh_uivs, sizeof sh_uivs), ps(sh_uips, sizeof sh_uips);
    *code = target[0] == 'v' ? &vs : &ps; return S_OK;
}
