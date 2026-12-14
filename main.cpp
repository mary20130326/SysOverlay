// SysOverlay - tiny always-on-top Windows system monitor
// Native Win32, no runtime dependencies. Drag to move, double-click/right-click for settings.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <pdh.h>
#include <commdlg.h>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <wbemidl.h>
#include <comdef.h>
#include <shellapi.h>
#include <windowsx.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <psapi.h>
#include "amd_module.h"
#include <algorithm>
using std::max; using std::min;

#pragma comment(lib, "pdh.lib")

static HINSTANCE g_inst;
static HWND g_hwnd, g_setWnd = nullptr;
static HFONT g_font = nullptr;
static LOGFONTW g_lf;
static COLORREF g_textColor = RGB(120, 255, 170);
static COLORREF g_bgColor = RGB(0, 0, 0);
static int g_alpha = 200; static double g_scale = 1.0; static bool g_resizing=false;            // 40..255
static int g_intervalMs = 1000;
static bool g_showCPU = true, g_showGPU = true, g_showRAM = true, g_showVRAM = false;
static bool g_showDisk = false, g_showNet = false, g_showBattery = false, g_showUptime = false, g_showDiskFree = false;
static bool g_alarmOn = true, g_alarmSound = true, g_horizontal = false;
static bool g_showTemp=false, g_showCommit=false, g_showProc=false, g_showGpuClock=false, g_showFps=false;
static volatile int vFps=-1; static volatile bool g_fpsRun=false;
static bool g_darkSettings=true; static int g_monitor=0;
static std::wstring g_hkShow, g_hkHide, g_hkSettings;
static double vCpuTemp=-1, vGpuTemp=-1; static int vCpuTempErr=0; static int vGpuClock=-1, vGpuFan=-1;
static double vCommitGB=0, vCommitTotalGB=0; static int vProcCount=-1;
static int g_thCpuTemp = 85, g_thGpuTemp = 85;

static double vCPU = 0, vGPU = -1, vRAM = 0, vVRAMmb = -1, vVRAMtotalMb = -1, vDisk = -1, vNetMBs = -1;
static double ramUsedGB = 0, ramTotalGB = 0;
static int vBattery = -1; static bool vCharging = false;
static std::wstring alertText;
static DWORD alertUntil = 0, lastAlarmAt = 0;
static int overCount[3] = {0, 0, 0};

static std::wstring IniPath() {
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p = buf; size_t s = p.find_last_of(L"\\/");
    return p.substr(0, s + 1) + L"SysOverlay.ini";
}
static int IniGet(const wchar_t* k, int def) { return GetPrivateProfileIntW(L"SysOverlay", k, def, IniPath().c_str()); }
static void IniSet(const wchar_t* k, int v) { wchar_t b[32]; swprintf(b, 32, L"%d", v); WritePrivateProfileStringW(L"SysOverlay", k, b, IniPath().c_str()); }
static void IniSetStr(const wchar_t* k, const wchar_t* v) { WritePrivateProfileStringW(L"SysOverlay", k, v, IniPath().c_str()); }
static std::wstring IniGetStr(const wchar_t* k, const wchar_t* def) {
    wchar_t b[256]; GetPrivateProfileStringW(L"SysOverlay", k, def, b, 256, IniPath().c_str()); return b;
}
static void SaveConfig() {
    IniSet(L"showCPU", g_showCPU); IniSet(L"showGPU", g_showGPU); IniSet(L"showRAM", g_showRAM);
    IniSet(L"showVRAM", g_showVRAM); IniSet(L"showDisk", g_showDisk); IniSet(L"showNet", g_showNet);
    IniSet(L"showBattery", g_showBattery); IniSet(L"showUptime", g_showUptime); IniSet(L"showDiskFree", g_showDiskFree);
    IniSet(L"textColor", (int)g_textColor); IniSet(L"bgColor", (int)g_bgColor);
    IniSet(L"alpha", g_alpha); IniSet(L"scale100", (int)(g_scale*100)); IniSet(L"intervalMs", g_intervalMs);
    IniSet(L"horizontal", g_horizontal); IniSet(L"showTemp",g_showTemp); IniSet(L"showCommit",g_showCommit);
    IniSet(L"showProc",g_showProc); IniSet(L"showFps",g_showFps); IniSet(L"showGpuClock",g_showGpuClock);
    IniSet(L"darkSettings",g_darkSettings); IniSet(L"monitor",g_monitor);
    IniSet(L"version",4); IniSetStr(L"hkShow",g_hkShow.c_str()); IniSetStr(L"hkHide",g_hkHide.c_str()); IniSetStr(L"hkSettings",g_hkSettings.c_str()); IniSet(L"alarmOn", g_alarmOn); IniSet(L"alarmSound", g_alarmSound);
    IniSet(L"thCpuTemp", g_thCpuTemp); IniSet(L"thGpuTemp", g_thGpuTemp);
    IniSetStr(L"fontName", g_lf.lfFaceName); IniSet(L"fontSize", g_lf.lfHeight);
    IniSet(L"fontWeight", g_lf.lfWeight); IniSet(L"fontItalic", g_lf.lfItalic);
    RECT r; GetWindowRect(g_hwnd, &r); IniSet(L"x", r.left); IniSet(L"y", r.top);
}
static void LoadConfig() {
    g_showCPU = IniGet(L"showCPU", 1); g_showGPU = IniGet(L"showGPU", 1); g_showRAM = IniGet(L"showRAM", 1);
    g_showVRAM = IniGet(L"showVRAM", 0); g_showDisk = IniGet(L"showDisk", 0); g_showNet = IniGet(L"showNet", 0);
    g_showBattery = IniGet(L"showBattery", 0); g_showUptime = IniGet(L"showUptime", 0); g_showDiskFree = IniGet(L"showDiskFree", 0);
    g_textColor = (COLORREF)IniGet(L"textColor", (int)RGB(120, 255, 170));
    g_bgColor = (COLORREF)IniGet(L"bgColor", 0);
    g_alpha = IniGet(L"alpha", 200); g_scale = max(0.5,min(3.0,IniGet(L"scale100",100)/100.0)); g_intervalMs = IniGet(L"intervalMs", 1000);
    g_horizontal = IniGet(L"horizontal", 0);
    g_showTemp=IniGet(L"showTemp",0); g_showCommit=IniGet(L"showCommit",0);
    g_showProc=IniGet(L"showProc",0); g_showFps=IniGet(L"showFps",0); g_showGpuClock=IniGet(L"showGpuClock",0);
    g_darkSettings=IniGet(L"darkSettings",1); g_monitor=IniGet(L"monitor",0);
    if(IniGet(L"version",0)>=4){ g_hkShow=IniGetStr(L"hkShow",L""); g_hkHide=IniGetStr(L"hkHide",L""); g_hkSettings=IniGetStr(L"hkSettings",L""); } g_alarmOn = IniGet(L"alarmOn", 1); g_alarmSound = IniGet(L"alarmSound", 1);
    g_thCpuTemp = IniGet(L"thCpuTemp", 85); g_thGpuTemp = IniGet(L"thGpuTemp", 85);
    ZeroMemory(&g_lf, sizeof(g_lf));
    std::wstring fn = IniGetStr(L"fontName", L"Segoe UI");
    wcsncpy(g_lf.lfFaceName, fn.c_str(), 31);
    g_lf.lfHeight = IniGet(L"fontSize", -22); g_lf.lfWeight = IniGet(L"fontWeight", FW_BOLD);
    g_lf.lfItalic = (BYTE)IniGet(L"fontItalic", 0); g_lf.lfCharSet = DEFAULT_CHARSET;
}
static void ApplyFont() { if (g_font) DeleteObject(g_font);
    LOGFONTW lf=g_lf; lf.lfHeight=(LONG)(g_lf.lfHeight*g_scale); g_font=CreateFontIndirectW(&lf); }


