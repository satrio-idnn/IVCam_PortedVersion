#include <cfloat>
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>
#include <aml-psdk/game_sa/plugin.h>
#include <aml-psdk/game_sa/entity/Camera.h>
#include <sautils/isautils.h>
#include <cmath>
#include <cstdio>
#include <cstdint>

MYMODCFG(net.satrio.ivcam, IVCam, 1.0, AxelBlaze)

struct Vec { float x, y, z; };

static const char* kOffOn[] = { "Off", "On" };

// Geser kamera custom per sumbu (-100..100), langkah slider 1. 100 = 1 meter.
enum { SIDE, HEIGHT, FORWARD, AXES };
static const char* kKey[AXES]  = { "SideCm", "HeightCm", "ForwardCm" };
static const char* kName[AXES] = { "CameraSide", "CameraHeight", "CameraForward" };
static const int   kDef[AXES]  = { 45, 0, 0 };

static ConfigEntry* g_cfgEnabled;
static ConfigEntry* g_cfgAxis[AXES];
static bool g_enabled = true;
static int  g_cm[AXES] = { 45, 0, 0 };

static int ClampCm(int v) { return v < -100 ? -100 : v > 100 ? 100 : v; }
static int ToSlider(int cm) { return cm + 100; }
static uintptr_t g_scene;

static void* (*FindPlayerVehicle_)(int, bool);
static int   (*GetVehicleAppearance)(void*);
static bool  (*LineOfSight)(const Vec&, const Vec&, void*, void*&,
                            bool, bool, bool, bool, bool, bool, bool, bool);
static void* (*FrameUpdate)(void*);
static void  (*CameraProcess)(void*);

static bool FirstPerson()
{
    unsigned char active = TheCamera.m_nActiveCam;
    if (active > 2) active = 0;
    return TheCamera.m_aCams[active].m_nMode == MODE_1STPERSON;
}

static void ApplyShift()
{
    void* veh = FindPlayerVehicle_(-1, false);
    if (!veh || GetVehicleAppearance(veh) != 1 || FirstPerson()) return;

    // Scene = { RpWorld*, RwCamera* }
    uintptr_t rwCam = *(uintptr_t*)(g_scene + sizeof(void*));
    if (!rwCam) return;
    uintptr_t frame = *(uintptr_t*)(rwCam + sizeof(void*)); // RwObject::parent
    if (!frame) return;

    uintptr_t mtx = frame + (sizeof(void*) == 8 ? 0x20 : 0x10); // modelling
    Vec right = *(Vec*)mtx;
    Vec* pos = (Vec*)(mtx + 0x30);
    Vec base = *pos;

    Vec at = *(Vec*)(mtx + 0x20); // arah pandang
    const float side = g_cm[SIDE] / 100.0f, up = g_cm[HEIGHT] / 100.0f,
                fwd = g_cm[FORWARD] / 100.0f, safety = 0.30f;
    Vec off = { right.x * side + at.x * fwd, right.y * side + at.y * fwd,
                right.z * side + at.z * fwd + up };
    const float wanted = sqrtf(off.x * off.x + off.y * off.y + off.z * off.z);
    if (wanted < 0.001f) return;
    Vec dir = { off.x / wanted, off.y / wanted, off.z / wanted };
    const float reach = wanted + safety;
    Vec end = { base.x + dir.x * reach, base.y + dir.y * reach, base.z + dir.z * reach };

    alignas(16) uint8_t col[128] = {0}; // CColPoint, titik tabrak di awal
    void* hit = nullptr;
    float shift = wanted;
    if (LineOfSight(base, end, col, hit, true, false, false, false, false, true, false, false))
    {
        Vec p = *(Vec*)col;
        float dx = p.x - base.x, dy = p.y - base.y, dz = p.z - base.z;
        float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        shift = fminf(fmaxf(dist - safety, 0.0f), wanted);
    }

    pos->x = base.x + dir.x * shift;
    pos->y = base.y + dir.y * shift;
    pos->z = base.z + dir.z * shift;
    FrameUpdate((void*)frame);
}

static void HookedCameraProcess(void* self)
{
    CameraProcess(self);
    if (g_enabled) ApplyShift();
}

static void OnEnabled(int, int v, void*)
{
    g_enabled = v != 0;
    g_cfgEnabled->SetBool(g_enabled);
    cfg->Save();
}

static void OnAxis(int axis, int v)
{
    g_cm[axis] = ClampCm(v - 100);
    g_cfgAxis[axis]->SetInt(g_cm[axis]);
    cfg->Save();
}
static void OnSide(int, int v, void*)    { OnAxis(SIDE, v); }
static void OnHeight(int, int v, void*)  { OnAxis(HEIGHT, v); }
static void OnForward(int, int v, void*) { OnAxis(FORWARD, v); }

static const char* DrawCm(int v, void*)
{
    static char buf[16];
    snprintf(buf, sizeof(buf), "%d", v - 100);
    return buf;
}


static void RegisterTab()
{
    static bool done = false;
    if (done || !aml->HasModOfVersion("net.rusjj.gtasa.utils", "1.3")) return;
    ISAUtils* sa = (ISAUtils*)GetInterface("SAUtils");
    if (!sa) return;
    done = true;
    eTypeOfSettings tab = sa->AddSettingsTab("IVCam");
    sa->AddClickableItem(tab, "IVCam", g_enabled ? 1 : 0, 0, 1, kOffOn, OnEnabled);
    const OnSettingChangedFn onAxis[AXES] = { OnSide, OnHeight, OnForward };
    for (int i = 0; i < AXES; ++i)
        sa->AddSliderItem(tab, kName[i], ToSlider(g_cm[i]), 0, 200, onAxis[i], DrawCm);
}

ON_MOD_LOAD()
{
    logger->SetTag("IVCam");
    void* h = aml->GetLibHandle("libGTASA.so");
    if (!h) { logger->Error("libGTASA.so tidak ditemukan"); return; }

    g_cfgEnabled = cfg->Bind("Enabled", true, "Camera");
    g_enabled    = g_cfgEnabled->GetBool();
    for (int i = 0; i < AXES; ++i) {
        g_cfgAxis[i] = cfg->Bind(kKey[i], kDef[i], "Camera");
        g_cm[i] = ClampCm(g_cfgAxis[i]->GetInt());
    }
    cfg->Save();

#define SYM(var, name) \
    *(void**)&var = (void*)aml->GetSym(h, name); \
    if (!var) { logger->Error("Simbol hilang: %s", name); return; }

    SYM(FindPlayerVehicle_,   "_Z17FindPlayerVehicleib")
    SYM(GetVehicleAppearance, "_ZNK8CVehicle20GetVehicleAppearanceEv")
    SYM(LineOfSight,          "_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb")
    SYM(FrameUpdate,          "_Z20RwFrameUpdateObjectsP7RwFrame")

    g_scene = (uintptr_t)aml->GetSym(h, "Scene");
    void* process = (void*)aml->GetSym(h, "_ZN7CCamera7ProcessEv");
    if (!g_scene || !process) { logger->Error("Scene / CCamera::Process hilang"); return; }

    aml->Hook(process, (void*)HookedCameraProcess, (void**)&CameraProcess);
    RegisterTab();
}

ON_ALL_MODS_LOAD()
{
    if (CameraProcess) RegisterTab();
}
