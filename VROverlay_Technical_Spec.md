# VROverlay  ハイパフォーマンス VR デスクトップオーバーレイ 技術仕様書

---

## 1. プロジェクト概要

| 項目 | 内容 |
|------|------|
| ソフトウェア名 | VROverlay |
| ターゲット OS | Windows 11 22H2 以降 (Build 22621+) |
| アーキテクチャ | x86-64 (AVX-512 必須, Hybrid CPU 対応) |
| VR ランタイム | SteamVR (OpenVR SDK 2.x) |
| 出力形式 | 単一ネイティブ PE バイナリ (.exe)、依存 DLL なし (静的リンク) |
| 設計方針 | 後方互換性ゼロ最大パフォーマンスGPU 中心ゼロコピーパイプライン |

---

## 2. 技術スタック

### 2.1 コア言語コンパイラ

```
言語     : C++23 (/std:c++latest, MSVC 2022 17.10+)
アセンブラ: NASM 2.16+ (ホットパス専用インラインアセンブリは不使用、外部 .asm)
ビルド   : CMake 3.29 + Ninja
リンカ   : MSVC link.exe /LTCG:INCREMENTAL /OPT:REF,ICF /SUBSYSTEM:WINDOWS
最適化   : /O2 /arch:AVX512 /fp:fast /GL /DNDEBUG
```

### 2.2 GPUグラフィクス

```
API          : Direct3D 12 Ultimate (DirectX 12 Agility SDK 1.714+)
シェーダーモデル: SM 6.6 (HLSL, DXC コンパイラ)
メモリ管理   : D3D12MA (D3D12 Memory Allocator 2.x)
機能レベル   : D3D_FEATURE_LEVEL_12_2 (Sampler Feedback, Mesh Shader 必須)
```

### 2.3 VR

```
SDK     : OpenVR SDK 2.x (openvr.h, 静的リンク)
オーバーレイ: IVROverlay インターフェース
入力    : IVRInput (wrist flip 検出)
```

### 2.4 Windows 11 専用 API

```
- DXGI Desktop Duplication API (IDXGIOutputDuplication)
- Windows.Graphics.Capture (WGC)  ウィンドウ単位キャプチャ
- CallNtPowerInformation (バッテリー情報、WMI 不使用)
- GetSystemTimePreciseAsFileTime (高精度時刻)
- SetThreadPriority / SetThreadAffinityMask (P-core ピン)
- SetProcessInformation(ProcessPowerThrottling)  電力制御無効化
- DirectStorage (将来の設定ロード用、現バージョンでは任意)
- ID3D12Device10 (Enhanced Barriers 使用)
```

---

## 3. モジュール構成

```
VROverlay/
 main.cpp                  # エントリポイント、システムトレイ、メッセージループ
 CaptureEngine/
    DXGICapture.cpp/.h    # IDXGIOutputDuplication ラッパー
    WGCCapture.cpp/.h     # Windows.Graphics.Capture ラッパー
    CaptureRouter.cpp/.h  # 全画面/ウィンドウ切り替えロジック
 GPU/
    D3D12Device.cpp/.h    # デバイス初期化、コマンドキュー管理
    ResourcePool.cpp/.h   # D3D12MA ラッパー、リングバッファ
    TransparencyCS.hlsl   # 透過処理コンピュートシェーダー
    WristHUD.mesh.hlsl    # Wrist HUD メッシュシェーダー
    OverlayPS.hlsl        # オーバーレイピクセルシェーダー
 OpenVRBridge/
    VROverlayManager.cpp/.h  # IVROverlay ラッパー
    VRInputMonitor.cpp/.h    # wrist flip 入力
 SystemMonitor/
    BatteryPoller.cpp/.h  # CallNtPowerInformation ポーリング
    ClockReader.cpp/.h    # GetSystemTimePreciseAsFileTime
    SIMDFormatter.asm     # NASM: 時刻/数値  UTF-16 高速変換
 Config/
    ConfigManager.cpp/.h  # INI パーサー (std::string_view ベース)
 UI/
     SystemTray.cpp/.h     # Win32 最小トレイアイコン + コンテキストメニュー
```

---

## 4. GPUパイプライン詳細

### 4.1 ゼロコピーキャプチャパイプライン