// FPS of main screen via DXGI desktop duplication (counts presented frames, no copy)
static DWORD WINAPI FpsThread(LPVOID){
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    while(g_fpsRun){
        ID3D11Device* dev=nullptr; ID3D11DeviceContext* ctx=nullptr;
        D3D_FEATURE_LEVEL fl;
        if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
                D3D11_SDK_VERSION,&dev,&fl,&ctx))){ vFps=-1; Sleep(2000); continue; }
        IDXGIDevice* dxgiDev=nullptr; IDXGIAdapter* adapter=nullptr; IDXGIOutput* output=nullptr;
        IDXGIOutput1* output1=nullptr; IDXGIOutputDuplication* dup=nullptr;
        bool ok = SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice),(void**)&dxgiDev))
            && SUCCEEDED(dxgiDev->GetAdapter(&adapter))
            && SUCCEEDED(adapter->EnumOutputs(0,&output))   // main screen
            && SUCCEEDED(output->QueryInterface(__uuidof(IDXGIOutput1),(void**)&output1))
            && SUCCEEDED(output1->DuplicateOutput(dev,&dup));
        if(ok){
            int frames=0; DWORD start=GetTickCount();
            while(g_fpsRun){
                DXGI_OUTDUPL_FRAME_INFO info; IDXGIResource* res=nullptr;
                HRESULT hr=dup->AcquireNextFrame(100,&info,&res);
                if(hr==S_OK){ if(info.LastPresentTime.QuadPart!=0) frames++; res->Release(); dup->ReleaseFrame(); }
                else if(hr!=DXGI_ERROR_WAIT_TIMEOUT) break;
                DWORD now=GetTickCount();
                if(now-start>=1000){ vFps=frames; frames=0; start=now; }
            }
        } else vFps=-1;
        if(dup)dup->Release(); if(output1)output1->Release(); if(output)output->Release();
        if(adapter)adapter->Release(); if(dxgiDev)dxgiDev->Release();
        if(ctx)ctx->Release(); if(dev)dev->Release();
        if(g_fpsRun) Sleep(1000);
    }
    CoUninitialize(); return 0;
}
static void UpdateFpsThread(){
    if(g_showFps && !g_fpsRun){ g_fpsRun=true;
        HANDLE th=CreateThread(nullptr,0,FpsThread,nullptr,0,nullptr); if(th)CloseHandle(th); }
    else if(!g_showFps) g_fpsRun=false;
}
// ---------- metrics ----------
static ULONGLONG prevIdle = 0, prevKernel = 0, prevUser = 0;
static double ReadCPU() {
    FILETIME fi, fk, fu; GetSystemTimes(&fi, &fk, &fu);
    auto to64 = [](FILETIME f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; };
    ULONGLONG i = to64(fi), k = to64(fk), u = to64(fu);
    double pct = 0;
    if (prevKernel) {
        ULONGLONG dk = k - prevKernel, du = u - prevUser, di = i - prevIdle;
        if (dk + du > 0) pct = 100.0 * (1.0 - (double)di / (double)(dk + du));
    }
    prevIdle = i; prevKernel = k; prevUser = u;
    return pct < 0 ? 0 : (pct > 100 ? 100 : pct);
}
static PDH_HQUERY g_query = nullptr;
static PDH_HCOUNTER cGPU = nullptr, cVRAM = nullptr, cDisk = nullptr, cNet = nullptr;
static void InitVramTotal(){
    IDXGIFactory1* f=nullptr;
    if(SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1),(void**)&f))){
        IDXGIAdapter1* a=nullptr;
        if(SUCCEEDED(f->EnumAdapters1(0,&a))){
            DXGI_ADAPTER_DESC1 d; if(SUCCEEDED(a->GetDesc1(&d)))
                vVRAMtotalMb=d.DedicatedVideoMemory/1048576.0;
            a->Release();
        }
        f->Release();
    }
}
static void InitPdh() { InitVramTotal();
    if (PdhOpenQueryW(nullptr, 0, &g_query) != ERROR_SUCCESS) return;
    PdhAddEnglishCounterW(g_query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &cGPU);
    PdhAddEnglishCounterW(g_query, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &cVRAM);
    PdhAddEnglishCounterW(g_query, L"\\PhysicalDisk(_Total)\\% Disk Time", 0, &cDisk);
    PdhAddEnglishCounterW(g_query, L"\\Network Interface(*)\\Bytes Total/sec", 0, &cNet);
    PdhCollectQueryData(g_query);
}
static double SumCounterArray(PDH_HCOUNTER c) {
    if (!c) return -1;
    DWORD sz = 0, count = 0;
    PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &sz, &count, nullptr);
    if (!sz) return -1;
    std::vector<BYTE> buf(sz);
    auto* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
    if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &sz, &count, items) != ERROR_SUCCESS) return -1;
    double sum = 0; bool any = false;
    for (DWORD i = 0; i < count; i++)
        if (items[i].FmtValue.CStatus == 0 || items[i].FmtValue.CStatus == 1) {
            sum += items[i].FmtValue.doubleValue; any = true;
        }
    return any ? sum : -1;
}
static void UpdateExtra();
static void UpdateMetrics() { UpdateExtra();
    vCPU = ReadCPU();
    MEMORYSTATUSEX ms{sizeof(ms)}; GlobalMemoryStatusEx(&ms);
    vRAM = ms.dwMemoryLoad;
    ramTotalGB = ms.ullTotalPhys / 1073741824.0;
    ramUsedGB = (ms.ullTotalPhys - ms.ullAvailPhys) / 1073741824.0;
    if (g_query) {
        PdhCollectQueryData(g_query);
        double g = SumCounterArray(cGPU); vGPU = g < 0 ? -1 : (g > 100 ? 100 : g);
        double v = SumCounterArray(cVRAM); vVRAMmb = v < 0 ? -1 : v / 1048576.0;
        double dk = SumCounterArray(cDisk); vDisk = dk < 0 ? -1 : (dk > 100 ? 100 : dk);
        double nt = SumCounterArray(cNet); vNetMBs = nt < 0 ? -1 : nt / 1048576.0;
    }
    SYSTEM_POWER_STATUS ps;
    if (GetSystemPowerStatus(&ps) && ps.BatteryLifePercent != 255) {
        vBattery = ps.BatteryLifePercent; vCharging = (ps.ACLineStatus == 1);
    } else vBattery = -1;
}


