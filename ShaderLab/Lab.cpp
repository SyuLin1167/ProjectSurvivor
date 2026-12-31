#define NOMINMAX
#include <DxLib.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <array>
#include <string>
#include <cstring>

namespace
{
    // Common.hlsli の b8。16バイトごとに一行、サイズは余白込みのピクセル数。
    struct alignas(16) Constants
    {
        float width, height, du, dv;
        float seconds, strength, padding[2];
        float color[4];
    };
    static_assert(sizeof(Constants) == 48 && offsetof(Constants, color) == 32);

    constexpr const char* Names[] = {"Square", "Circle", "Donut", "Cross", "Guard", "Caravan"};
    constexpr const char* Practice = "Shaders/PracticePS.hlsl";

    // ハンドルはメインループより長く、DxLib_End より短く保持する。
    struct Lab
    {
        int ps = -1, buffer = -1;
        std::array<int, 6> images{-1,-1,-1,-1,-1,-1};
        std::string current, error;
        int revision = 0, image = 0, background = 0, zoom = 2;
        bool enabled = true;
        const LONGLONG start = GetNowHiPerformanceCount();

        ~Lab()
        {
            if (ps >= 0) DeleteShader(ps);
            if (buffer >= 0) DeleteShaderConstantBuffer(buffer);
            for (int handle : images) if (handle >= 0) DeleteGraph(handle);
        }

        // コンパイルとDxLibへの登録が両方成功した場合だけ旧ハンドルを手放す。
        bool Reload(const char* path)
        {
            Microsoft::WRL::ComPtr<ID3DBlob> code, diagnostic;
            error.clear();
            const auto result = D3DCompileFromFile(std::filesystem::path(path).c_str(), nullptr,
                D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "ps_4_0",
                D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &diagnostic);
            if (diagnostic) std::cerr << static_cast<char*>(diagnostic->GetBufferPointer()) << std::endl;
            if (FAILED(result))
            {
                error = diagnostic ? static_cast<char*>(diagnostic->GetBufferPointer()) : "Cannot open file";
                const auto pos = error.find_last_of("\\/", error.find('('));
                if (pos != std::string::npos) error.erase(0, pos + 1);
                return false;
            }

            const int bytes = static_cast<int>(code->GetBufferSize());
            const int next = LoadPixelShaderFromMem(code->GetBufferPointer(), bytes);
            if (next < 0)
            {
                error = "DxLib shader load failed";
                return false;
            }
            if (ps >= 0) DeleteShader(ps);
            ps = next;
            current = path;
            ++revision;
            return true;
        }

        bool Init()
        {
            buffer = CreateShaderConstantBuffer(sizeof(Constants));
            if (buffer < 0 || !Reload("Shaders/DefaultPS.hlsl"))
                return false;
            Reload(Practice);
            for (size_t i = 0; i < images.size(); ++i)
            {
                const auto file = std::string("Textures/") + Names[i] + ".png";
                images[i] = LoadGraph(file.c_str());
                if (images[i] < 0) { error = file; return false; }
            }
            return true;
        }

        // 右ペインだけに適用し、HUDを描く前に通常描画へ戻す。
        bool Apply(int x, int y, int w, int h, const Constants& data)
        {
            auto* dst = GetBufferShaderConstantBuffer(buffer);
            if (!dst) return false;
            std::memcpy(dst, &data, sizeof(data));
            VERTEX2DSHADER quad[4]{};
            for (int i = 0; i < 4; ++i)
            {
                auto& v = quad[i];
                v.u = float(i % 2);
                v.v = float(i / 2);
                v.pos = VGet(x + w * v.u, y + h * v.v, 0);
                v.rhw = 1;
                v.dif = GetColorU8(255,255,255,255);
            }
            const unsigned short indices[] = {0,1,2,2,1,3};
            const bool ok = UpdateShaderConstantBuffer(buffer) == 0
                && SetShaderConstantBuffer(buffer, DX_SHADERTYPE_PIXEL, 8) == 0
                && SetUseTextureToShader(0, images[image]) == 0
                && SetUsePixelShader(ps) == 0
                && DrawPolygonIndexed2DToShader(quad, 4, indices, 2) == 0;
            SetUsePixelShader(-1);
            SetUseTextureToShader(0, -1);
            SetShaderConstantBuffer(-1, DX_SHADERTYPE_PIXEL, 8);
            return ok;
        }

        bool Draw()
        {
            int width = 0, height = 0;
            GetGraphSize(images[image], &width, &height);
            const Constants data{float(width),float(height),1.f/width,1.f/height,
                (GetNowHiPerformanceCount() - start) / 1000000.f,1.f,{}, {1.f,0.7f,0.2f,1.f}};
            const int scale = zoom + 1;
            const int w = width * scale, h = height * scale;
            const int x = 300 - w/2, y = 290 - h/2;
            constexpr unsigned backgrounds[] = {0x21334a,0xf3eee4,0x000000,0x724977};
            ClearDrawScreen();
            DrawBox(0,0,1200,800,0x101824,TRUE);
            for (int left : {20,620}) DrawBox(left,68,left+560,512,backgrounds[background],TRUE);
            SetDrawMode(DX_DRAWMODE_NEAREST);
            SetDrawBlendMode(DX_BLENDMODE_ALPHA,255);
            DrawExtendGraph(x,y,x+w,y+h,images[image],TRUE);
            if (enabled)
            {
                if (!Apply(x+600,y,w,h,data)) return false;
            }
            else DrawExtendGraph(x+600,y,x+w+600,y+h,images[image],TRUE);
            SetDrawBlendMode(DX_BLENDMODE_NOBLEND,255);
            constexpr unsigned mint = 0x61ebcb, white = 0xf0f6ff;
            DrawString(24,24,"01   ORIGINAL",white);
            DrawString(624,24,enabled ? "02   SHADER APPLIED" : "02   BYPASS",mint);
            DrawFormatString(24,538,white,"%s.png    %d x %d px     Texel  %.7f / %.7f     %dx  NEAREST",
                Names[image],width,height,data.du,data.dv,scale);
            DrawFormatString(24,578,mint,"ACTIVE   %s    /    revision %d",current.c_str(),revision);
            DrawString(24,616,error.empty()?"BUILD OK":"Compile failed  /  keeping last good shader",error.empty()?mint:0xff977d);
            if (!error.empty()) DrawString(24,650,error.substr(0,105).c_str(),0xffb7a6);
            DrawString(24,710,"F5  Reload     F6  Shader on/off     F7  Background     F8  Zoom",white);
            DrawString(24,752,"Left / Right  Image     Esc  Exit     |     Full diagnostics in console",white);
            return true;
        }
    };