```
[デスクトップ GDI/D3D11 フロントバッファ]
        
         AcquireNextFrame()  IDXGIResource1
         QueryInterface(ID3D12Resource)  クロスAPIハンドル共有
        
[D3D12 Shared Texture (DXGI_FORMAT_B8G8R8A8_UNORM)]
          CPU 読み戻しゼロ
          Enhanced Barrier: DIRECT_QUEUE  COMPUTE_QUEUE
        
[Async Compute Queue]
  TransparencyCS.hlsl:
    - Bindless SRV (ソース texture)
    - Bindless UAV (出力 texture)
    - alpha = config.opacity (push constant)
    - pre-multiplied alpha 演算 (FMA 命令)
    - 32x32 threadgroup, wave intrinsics (WaveGetLaneCount)
        
        
[D3D12 Shared Texture  OpenVR]
  IVROverlay::SetOverlayTexture({
    eType: TextureType_DirectX12,
    handle: { pResource, pQueue }
  })
        
        
[SteamVR Compositor]
```

**要点**: CPU はフレームパスに一切介在しない。テクスチャハンドルのみが受け渡される。

### 4.2 透過コンピュートシェーダー (TransparencyCS.hlsl)

```hlsl
// SM 6.6 Bindless
[[vk::binding(0)]] Texture2D<float4>    g_SrcTextures[] : register(t0, space0);
[[vk::binding(1)]] RWTexture2D<float4>  g_DstTextures[] : register(u0, space1);

struct PushConstants {
    uint srcIdx;
    uint dstIdx;
    float alpha;
    uint _pad;
};
ConstantBuffer<PushConstants> g_PC : register(b0);

[numthreads(32, 32, 1)]
void CSMain(uint3 DTid : SV_DispatchThreadID) {
    uint2 coord = DTid.xy;
    float4 src = g_SrcTextures[g_PC.srcIdx][coord];
    // Pre-multiplied alpha: GPU FMA 1命令
    float a = src.a * g_PC.alpha;
    g_DstTextures[g_PC.dstIdx][coord] = float4(src.rgb * a, a);
}
```

### 4.3 Wrist HUD メッシュシェーダー

Wrist HUD の矩形パネルは固定ジオメトリのため、頂点バッファを持たない。  
Mesh Shader で直接 2 トライアングル (1 quad) を生成し、ラスタライズする。

```hlsl
// WristHUD.mesh.hlsl (SM 6.6 Amplification + Mesh Shader)
[outputtopology("triangle")]
[numthreads(1, 1, 1)]
void MeshMain(
    out indices  uint3 tris[2],
    out vertices MSVertex verts[4])
{
    SetMeshOutputCounts(4, 2);
    // NDC quad (-1,-1)  (1,1)  HMD overlay座標系へ変換
    // Push Constant で width/height/position を受け取る
    ...
    tris[0] = uint3(0,1,2);
    tris[1] = uint3(2,1,3);
}
```

---

## 5. CaptureEngine 詳細

### 5.1 全画面キャプチャ (DXGI Desktop Duplication)

```cpp
// 更新あり時のみ処理するポーリングループ
// キャプチャスレッド: P-core ピン、THREAD_PRIORITY_TIME_CRITICAL
void CaptureThread() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    SetThreadAffinityMask(GetCurrentThread(), p_core_mask); // CPUセット検出後に設定

    ComPtr<IDXGIOutputDuplication> dup;
    // ... 初期化省略

    DXGI_OUTDUPL_FRAME_INFO fi{};
    ComPtr<IDXGIResource1> res;

    while (running) {
        HRESULT hr = dup->AcquireNextFrame(16, &fi, &res);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
        if (FAILED(hr)) { /* 再初期化 */ continue; }

        // D3D12 ハンドルへのゼロコピー変換
        ComPtr<ID3D12Resource> tex;
        res->QueryInterface(IID_PPV_ARGS(&tex));

        // Compute Queue へエンキュー (ロックフリーリングバッファ経由)
        frame_ring.push({ tex, fi.LastPresentTime });
        dup->ReleaseFrame();
    }
}
```

### 5.2 ウィンドウ単位キャプチャ (WGC)