// ---------- temperatures / extra ----------
typedef int (*NvmlInitFn)(); typedef int (*NvmlHandleFn)(unsigned, void**);
typedef int (*NvmlTempFn)(void*, int, unsigned*); typedef int (*NvmlClockFn)(void*, int, unsigned*);
typedef int (*NvmlFanFn)(void*, unsigned*);
static void* nvmlDev=nullptr; static NvmlTempFn nvTemp=nullptr; static NvmlClockFn nvClock=nullptr; static NvmlFanFn nvFan=nullptr;
static void InitNvml(){
    HMODULE h=LoadLibraryW(L"nvml.dll"); if(!h) return;
    auto init=(NvmlInitFn)GetProcAddress(h,"nvmlInit_v2"); if(!init) init=(NvmlInitFn)GetProcAddress(h,"nvmlInit");
    auto getH=(NvmlHandleFn)GetProcAddress(h,"nvmlDeviceGetHandleByIndex_v2");
    if(!getH) getH=(NvmlHandleFn)GetProcAddress(h,"nvmlDeviceGetHandleByIndex");
    nvTemp=(NvmlTempFn)GetProcAddress(h,"nvmlDeviceGetTemperature");
    nvClock=(NvmlClockFn)GetProcAddress(h,"nvmlDeviceGetClockInfo");
    nvFan=(NvmlFanFn)GetProcAddress(h,"nvmlDeviceGetFanSpeed");
    if(init && getH && init()==0) getH(0,&nvmlDev);
}

// HWiNFO shared memory (Sensors -> Shared Memory Support). Reads CPU Tctl/Tdie on AMD.
static bool ReadHwinfoCpuTemp(double& out){
    HANDLE map=OpenFileMappingW(FILE_MAP_READ,FALSE,L"Global\\HWiNFO_SENS_SM2");
    if(!map) return false;
    const BYTE* base=(const BYTE*)MapViewOfFile(map,FILE_MAP_READ,0,0,0);
    if(!base){ CloseHandle(map); return false; }
    bool ok=false;
    DWORD magic=*(const DWORD*)base;
    if(magic==0x53695748){ // 'HWiS'
        DWORD readOff=*(const DWORD*)(base+24);
        DWORD readSize=*(const DWORD*)(base+28);
        DWORD readCount=*(const DWORD*)(base+32);
        for(DWORD i=0;i<readCount && readSize>=300;i++){
            const BYTE* e=base+readOff+i*readSize;
            DWORD type=*(const DWORD*)e; // 1=temp
            if(type!=1) continue;
            const char* label=(const char*)(e+12);
            if(strstr(label,"Tctl")||strstr(label,"CPU Package")||strstr(label,"CPU (Tdie)")){
                double v=*(const double*)(e+12+128+128+16);
                if(v>=5&&v<=110){ out=v; ok=true; break; }
            }
        }
    }
    UnmapViewOfFile(base); CloseHandle(map); return ok;
}