    // 本人の練習ファイルは書き換えず、Compiled 内の試験用コピーだけで失敗と復旧を再現する。
    int Verify(Lab& lab)
    {
        constexpr auto test = "Compiled/Probe.hlsl";
        constexpr auto source = R"(#include "../Shaders/Common.hlsli"
float4 main(PixelInput input) : SV_Target
{
    float4 pixel = Source.Sample(PointSampler, input.UV);
    if (TextureSize.x == 96 && abs(TexelSize.y * 96 - 1) < 0.001 && Time >= 0)
        pixel.rgb = EffectColor.rgb * EffectStrength;
    return pixel;
})";
        const auto center = [] { return GetPixel(900,290); };
        if (!lab.Reload("Shaders/DefaultPS.hlsl") || !lab.Draw()) return 2;
        const auto original = GetPixel(300,290);
        if (center() != original || center() == GetPixel(780,180)) return 3;
        std::ofstream(test) << source;
        if (!lab.Reload(test) || !lab.Draw()) return 4;
        const auto changed = center();
        if (changed == original || ((changed & 0xffffff) != 0xffb233 && (changed & 0xffffff) != 0xffb333))
            return 5;
        SaveDrawScreenToPNG(0,0,1200,800,"Compiled/probe.png");
        std::ofstream(test) << "float4 main() : SV_Target { return ; }\n";
        const int old = lab.ps;
        if (lab.Reload(test) || lab.ps != old || lab.error.empty() || !lab.Draw() || center() != changed)
            return 6;
        SaveDrawScreenToPNG(0,0,1200,800,"Compiled/error.png");
        std::ofstream(test) << source;
        if (!lab.Reload(test) || !lab.Draw() || center() != changed) return 7;
        lab.enabled = false;
        if (!lab.Draw() || center() != original) return 8;
        lab.enabled = true;
        for (int i = 0; i < 30; ++i)
        {
            lab.image = i % 6;
            if (ProcessMessage() != 0 || !lab.Reload("Shaders/DefaultPS.hlsl") || !lab.Draw()) return 9;
            if (i < 6)
            {
                const auto name = std::string("Compiled/") + Names[i] + ".png";
                SaveDrawScreenToPNG(0,0,1200,800,name.c_str());
            }
            ScreenFlip();
        }
        if (lab.Reload(Practice) && lab.Draw())
            SaveDrawScreenToPNG(0,0,1200,800,"Compiled/check.png");
        std::cout << "PASS: constants, failure, recovery, bypass, 30 reloads\n";
        return 0;
    }

    int Run(bool check)
    {
        Lab lab;
        if (!lab.Init()) { std::cerr << lab.error; return 1; }
        SetFontSize(20);
        SetTextureAddressMode(DX_TEXADDRESS_CLAMP);
        std::array<char,256> previous{}, keys{};
        if (check) return Verify(lab);
        while (ProcessMessage() == 0 && !CheckHitKey(KEY_INPUT_ESCAPE))
        {
            GetHitKeyStateAll(keys.data());
            auto press = [&](int k) { return keys[k] && !previous[k]; };
            if (press(KEY_INPUT_F5)) lab.Reload(Practice);
            if (press(KEY_INPUT_F6)) lab.enabled = !lab.enabled;
            if (press(KEY_INPUT_F7)) lab.background = (lab.background + 1) % 4;
            if (press(KEY_INPUT_F8)) lab.zoom = (lab.zoom + 1) % 3;
            if (press(KEY_INPUT_LEFT)) lab.image = (lab.image + 5) % 6;
            if (press(KEY_INPUT_RIGHT)) lab.image = (lab.image + 1) % 6;
            previous = keys;
            if (!lab.Draw()) return 2;

            ScreenFlip();
        }
        return 0;
    }
}

int main(int argc, char** argv)
{
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr,path,32768);
    std::filesystem::current_path(std::filesystem::path(path).parent_path().parent_path());
    const bool check = argc == 2 && std::string(argv[1]) == "--check";
    ChangeWindowMode(TRUE);
    SetUseDirect3DVersion(DX_DIRECT3D_11);
    SetGraphMode(1200,800,32);
    SetMainWindowText("ProjectSurvivor  /  Shader Lab");
    SetAlwaysRunFlag(TRUE);
    if (check) SetWindowVisibleFlag(FALSE);
    if (DxLib_Init() < 0) return 1;
    SetDrawScreen(DX_SCREEN_BACK);
    const int result = Run(check);
    DxLib_End();
    return result;
}