WGC は Windows.Graphics.Capture.GraphicsCaptureSession を使用。  
IDirect3DDevice (WinRT interop) 経由で D3D12 テクスチャとして取得。

```cpp
// WinRT interop: IDirect3DDxgiInterfaceAccess  ID3D12Resource
auto frame = frame_pool.TryGetNextFrame();
if (frame) {
    auto surface = frame.Surface();
    auto access = surface.as<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    ComPtr<IDXGIResource> dxgiRes;
    access->GetInterface(IID_PPV_ARGS(&dxgiRes));
    // ... D3D12 共有ハンドルへ変換
}
```

---

## 6. OpenVRBridge 詳細

### 6.1 デスクトップウィンドウオーバーレイ

```cpp
struct DesktopOverlay {
    vr::VROverlayHandle_t handle;
    float opacity;          // 0.0f - 1.0f (SetOverlayAlpha)
    float width_meters;     // SetOverlayWidthInMeters
    vr::HmdMatrix34_t transform; // SetOverlayTransformAbsolute
};

// テクスチャ設定 (ゼロコピー D3D12)
vr::D3D12TextureData_t texData {
    .m_pResource = d3d12_texture.Get(),
    .m_pCommandQueue = compute_queue.Get(),
    .m_nNodeMask = 0
};
vr::Texture_t vrTex {
    .handle = &texData,
    .eType = vr::TextureType_DirectX12,
    .eColorSpace = vr::ColorSpace_Auto
};
vr::VROverlay()->SetOverlayTexture(handle, &vrTex);
vr::VROverlay()->SetOverlayAlpha(handle, overlay.opacity);
```

### 6.2 Wrist HUD オーバーレイ

```cpp
// 左コントローラー相対座標で配置
vr::HmdMatrix34_t wristTransform = {
    { {1,0,0, -0.05f},   // x: 手首の少し外側
      {0,1,0,  0.0f},    // y: 高さ
      {0,0,1,  0.05f} }  // z: 少し手前
};
vr::VROverlay()->SetOverlayTransformTrackedDeviceRelative(
    wrist_handle,
    vr::k_unTrackedDeviceIndex_Hmd, // 左コントローラーIDは動的取得
    &wristTransform
);

// IVRInput で wrist flip を検出 (手のひらを上に向けた時に表示)
vr::InputPoseActionData_t poseData;
vr::VRInput()->GetPoseActionDataForNextFrame(
    action_hand_left, vr::TrackingUniverseStanding,
    &poseData, sizeof(poseData), vr::k_ulInvalidInputValueHandle
);
// Y軸の向きで flip 判定  ShowOverlay / HideOverlay
```

---

## 7. SystemMonitor 詳細

### 7.1 バッテリー取得 (WMI不使用)

```cpp
// ntdll.dll の CallNtPowerInformation を直接呼び出し
// WMI より 100倍以上高速
using NtPowerInfoFn = NTSTATUS(WINAPI*)(
    POWER_INFORMATION_LEVEL, PVOID, ULONG, PVOID, ULONG);
auto NtPowerInfo = (NtPowerInfoFn)GetProcAddress(
    GetModuleHandleW(L"ntdll.dll"), "NtPowerInformation");

SYSTEM_BATTERY_STATE sbs{};
NtPowerInfo(SystemBatteryState, nullptr, 0, &sbs, sizeof(sbs));
// sbs.BatteryPresent, sbs.RemainingCapacity, sbs.MaxCapacity
float battery_pct = (float)sbs.RemainingCapacity / sbs.MaxCapacity * 100.0f;
```

### 7.2 高精度時刻

```cpp
FILETIME ft;
GetSystemTimePreciseAsFileTime(&ft);  // 100ns精度、RDTSC不使用 (スレッドセーフ)
//  SYSTEMTIME へ変換後、NASM SIMDFormatter で文字列化
```

### 7.3 NASM AVX-512 文字列フォーマッタ (SIMDFormatter.asm)