// PawnIO driver interface (optional): reads AMD Tctl/Tdie directly via SMN.
// Requires PawnIO driver installed (pawnio.eu) and running as Administrator.
static bool ReadPawnIoCpuTemp(double& out){
    static HANDLE hDev=nullptr; static bool loaded=false;
    const DWORD DEVICE_TYPE=(41394u<<16);
    const DWORD IOCTL_LOAD=DEVICE_TYPE|(0x821<<2);
    const DWORD IOCTL_EXEC=DEVICE_TYPE|(0x841<<2);
    if(!loaded){
        if(hDev){ CloseHandle(hDev); hDev=nullptr; }
        hDev=CreateFileW(L"\\\\?\\GLOBALROOT\\Device\\PawnIO",GENERIC_READ|GENERIC_WRITE,
            0,nullptr,OPEN_EXISTING,0,nullptr);
        if(hDev==INVALID_HANDLE_VALUE){
            // distinguish: driver service missing vs not elevated
            SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
            SC_HANDLE svc=scm?OpenServiceW(scm,L"PawnIO",SERVICE_QUERY_STATUS):nullptr;
            vCpuTempErr = svc?5:1; // 5=driver present, need admin; 1=driver not installed
            if(svc)CloseServiceHandle(svc); if(scm)CloseServiceHandle(scm);
            hDev=nullptr; return false;
        }
        DWORD ret=0;
        loaded=DeviceIoControl(hDev,IOCTL_LOAD,(void*)kAmdFamily17,kAmdFamily17Len,
            nullptr,0,&ret,nullptr)!=0;
        if(!loaded){ vCpuTempErr=2; return false; } // module load failed
    }
    // execute ioctl_read_smn(0x00059800) -> raw THM_TCON_CUR_TMP
    BYTE inBuf[32+8]={}; memcpy(inBuf,"ioctl_read_smn",14);
    ULONG64 addr=0x00059800; memcpy(inBuf+32,&addr,8);
    ULONG64 outBuf[1]={}; DWORD ret=0;
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Global\\Access_PCI");
    if(mutex) WaitForSingleObject(mutex,100);
    BOOL ok=DeviceIoControl(hDev,IOCTL_EXEC,inBuf,sizeof(inBuf),outBuf,sizeof(outBuf),&ret,nullptr);
    if(mutex){ ReleaseMutex(mutex); CloseHandle(mutex); }
    if(!ok||ret<8){ vCpuTempErr=3; loaded=false; return false; }
    ULONG64 raw=outBuf[0];
    double t=((raw>>21)&0x7FF)*0.125;
    if(raw&0x80000) t-=49.0;
    if(t>=5&&t<=110){ out=t; vCpuTempErr=0; return true; } vCpuTempErr=4;
    return false;
}
// LibreHardwareMonitor / OpenHardwareMonitor WMI sensor interface
static bool ReadLhmCpuTemp(double& out){
    const wchar_t* nsList[2]={L"ROOT\\LibreHardwareMonitor",L"ROOT\\OpenHardwareMonitor"};
    for(int n=0;n<2;n++){
        IWbemLocator* loc=nullptr;
        if(FAILED(CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,
                IID_IWbemLocator,(void**)&loc))) continue;
        IWbemServices* svc=nullptr;
        BSTR ns=SysAllocString(nsList[n]);
        HRESULT hr=loc->ConnectServer(ns,nullptr,nullptr,nullptr,0,nullptr,nullptr,&svc);
        SysFreeString(ns); loc->Release();
        if(FAILED(hr)) continue;
        CoSetProxyBlanket(svc,RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,
            RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE);
        BSTR lang=SysAllocString(L"WQL");
        BSTR q=SysAllocString(L"SELECT Name,Value FROM Sensor WHERE SensorType='Temperature'");
        IEnumWbemClassObject* en=nullptr;
        bool found=false;
        if(SUCCEEDED(svc->ExecQuery(lang,q,WBEM_FLAG_FORWARD_ONLY,nullptr,&en))){
            IWbemClassObject* obj=nullptr; ULONG ret=0;
            while(en->Next(2000,1,&obj,&ret)==S_OK && obj){
                VARIANT vn,vv; VariantInit(&vn); VariantInit(&vv);
                obj->Get(L"Name",0,&vn,nullptr,nullptr);
                obj->Get(L"Value",0,&vv,nullptr,nullptr);
                if(vn.vt==VT_BSTR && vn.bstrVal){
                    std::wstring name=vn.bstrVal;
                    if(name.find(L"Tctl")!=std::wstring::npos ||
                       name.find(L"CPU Package")!=std::wstring::npos ||
                       name.find(L"Core Max")!=std::wstring::npos){
                        double v=(vv.vt==VT_R4)?vv.fltVal:vv.dblVal;
                        if(v>=5&&v<=110){ out=v; found=true; }
                    }
                }
                VariantClear(&vn); VariantClear(&vv); obj->Release();
                if(found) break;
            }
            en->Release();
        }
        SysFreeString(lang); SysFreeString(q); svc->Release();
        if(found) return true;
    }
    return false;
}
static DWORD WINAPI CpuTempThread(LPVOID){
    { double t; if(ReadPawnIoCpuTemp(t)||ReadHwinfoCpuTemp(t)||ReadLhmCpuTemp(t)){ vCpuTemp=t; return 0; } }
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWbemLocator* loc=nullptr; IWbemServices* svc=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,IID_IWbemLocator,(void**)&loc))){
        BSTR ns=SysAllocString(L"ROOT\\WMI");
        if(SUCCEEDED(loc->ConnectServer(ns,nullptr,nullptr,nullptr,0,nullptr,nullptr,&svc))){
            CoSetProxyBlanket(svc,RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE);
            BSTR lang=SysAllocString(L"WQL");
            BSTR q=SysAllocString(L"SELECT CurrentTemperature FROM MSAcpi_ThermalZoneTemperature");
            IEnumWbemClassObject* en=nullptr;
            if(SUCCEEDED(svc->ExecQuery(lang,q,WBEM_FLAG_FORWARD_ONLY,nullptr,&en))){
                IWbemClassObject* obj=nullptr; ULONG ret=0;
                if(en->Next(3000,1,&obj,&ret)==S_OK && obj){
                    VARIANT v; VariantInit(&v);
                    if(SUCCEEDED(obj->Get(L"CurrentTemperature",0,&v,nullptr,nullptr))){
                        double tc=v.lVal/10.0-273.15;
                        if(tc>=5 && tc<=110) vCpuTemp=tc; else vCpuTemp=-999;
                    }
                    VariantClear(&v); obj->Release();
                }
                en->Release();
            }
            SysFreeString(lang); SysFreeString(q); svc->Release();
        }
        SysFreeString(ns); loc->Release();
    }
    CoUninitialize(); return 0;
}
static void UpdateExtra(){
    MEMORYSTATUSEX ms{sizeof(ms)}; GlobalMemoryStatusEx(&ms);
    vCommitTotalGB=ms.ullTotalPageFile/1073741824.0;
    vCommitGB=(ms.ullTotalPageFile-ms.ullAvailPageFile)/1073741824.0;
    DWORD pids[4096]; DWORD needed=0;
    // process count via PSAPI EnumProcesses (dynamic to avoid extra lib name issues)
    HMODULE ps=LoadLibraryW(L"psapi.dll");
    if(ps){ typedef BOOL(WINAPI*EnumFn)(DWORD*,DWORD,DWORD*);
        auto fn=(EnumFn)GetProcAddress(ps,"EnumProcesses");
        if(fn && fn(pids,sizeof(pids),&needed)) vProcCount=(int)(needed/sizeof(DWORD));
    }
    if(nvmlDev){
        unsigned t=0; if(nvTemp && nvTemp(nvmlDev,0,&t)==0) vGpuTemp=t;
        unsigned c=0; if(nvClock && nvClock(nvmlDev,0,&c)==0) vGpuClock=(int)c;
        unsigned f=0; if(nvFan && nvFan(nvmlDev,&f)==0) vGpuFan=(int)f;
    }
    static DWORD lastTemp=0; DWORD now=GetTickCount();
    if((g_showTemp||g_alarmOn) && now-lastTemp>5000){ lastTemp=now; HANDLE th=CreateThread(nullptr,0,CpuTempThread,nullptr,0,nullptr); if(th) CloseHandle(th); }
}
// ---------- monitors / autostart / hotkeys ----------
static std::vector<RECT> g_monitors;
static BOOL CALLBACK MonEnum(HMONITOR h, HDC, LPRECT, LPARAM){
    MONITORINFO mi{sizeof(mi)}; if(GetMonitorInfoW(h,&mi)) g_monitors.push_back(mi.rcWork); return TRUE;
}
static RECT ChosenWorkArea(){
    g_monitors.clear(); EnumDisplayMonitors(nullptr,nullptr,MonEnum,0);
    if(g_monitors.empty()){ RECT r; SystemParametersInfoW(SPI_GETWORKAREA,0,&r,0); return r; }
    int i=max(0,min(g_monitor,(int)g_monitors.size()-1)); return g_monitors[i];
}
static bool GetAutostart(){
    HKEY k; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_READ,&k)!=ERROR_SUCCESS) return false;
    wchar_t buf[MAX_PATH]; DWORD sz=sizeof(buf);
    bool ok=RegQueryValueExW(k,L"SysOverlay",nullptr,nullptr,(BYTE*)buf,&sz)==ERROR_SUCCESS;
    RegCloseKey(k); return ok;
}
static void SetAutostart(bool on){
    HKEY k; if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,nullptr,0,KEY_WRITE,nullptr,&k,nullptr)!=ERROR_SUCCESS) return;
    if(on){ wchar_t path[MAX_PATH]; GetModuleFileNameW(nullptr,path,MAX_PATH);
        std::wstring v=L"\""+std::wstring(path)+L"\"";
        RegSetValueExW(k,L"SysOverlay",0,REG_SZ,(BYTE*)v.c_str(),(DWORD)((v.size()+1)*sizeof(wchar_t)));
    } else RegDeleteValueW(k,L"SysOverlay");
    RegCloseKey(k);
}
static bool ParseHotkey(const std::wstring& s, UINT& mods, UINT& vk){
    mods=0; vk=0; std::wstring t=s;
    for(auto& c:t) c=towlower(c);
    if(t.find(L"ctrl")!=std::wstring::npos) mods|=MOD_CONTROL;
    if(t.find(L"alt")!=std::wstring::npos) mods|=MOD_ALT;
    if(t.find(L"shift")!=std::wstring::npos) mods|=MOD_SHIFT;
    if(t.find(L"win")!=std::wstring::npos) mods|=MOD_WIN;
    size_t plus=t.find_last_of(L'+');
    std::wstring key = (plus==std::wstring::npos)? t : t.substr(plus+1);
    while(!key.empty() && key.front()==L' ') key.erase(key.begin());
    while(!key.empty() && key.back()==L' ') key.pop_back();
    if(key.size()==1){ vk=(UINT)towupper(key[0]); return vk!=0; }
    if(key.size()>=2 && key[0]==L'f'){ int n=_wtoi(key.c_str()+1); if(n>=1&&n<=24){ vk=VK_F1+n-1; return true; } }
    if(key==L"space"){vk=VK_SPACE;return true;}
    if(key==L"esc"||key==L"escape"){vk=VK_ESCAPE;return true;}
    return false;
}
static void RegisterHotkeys(){
    UnregisterHotKey(g_hwnd,1); UnregisterHotKey(g_hwnd,2); UnregisterHotKey(g_hwnd,3);
    UINT m,v;
    if(ParseHotkey(g_hkShow,m,v)) RegisterHotKey(g_hwnd,1,m|MOD_NOREPEAT,v);
    if(ParseHotkey(g_hkHide,m,v)) RegisterHotKey(g_hwnd,2,m|MOD_NOREPEAT,v);
    if(ParseHotkey(g_hkSettings,m,v)) RegisterHotKey(g_hwnd,3,m|MOD_NOREPEAT,v);
}
// ---------- temperature alarms ----------
static std::wstring TempSuggestion(int which) {
    if (which == 0)
        return L"CPU hot: check cooler mounting/fan curve, case airflow and dust filters. Brief spikes are normal; sustained near the limit means cooling needs work.";
    return L"GPU hot: check case airflow and GPU fan curve, clean dust, and consider an FPS cap. Sustained at the throttle limit will cost performance.";
}
static void CheckAlarms() {
    if (!g_alarmOn) return;
    double vals[2] = {vCpuTemp, vGpuTemp};
    int ths[2] = {g_thCpuTemp, g_thGpuTemp};
    const wchar_t* names[2] = {L"CPU TEMP", L"GPU TEMP"};
    DWORD now = GetTickCount();
    for (int i = 0; i < 2; i++) {
        if (vals[i] >= ths[i] && vals[i] < 200) overCount[i]++; else overCount[i] = 0;
        if (overCount[i] >= 3 && now - lastAlarmAt > 60000) {
            lastAlarmAt = now; overCount[i] = 0;
            wchar_t head[128];
            swprintf(head, 128, L"\u26a0 %s %.0f\u00b0C (limit %d\u00b0C)  ", names[i], vals[i], ths[i]);
            alertText = head + TempSuggestion(i);
            alertUntil = now + 20000;
            if (g_alarmSound) MessageBeep(MB_ICONEXCLAMATION);
        }
    }
}

// ---------- overlay rendering ----------
static std::vector<std::wstring> BuildLines() {
    std::vector<std::wstring> L; wchar_t b[256];
    if (g_showCPU) { swprintf(b, 256, L"CPU  %5.1f%%", vCPU); L.push_back(b); }
    if (g_showGPU) { if (vGPU < 0) L.push_back(L"GPU    n/a"); else { swprintf(b, 256, L"GPU  %5.1f%%", vGPU); L.push_back(b); } }
    if (g_showRAM) { swprintf(b, 256, L"RAM  %5.1f%%  %.1f/%.1f GB", vRAM, ramUsedGB, ramTotalGB); L.push_back(b); }
    if (g_showVRAM) { if (vVRAMmb < 0) L.push_back(L"VRAM   n/a");
        else if (vVRAMtotalMb > 0) { swprintf(b,256,L"VRAM %4.1f%%  %.1f/%.0f GB", vVRAMmb/vVRAMtotalMb*100, vVRAMmb/1024, vVRAMtotalMb/1024); L.push_back(b); }
        else { swprintf(b,256,L"VRAM %6.0f MB",vVRAMmb); L.push_back(b); } }
    if (g_showDisk) { if (vDisk < 0) L.push_back(L"DISK   n/a"); else { swprintf(b, 256, L"DISK %5.1f%%", vDisk); L.push_back(b); } }
    if (g_showNet) { if (vNetMBs < 0) L.push_back(L"NET    n/a"); else { swprintf(b, 256, L"NET  %6.2f MB/s", vNetMBs); L.push_back(b); } }
    if (g_showBattery) {
        if (vBattery < 0) L.push_back(L"BATT   n/a (desktop)");
        else { swprintf(b, 256, L"BATT %4d%%%s", vBattery, vCharging ? L" ⚡" : L""); L.push_back(b); }
    }
    if (g_showDiskFree) {
        ULARGE_INTEGER freeB, totalB;
        if (GetDiskFreeSpaceExW(L"C:\\", &freeB, &totalB, nullptr)) {
            swprintf(b, 256, L"C:   %6.1f GB free", freeB.QuadPart / 1073741824.0); L.push_back(b);
        }
    }
    if (g_showTemp) {
        if (vCpuTemp < 5 || vCpuTemp > 110) {
            const wchar_t* why = vCpuTempErr==1?L" (install PawnIO)":vCpuTempErr==5?L" (run as admin)":vCpuTempErr==2?L" (module load fail)":
                vCpuTempErr==3?L" (read fail)":vCpuTempErr==4?L" (bad value)":L"";
            L.push_back(std::wstring(L"CPU TEMP  n/a")+why);
        }
        else { swprintf(b,256,L"CPU TEMP %5.1f°C",vCpuTemp); L.push_back(b); }
        if (vGpuTemp < 0) L.push_back(L"GPU TEMP  n/a");
        else { swprintf(b,256,L"GPU TEMP %5.1f°C",vGpuTemp); L.push_back(b); }
    }
    if (g_showGpuClock) {
        if (vGpuClock < 0) L.push_back(L"GPU CLK   n/a");
        else if (vGpuFan >= 0) { swprintf(b,256,L"GPU CLK %4d MHz  FAN %d%%",vGpuClock,vGpuFan); L.push_back(b); }
        else { swprintf(b,256,L"GPU CLK %4d MHz",vGpuClock); L.push_back(b); }
    }
    if (g_showCommit) { swprintf(b,256,L"COMMIT %5.1f/%.1f GB",vCommitGB,vCommitTotalGB); L.push_back(b); }
    if (g_showProc) { swprintf(b,256,L"PROCESSES %d",vProcCount); L.push_back(b); }
    if (g_showFps) { if(vFps<0) L.push_back(L"FPS  n/a"); else { swprintf(b,256,L"FPS %d",vFps); L.push_back(b); } }
    if (g_showUptime) {
        ULONGLONG s = GetTickCount64() / 1000;
        swprintf(b, 256, L"UP   %llud %02llu:%02llu", s / 86400, (s / 3600) % 24, (s / 60) % 60); L.push_back(b);
    }
    if (L.empty()) L.push_back(L"(right-click: settings)");
    return L;
}
static void ResizeOverlay() {
    auto lines = BuildLines();
    HDC dc = GetDC(g_hwnd); SelectObject(dc, g_font);
    int w = 0, lh = 0;
    for (auto& s : lines) { SIZE sz; GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz); w = max(w, (int)sz.cx); lh = max(lh, (int)sz.cy); }
    bool alert = !alertText.empty() && GetTickCount() < alertUntil;
    int alertH = 0;
    if (alert) {
        RECT r{0, 0, 520, 0};
        alertH = DrawTextW(dc, alertText.c_str(), -1, &r, DT_WORDBREAK | DT_CALCRECT);
        w = max(w, 520);
    }
    ReleaseDC(g_hwnd, dc);
    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, w + 28, lh * (int)lines.size() + 20 + (alert ? alertH + 12 : 0),
                 SWP_NOMOVE | SWP_NOACTIVATE);
}
static void Paint(HWND hwnd) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    HBRUSH bg = CreateSolidBrush(g_bgColor); FillRect(dc, &rc, bg); DeleteObject(bg);
    bool alert = !alertText.empty() && GetTickCount() < alertUntil;
    if (alert) { HPEN pen = CreatePen(PS_SOLID, 3, RGB(255, 80, 80)); HGDIOBJ old = SelectObject(dc, pen);
        SelectObject(dc, GetStockObject(NULL_BRUSH)); Rectangle(dc, 1, 1, rc.right - 1, rc.bottom - 1);
        SelectObject(dc, old); DeleteObject(pen); }
    SetBkMode(dc, TRANSPARENT); SelectObject(dc, g_font); SetTextColor(dc, g_textColor);
    auto lines = BuildLines();
    SIZE sz; GetTextExtentPoint32W(dc, L"Ag", 2, &sz);
    int y = 10;
    for (auto& s : lines) { TextOutW(dc, 14, y, s.c_str(), (int)s.size()); y += sz.cy; }
    if (alert) {
        SetTextColor(dc, RGB(255, 170, 170));
        RECT r{14, y + 8, rc.right - 14, rc.bottom - 8};
        DrawTextW(dc, alertText.c_str(), -1, &r, DT_WORDBREAK);
    }
    EndPaint(hwnd, &ps);
}