```nasm
; 時刻 HH:MM を UTF-16LE バッファへ書き出し
; 引数: rcx = hour (0-23), rdx = minute (0-59), r8 = output WCHAR* buf
global FormatTimeHHMM_AVX512
FormatTimeHHMM_AVX512:
    ; 数値  2桁 ASCII (AVX-512 VPERMB + VPMULLW で並列処理)
    movzx   eax, cl           ; hour
    mov     r9d, 0x346A       ; Magic: floor(x/10) via multiply-shift
    imul    eax, r9d
    shr     eax, 16           ; eax = hour/10
    ; ... テンズの位ワンズの位を並列抽出し UTF-16LE として書き出し
    ; "HH:MM" = 5 WCHAR = 10 bytes  VMOVDQU64 で一括書き込み
    ret
```

---

## 8. スレッドモデル

| スレッド | CPU 割り当て | 優先度 | 役割 |
|----------|-------------|--------|------|
| CaptureThread | P-core (固定) | TIME_CRITICAL | DXGI/WGC フレーム取得 |
| RenderThread | P-core (固定) | HIGHEST | D3D12 コマンド記録Submit |
| OpenVRThread | P-core | ABOVE_NORMAL | VR イベントポーリングテクスチャ送信 |
| MonitorThread | E-core | NORMAL | 時刻バッテリー 10Hz ポーリング |
| MainThread | 任意 | NORMAL | システムトレイ Win32 メッセージループ |

### P-core 検出 (Windows 11 CPU Sets)

```cpp
// Intel Hybrid: PROCESSOR_RELATIONSHIP で効率コア/パフォーマンスコアを識別
DWORD bufsize = 0;
GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bufsize);
std::vector<BYTE> buf(bufsize);
auto info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data());
GetLogicalProcessorInformationEx(RelationProcessorCore, info, &bufsize);
// EfficiencyClass == 0  P-core, == 1  E-core
ULONG_PTR p_core_mask = 0;
// ... マスク構築  SetThreadAffinityMask
```

---

## 9. ロックフリーリングバッファ

キャプチャスレッドとレンダースレッド間のフレーム受け渡しに使用。  
`std::atomic` + `memory_order_release/acquire` のみ。ミューテックスゼロ。

```cpp
template<typename T, size_t N>  // N = 2^k (電力2の制約)
struct alignas(64) LockFreeRingBuffer {
    static_assert((N & (N-1)) == 0);
    std::array<T, N> slots;
    alignas(64) std::atomic<uint64_t> write_pos{0};
    alignas(64) std::atomic<uint64_t> read_pos{0};

    bool push(T val) noexcept {
        auto wp = write_pos.load(std::memory_order_relaxed);
        if (wp - read_pos.load(std::memory_order_acquire) >= N) return false;
        slots[wp & (N-1)] = std::move(val);
        write_pos.store(wp + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& val) noexcept {
        auto rp = read_pos.load(std::memory_order_relaxed);
        if (write_pos.load(std::memory_order_acquire) == rp) return false;
        val = std::move(slots[rp & (N-1)]);
        read_pos.store(rp + 1, std::memory_order_release);
        return true;
    }
};
```

---

## 10. D3D12 メモリ管理

- `D3D12MA::Allocator` (GPUOpen D3D12 Memory Allocator) 使用
- テクスチャプール: 解像度ごとに固定サイズのスロットを事前確保 (フレームごとの alloc/free ゼロ)
- Upload Heap: MapPersistent() で常時マップ、CPU 書き込みは memcpy_s (AVX-512 non-temporal store)

```cpp
// 起動時に解像度に応じたテクスチャプールを事前確保
for (int i = 0; i < FRAME_LATENCY; i++) {
    D3D12MA::ALLOCATION_DESC allocDesc{ .HeapType = D3D12_HEAP_TYPE_DEFAULT };
    D3D12_RESOURCE_DESC texDesc = CD3DX12_RESOURCE_DESC::Tex2D(
        DXGI_FORMAT_B8G8R8A8_UNORM, width, height, 1, 1,
        1, 0, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    allocator->CreateResource(&allocDesc, &texDesc,
        D3D12_RESOURCE_STATE_COMMON, nullptr,
        &frame_allocs[i], IID_PPV_ARGS(&frame_textures[i]));
}
```

---

## 11. 透過率設定

各デスクトップウィンドウオーバーレイは個別に透過率を持つ。