// ---------- settings window ----------
enum { ID_CPU=101, ID_GPU, ID_RAM, ID_VRAM, ID_DISK, ID_NET, ID_BATT, ID_UP, ID_FREE,
       ID_ALARM, ID_SOUND, ID_TEMP, ID_COMMIT, ID_PROC, ID_GPUCLK, ID_AUTOSTART, ID_DARK, ID_FPS,
       ID_TEXTCOLOR, ID_BGCOLOR, ID_FONT, ID_SAVE, ID_CLOSE, ID_HKSHOW, ID_HKHIDE, ID_HKSET,
       ID_ALPHA=201, ID_INTERVAL, ID_THCPU, ID_THGPU, ID_THRAM };
static HFONT fTitle=nullptr, fSection=nullptr, fLabel=nullptr, fField=nullptr;
static void MakeUiFonts(){
    if(fTitle) return;
    fTitle=CreateFontW(-30,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    fSection=CreateFontW(-19,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    fLabel=CreateFontW(-16,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    fField=CreateFontW(-14,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
}
static COLORREF UiBg(){ return g_darkSettings?RGB(24,24,28):RGB(243,243,243); }
static COLORREF UiCard(){ return g_darkSettings?RGB(34,34,40):RGB(255,255,255); }
static COLORREF UiText(){ return g_darkSettings?RGB(240,240,240):RGB(20,20,20); }
static COLORREF UiGrey(){ return g_darkSettings?RGB(165,170,180):RGB(100,100,100); }
static COLORREF UiLine(){ return g_darkSettings?RGB(70,70,82):RGB(200,200,200); }
static COLORREF UiField(){ return g_darkSettings?RGB(18,18,22):RGB(255,255,255); }
static const COLORREF ACCENT=RGB(46,204,113);

static HWND MkCtrl(const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, int id) {
    return CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, h, g_setWnd,
                           (HMENU)(INT_PTR)id, g_inst, nullptr);
}
static bool GetCheck(int id){ HWND h=GetDlgItem(g_setWnd,id); return h && GetWindowLongPtrW(h,GWLP_USERDATA)!=0; }
static void SetNum(int id, int v) { wchar_t b[32]; swprintf(b, 32, L"%d", v); SetDlgItemTextW(g_setWnd, id, b); }
static int GetNum(int id, int def) { BOOL ok; int v = GetDlgItemInt(g_setWnd, id, &ok, TRUE); return ok ? v : def; }

// group layout (matches approved mockup, scaled to window)
struct GroupBox{int x,y,w,h; const wchar_t* title;};
static GroupBox g_groups[4] = {
    {24,84,612,244,L"INFORMATION"},
    {24,344,612,196,L"APPEARANCE"},
    {24,556,612,164,L"ALARM"},
    {24,736,612,164,L"HOTKEYS"},
};
static void DrawSettings(HWND hwnd){
    PAINTSTRUCT ps; HDC dc=BeginPaint(hwnd,&ps);
    RECT rc; GetClientRect(hwnd,&rc);
    HBRUSH bg=CreateSolidBrush(UiBg()); FillRect(dc,&rc,bg); DeleteObject(bg);
    SetBkMode(dc,TRANSPARENT);
    SelectObject(dc,fTitle); SetTextColor(dc,UiText());
    TextOutW(dc,22,18,L"SysOverlay Settings",19);
    for(auto& g:g_groups){
        HBRUSH card=CreateSolidBrush(UiCard()); HPEN pen=CreatePen(PS_SOLID,1,UiLine());
        HGDIOBJ ob=SelectObject(dc,card), op=SelectObject(dc,pen);
        RoundRect(dc,g.x,g.y,g.x+g.w,g.y+g.h,16,16);
        SelectObject(dc,ob); SelectObject(dc,op); DeleteObject(card); DeleteObject(pen);
        SelectObject(dc,fSection); SetTextColor(dc,g_darkSettings?RGB(110,255,170):RGB(20,140,70));
        TextOutW(dc,g.x+16,g.y+8,g.title,(int)wcslen(g.title));
    }
    SelectObject(dc,fLabel); SetTextColor(dc,UiGrey());
    const wchar_t* hint=L"Drag to move. Drag edges or corners to resize.";
    SIZE sz; GetTextExtentPoint32W(dc,hint,(int)wcslen(hint),&sz);
    TextOutW(dc,(rc.right-sz.cx)/2,916,hint,(int)wcslen(hint));
    EndPaint(hwnd,&ps);
}
static LRESULT CALLBACK SetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg==WM_PAINT){ DrawSettings(hwnd); return 0; }
    if (msg==WM_ERASEBKGND) return 1;
    if (msg==WM_DRAWITEM){
        auto* di=(DRAWITEMSTRUCT*)lp; HWND h=di->hwndItem; int id=di->CtlID;
        HDC dc=di->hDC; RECT r=di->rcItem;
        bool isCheck = (id>=ID_CPU && id<=ID_FPS);
        if(isCheck){
            HBRUSH card=CreateSolidBrush(UiCard()); FillRect(dc,&r,card); DeleteObject(card);
            { RECT bx{0,(r.bottom-20)/2,20,(r.bottom+20)/2}; (void)bx; }
            bool on=GetWindowLongPtrW(h,GWLP_USERDATA)!=0;
            RECT box{0,(r.bottom-20)/2,20,(r.bottom+20)/2};
            HBRUSH b=CreateSolidBrush(on?ACCENT:(g_darkSettings?RGB(50,50,58):RGB(230,230,230)));
            HPEN pen=CreatePen(PS_SOLID,1,UiLine());
            HGDIOBJ ob=SelectObject(dc,b), op=SelectObject(dc,pen);
            RoundRect(dc,box.left,box.top,box.right,box.bottom,6,6);
            SelectObject(dc,ob); SelectObject(dc,op); DeleteObject(b); DeleteObject(pen);
            wchar_t txt[128]; GetWindowTextW(h,txt,128);
            SetBkMode(dc,TRANSPARENT); SelectObject(dc,fLabel); SetTextColor(dc,UiText());
            RECT tr{30,0,r.right,r.bottom};
            DrawTextW(dc,txt,-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
            return TRUE;
        }
        // push buttons
        { HBRUSH bgB=CreateSolidBrush(UiBg()); FillRect(dc,&r,bgB); DeleteObject(bgB); }
        bool save=(id==ID_SAVE);
        HBRUSH b=CreateSolidBrush(save?ACCENT:(g_darkSettings?RGB(50,50,58):RGB(235,235,235)));
        HPEN pen=CreatePen(PS_SOLID,1,UiLine());
        HGDIOBJ ob=SelectObject(dc,b), op=SelectObject(dc,pen);
        RoundRect(dc,r.left,r.top,r.right,r.bottom,12,12);
        SelectObject(dc,ob); SelectObject(dc,op); DeleteObject(b); DeleteObject(pen);
        wchar_t txt[128]; GetWindowTextW(h,txt,128);
        SetBkMode(dc,TRANSPARENT); SelectObject(dc,fLabel);
        SetTextColor(dc,save?RGB(0,0,0):UiText());
        DrawTextW(dc,txt,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        return TRUE;
    }
    if ((msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT) ) {
        HDC dc=(HDC)wp; SetTextColor(dc,UiText());
        SetBkColor(dc, msg==WM_CTLCOLOREDIT?UiField():UiCard());
        static HBRUSH cardB=nullptr, fieldB=nullptr; static bool lastDark=true;
        if(!cardB || lastDark!=g_darkSettings){
            if(cardB) DeleteObject(cardB); if(fieldB) DeleteObject(fieldB);
            cardB=CreateSolidBrush(UiCard()); fieldB=CreateSolidBrush(UiField()); lastDark=g_darkSettings;
        }
        return (LRESULT)(msg==WM_CTLCOLOREDIT?fieldB:cardB);
    }
    if (msg == WM_COMMAND) {
        int id = LOWORD(wp);
        if (id>=ID_CPU && id<=ID_FPS && HIWORD(wp)==BN_CLICKED){
            HWND h=GetDlgItem(hwnd,id);
            SetWindowLongPtrW(h,GWLP_USERDATA, GetWindowLongPtrW(h,GWLP_USERDATA)?0:1);
            InvalidateRect(h,nullptr,TRUE);
            if(id==ID_DARK){ g_darkSettings=GetCheck(ID_DARK); InvalidateRect(hwnd,nullptr,TRUE);
                EnumChildWindows(hwnd,[](HWND c,LPARAM){InvalidateRect(c,nullptr,TRUE);return TRUE;},0); }
            return 0;
        }
        if (id == ID_TEXTCOLOR || id == ID_BGCOLOR) {
            CHOOSECOLORW cc{sizeof(cc)}; static COLORREF custom[16];
            cc.hwndOwner = hwnd; cc.lpCustColors = custom; cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            cc.rgbResult = (id == ID_TEXTCOLOR) ? g_textColor : g_bgColor;
            if (ChooseColorW(&cc)) {
                if (id == ID_TEXTCOLOR) g_textColor = cc.rgbResult; else g_bgColor = cc.rgbResult;
                InvalidateRect(g_hwnd, nullptr, TRUE);
            }
        } else if (id == ID_FONT) {
            CHOOSEFONTW cf{sizeof(cf)}; cf.hwndOwner = hwnd; cf.lpLogFont = &g_lf;
            cf.Flags = CF_INITTOLOGFONTSTRUCT | CF_SCREENFONTS;
            if (ChooseFontW(&cf)) { ApplyFont(); ResizeOverlay(); InvalidateRect(g_hwnd, nullptr, TRUE); }
        } else if (id == ID_SAVE) {
            g_showCPU=GetCheck(ID_CPU); g_showGPU=GetCheck(ID_GPU); g_showRAM=GetCheck(ID_RAM);
            g_showVRAM=GetCheck(ID_VRAM); g_showDisk=GetCheck(ID_DISK); g_showNet=GetCheck(ID_NET);
            g_showBattery=GetCheck(ID_BATT); g_showUptime=GetCheck(ID_UP); g_showDiskFree=GetCheck(ID_FREE);
            g_showTemp=GetCheck(ID_TEMP); g_showCommit=GetCheck(ID_COMMIT);
            g_showProc=GetCheck(ID_PROC); g_showGpuClock=GetCheck(ID_GPUCLK); g_showFps=GetCheck(ID_FPS); UpdateFpsThread();
            g_darkSettings=GetCheck(ID_DARK);
            SetAutostart(GetCheck(ID_AUTOSTART));
            { wchar_t b[128]; GetDlgItemTextW(g_setWnd,ID_HKSHOW,b,128); g_hkShow=b;
              GetDlgItemTextW(g_setWnd,ID_HKHIDE,b,128); g_hkHide=b;
              GetDlgItemTextW(g_setWnd,ID_HKSET,b,128); g_hkSettings=b; }
            g_alarmOn=GetCheck(ID_ALARM); g_alarmSound=GetCheck(ID_SOUND);
            g_alpha=max(40,min(255,GetNum(ID_ALPHA,200)));
            g_intervalMs=max(250,min(10000,GetNum(ID_INTERVAL,1000)));
            g_thCpuTemp=max(40,min(120,GetNum(ID_THCPU,85)));
            g_thGpuTemp=max(40,min(120,GetNum(ID_THGPU,85)));
            SetLayeredWindowAttributes(g_hwnd,0,(BYTE)g_alpha,LWA_ALPHA);
            KillTimer(g_hwnd,1); SetTimer(g_hwnd,1,g_intervalMs,nullptr);
            SaveConfig(); UpdateFpsThread(); RegisterHotkeys(); ResizeOverlay(); InvalidateRect(g_hwnd,nullptr,TRUE);
            DestroyWindow(hwnd); g_setWnd=nullptr; EmptyWorkingSet(GetCurrentProcess());
        } else if (id == ID_CLOSE) { DestroyWindow(hwnd); g_setWnd=nullptr; }
        return 0;
    }
    if (msg == WM_CLOSE) { DestroyWindow(hwnd); g_setWnd=nullptr; return 0; }
    if (msg == WM_DESTROY) { g_setWnd=nullptr; return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static void OpenSettings() {
    if (g_setWnd) { SetForegroundWindow(g_setWnd); return; }
    MakeUiFonts();
    static bool reg=false;
    if (!reg) { WNDCLASSW wc{}; wc.lpfnWndProc=SetProc; wc.hInstance=g_inst;
        wc.lpszClassName=L"SysOverlaySettings"; wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        RegisterClassW(&wc); reg=true; }
    RECT wr{0,0,660,1024}; AdjustWindowRect(&wr,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE);
    g_setWnd=CreateWindowExW(WS_EX_TOPMOST,L"SysOverlaySettings",L"SysOverlay Settings",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,200,20,wr.right-wr.left,wr.bottom-wr.top,nullptr,nullptr,g_inst,nullptr);
    auto label=[&](const wchar_t* t,int x,int y,int w,bool grey=false){
        HWND h=MkCtrl(L"STATIC",t,SS_LEFT,x,y,w,24,0);
        SendMessageW(h,WM_SETFONT,(WPARAM)fLabel,0); (void)grey; };
    auto check=[&](const wchar_t* t,int x,int y,int id,bool v){
        HWND h=MkCtrl(L"BUTTON",t,BS_OWNERDRAW,x,y,250,28,id);
        SetWindowLongPtrW(h,GWLP_USERDATA,v?1:0); };
    auto button=[&](const wchar_t* t,int x,int y,int w,int id){
        MkCtrl(L"BUTTON",t,BS_OWNERDRAW,x,y,w,36,id); };
    auto field=[&](int x,int y,int w,int id,const std::wstring& val,bool numeric){
        HWND h=MkCtrl(L"EDIT",val.c_str(),WS_BORDER|ES_CENTER|(numeric?ES_NUMBER:0),x,y,w,32,id);
        SendMessageW(h,WM_SETFONT,(WPARAM)fField,0);
        SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(4,4));
        RECT er{2,8,w-2,32}; SendMessageW(h,EM_SETRECT,0,(LPARAM)&er);
        HRGN rgn=CreateRoundRectRgn(0,0,w+1,33,12,12); SetWindowRgn(h,rgn,TRUE); };
    auto numField=[&](int x,int y,int w,int id,int v){ wchar_t b[32]; swprintf(b,32,L"%d",v); field(x,y,w,id,b,true); };

    // SHOW INFORMATION
    int y=g_groups[0].y+48;
    struct Item{const wchar_t* t; int id; bool v;};
    Item items[]={{L"CPU %",ID_CPU,g_showCPU},{L"GPU %",ID_GPU,g_showGPU},
        {L"RAM % + GB",ID_RAM,g_showRAM},{L"VRAM used",ID_VRAM,g_showVRAM},
        {L"Temperature",ID_TEMP,g_showTemp},{L"GPU clock / fan",ID_GPUCLK,g_showGpuClock},
        {L"Disk activity %",ID_DISK,g_showDisk},{L"Network MB/s",ID_NET,g_showNet},
        {L"Commit memory",ID_COMMIT,g_showCommit},{L"Process count",ID_PROC,g_showProc},
        {L"Battery",ID_BATT,g_showBattery},{L"C: free space",ID_FREE,g_showDiskFree},
        {L"Uptime",ID_UP,g_showUptime},{L"FPS (main screen)",ID_FPS,g_showFps}};
    for(int i=0;i<14;i++) check(items[i].t, 44+(i%2)*305, y+(i/2)*28, items[i].id, items[i].v);

    // APPEARANCE
    y=g_groups[1].y+48;
    button(L"Text color",44,y,185,ID_TEXTCOLOR);
    button(L"Background",245,y,185,ID_BGCOLOR);
    button(L"Font",446,y,170,ID_FONT);
    label(L"Opacity",44,y+56,130); numField(190,y+50,110,ID_ALPHA,g_alpha);
    label(L"(40-255, lower = see-through)",320,y+56,300);
    label(L"Update interval",44,y+98,140); numField(190,y+92,110,ID_INTERVAL,g_intervalMs);
    label(L"ms (1000 = 1 second)",320,y+98,260);
    check(L"Dark mode",44,y+134,ID_DARK,g_darkSettings);

    // ALARM
    y=g_groups[2].y+48;
    check(L"Enable alarm",44,y,ID_ALARM,g_alarmOn);
    check(L"Play sound",350,y,ID_SOUND,g_alarmSound);
    const wchar_t* lim[2]={L"CPU temp \u00b0C",L"GPU temp \u00b0C"};
    int limId[2]={ID_THCPU,ID_THGPU}; int limV[2]={g_thCpuTemp,g_thGpuTemp};
    for(int i=0;i<2;i++){ int x=140+i*220;
        HWND h=MkCtrl(L"STATIC",lim[i],SS_CENTER,x,y+38,170,24,0);
        SendMessageW(h,WM_SETFONT,(WPARAM)fLabel,0);
        numField(x+30,y+68,110,limId[i],limV[i]); }

    // HOTKEYS (blank by default)
    y=g_groups[3].y+48;
    const wchar_t* hkT[3]={L"Show",L"Hide",L"Settings"};
    int hkId[3]={ID_HKSHOW,ID_HKHIDE,ID_HKSET};
    std::wstring hkV[3]={g_hkShow,g_hkHide,g_hkSettings};
    for(int i=0;i<3;i++){ int x=44+i*200;
        HWND h=MkCtrl(L"STATIC",hkT[i],SS_CENTER,x,y,170,24,0);
        SendMessageW(h,WM_SETFONT,(WPARAM)fLabel,0);
        field(x,y+30,170,hkId[i],hkV[i],false); }
    check(L"Start with Windows",44,y+82,ID_AUTOSTART,GetAutostart());

    button(L"Cancel",400,950,110,ID_CLOSE);
    button(L"Save",522,950,110,ID_SAVE);
    ShowWindow(g_setWnd,SW_SHOW);
}
// ---------- main window ----------
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_HOTKEY:
        if (wp == 1) { ShowWindow(hwnd, SW_SHOWNOACTIVATE); SetWindowPos(hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
        else if (wp == 2) ShowWindow(hwnd, SW_HIDE);
        else if (wp == 3) OpenSettings();
        return 0;
    case WM_TIMER:
        UpdateMetrics(); CheckAlarms(); ResizeOverlay(); InvalidateRect(hwnd, nullptr, TRUE);
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;
    case WM_PAINT: Paint(hwnd); return 0;
    case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}; RECT r; GetWindowRect(hwnd,&r);
        const int B=9; bool L=pt.x<r.left+B, R=pt.x>=r.right-B, T=pt.y<r.top+B, Bo=pt.y>=r.bottom-B;
        if(T&&L) return HTTOPLEFT; if(T&&R) return HTTOPRIGHT;
        if(Bo&&L) return HTBOTTOMLEFT; if(Bo&&R) return HTBOTTOMRIGHT;
        if(L) return HTLEFT; if(R) return HTRIGHT; if(T) return HTTOP; if(Bo) return HTBOTTOM;
        return HTCLIENT; }
    case WM_ENTERSIZEMOVE: g_resizing=true; return 0;
    case WM_EXITSIZEMOVE: g_resizing=false; SaveConfig(); return 0;
    case WM_SIZE:
        if(g_resizing && wp!=SIZE_MINIMIZED){
            // scale text with box width relative to a 320px baseline at scale 1
            double ns=max(0.5,min(3.0,LOWORD(lp)/320.0));
            if(fabs(ns-g_scale)>0.02){ g_scale=ns; ApplyFont(); InvalidateRect(hwnd,nullptr,TRUE); }
        }
        return 0;
    case WM_LBUTTONDOWN: ReleaseCapture(); SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0); return 0;
    case WM_LBUTTONDBLCLK: OpenSettings(); return 0;
    case WM_RBUTTONUP: {
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, 1, L"Settings...");
        HMENU pos = CreatePopupMenu();
        AppendMenuW(pos, MF_STRING, 10, L"Top-left");
        AppendMenuW(pos, MF_STRING, 11, L"Top-right");
        AppendMenuW(pos, MF_STRING, 12, L"Bottom-left");
        AppendMenuW(pos, MF_STRING, 13, L"Bottom-right");
        AppendMenuW(pos, MF_STRING, 14, L"Top-center");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)pos, L"Position");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, 3, L"Exit");
        POINT pt; GetCursorPos(&pt); SetForegroundWindow(hwnd);
        int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
        DestroyMenu(m);
        if (cmd == 1) OpenSettings();
        else if (cmd >= 10 && cmd <= 14) {
            RECT wa = ChosenWorkArea();
            RECT r; GetWindowRect(hwnd, &r); int w = r.right - r.left, h = r.bottom - r.top, mgn = 12;
            int px = wa.left + mgn, py = wa.top + mgn;
            if (cmd == 11 || cmd == 13) px = wa.right - w - mgn;
            if (cmd == 12 || cmd == 13) py = wa.bottom - h - mgn;
            if (cmd == 14) px = wa.left + (wa.right - wa.left - w) / 2;
            SetWindowPos(hwnd, HWND_TOPMOST, px, py, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        }
        else if (cmd == 3) DestroyWindow(hwnd);
        return 0; }
    case WM_MOVE: { RECT r; GetWindowRect(hwnd, &r); IniSet(L"x", r.left); IniSet(L"y", r.top); return 0; }
    case WM_DESTROY: SaveConfig(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_inst = inst;
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"SysOverlaySingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    LoadConfig(); UpdateFpsThread(); ApplyFont(); InitPdh(); InitNvml(); UpdateMetrics();
    WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.lpszClassName = L"SysOverlay";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.style = CS_DBLCLKS;
    RegisterClassW(&wc);
    int x = IniGet(L"x", 30), y = IniGet(L"y", 30);
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW, L"SysOverlay", L"SysOverlay",
        WS_POPUP, x, y, 320, 140, nullptr, nullptr, inst, nullptr);
    SetLayeredWindowAttributes(g_hwnd, 0, (BYTE)g_alpha, LWA_ALPHA);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE); RegisterHotkeys();
    ResizeOverlay();
    SetTimer(g_hwnd, 1, g_intervalMs, nullptr);
    MSG m; while (GetMessageW(&m, nullptr, 0, 0)) { TranslateMessage(&m); DispatchMessageW(&m); }
    CloseHandle(mutex);
    return 0;
}