```cpp
struct OverlayConfig {
    float opacity = 1.0f;   // 0.0 (完全透明) ～ 1.0 (不透明)
    // ... 位置サイズ等
};

// 設定変更時: GPU パイプラインと OpenVR の両方を更新
void SetOverlayOpacity(DesktopOverlay& ov, float alpha) {
    ov.config.opacity = std::clamp(alpha, 0.0f, 1.0f);
    // Compute Shader の push constant を更新 (次フレームから反映)
    ov.dirty_alpha = true;
    // OpenVR 側も設定 (compositor 側でのブレンドに使用)
    vr::VROverlay()->SetOverlayAlpha(ov.handle, alpha);
}
```

---

## 12. Wrist HUD 表示内容

| 要素 | 取得方法 | 更新頻度 |
|------|---------|---------|
| 現在時刻 | GetSystemTimePreciseAsFileTime | 1Hz (秒更新) |
| バッテリー残量 | CallNtPowerInformation | 0.2Hz (5秒) |
| 充電状態 | SYSTEM_BATTERY_STATE.Charging | 0.2Hz |
| VR デスクトップ一覧 | 内部オーバーレイリスト | イベント駆動 |
| 各種設定 | ConfigManager | ユーザー操作時 |

Wrist HUD のレンダリングは Mesh Shader で描画。フォントは CPU 側でビットマップアトラスとして  
起動時に D3D12 テクスチャへアップロード (Fira Code / Segoe UI Variable のサブセット)。  
文字列描画は事前ベイクしたグリフ座標をプッシュ定数経由で Mesh Shader に渡す。

---

## 13. 設定ファイル仕様 (INI)

```ini
[general]
launch_minimized = true
start_with_steamvr = true

[overlays]
count = 2

[overlay.0]
name = MainDesktop
monitor_index = 0
width_meters = 1.5
opacity = 0.85
pos_x = 0.0
pos_y = 1.5
pos_z = -1.5

[overlay.1]
name = BrowserWindow
capture_mode = wgc
window_title = Firefox
width_meters = 1.2
opacity = 0.90

[wrist_hud]
enabled = true
width_meters = 0.18
show_battery = true
show_time = true
show_overlay_list = true
flip_to_show = true
```

---

## 14. ビルド設定

### CMakeLists.txt 要点

```cmake
cmake_minimum_required(VERSION 3.29)
project(VROverlay CXX ASM_NASM)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")  # /MT 静的リンク

add_compile_options(
    /O2 /GL /arch:AVX512 /fp:fast /GR- /EHsc
    /W4 /WX /permissive-
    /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE
    /DNTDDI_VERSION=NTDDI_WIN11_GE  # Windows 11 API のみ
    /D_WIN32_WINNT=0x0A00
)

add_link_options(/LTCG /OPT:REF,ICF /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup)

# NASM
set(CMAKE_ASM_NASM_FLAGS "-f win64 -DWIN64")

target_link_libraries(VROverlay PRIVATE
    d3d12 dxgi dxguid d3dcompiler
    openvr_api      # 静的
    D3D12MemAlloc   # 静的
    runtimeobject   # WinRT interop
    ntdll           # NtPowerInformation
)
```

---

## 15. パフォーマンス目標値

| 指標 | 目標値 | 備考 |
|------|--------|------|
| キャプチャレイテンシ | < 1ms | DXGI DupOutput AcquireNextFrame |
| GPU 透過処理 | < 0.3ms | Compute Shader 1080p |
| OpenVR テクスチャ転送 | < 0.1ms | ゼロコピー D3D12 ハンドル渡し |
| CPU 使用率 (アイドル) | < 0.5% | モニタースレッド含む |
| メモリ使用量 | < 80MB | テクスチャプール込み |
| 起動時間 | < 200ms | D3D12 デバイス初期化含む |

---

## 16. 実装ロードマップ

| フェーズ | 内容 |
|---------|------|
| 1 | D3D12 デバイス初期化DXGI キャプチャゼロコピー OpenVR 接続 |
| 2 | Compute Shader 透過処理D3D12MA プールロックフリーリングバッファ |
| 3 | WGC ウィンドウキャプチャマルチオーバーレイ対応 |
| 4 | Wrist HUD Mesh Shader レンダラーバッテリー/時刻表示 |
| 5 | NASM AVX-512 フォーマッタP-core ピン最終プロファイリング |
| 6 | INI 設定システムトレイ UI単一バイナリ化 |

