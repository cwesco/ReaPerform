#define REAPERAPI_IMPLEMENT
#include "reaper_plugin.h"
#include "reaper_plugin_functions.h"

#ifdef _WIN32
#include <windows.h>
#else
#include "swell.h"
#endif

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include "clip_launcher.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#ifdef __APPLE__
extern bool RclMac_IsFloatingWindowOpen();
extern void RclMac_ToggleFloatingWindow();
#endif

namespace
{
REAPER_PLUGIN_HINSTANCE g_hInst = nullptr;
HWND g_mainHwnd = nullptr;
HWND g_launcherHwnd = nullptr;
int g_cmdToggleWindow = 0;
gaccel_register_t g_accelToggleWindow {};
custom_action_register_t g_customActionToggleWindow {};

void* (*g_Register)(const char* name, void* infostruct) = nullptr;

constexpr int kDefaultTracks = 8;
constexpr int kDefaultScenes = 8;
constexpr int kHeaderHeight = 42;
constexpr int kRowHeight = 28;
constexpr int kSceneColWidth = 96;
constexpr int kTimerId = 101;
constexpr const char* kWndClassName = "ReaperClipLauncherFloatingWndClass";

rcl::RealtimeSyncState g_rt;
std::vector<rcl::TrackColumnModel> g_tracks;
uint64_t g_lastHandledRequestSeq = 0;
uint64_t g_lastHandledFiredSeq = 0;

void BootLog(const char* line)
{
#ifndef _WIN32
    if (FILE* f = std::fopen("/tmp/reaper_clip_launcher_boot.log", "a"))
    {
        std::fprintf(f, "%s\n", line);
        std::fclose(f);
    }
#else
    (void)line;
#endif
}

void* RegisterPluginItem(const char* name, void* infostruct)
{
    if (g_Register)
        return g_Register(name, infostruct);
    if (plugin_register)
        return reinterpret_cast<void*>(static_cast<intptr_t>(plugin_register(name, infostruct)));
    return nullptr;
}

ReaProject* ActiveProject()
{
    if (!EnumProjects)
        return nullptr;
    return EnumProjects(-1, nullptr, 0);
}

void SyncGridFromProject()
{
    if (!CountTracks || !GetTrack || !GetSetMediaTrackInfo_String ||
        !CountTrackMediaItems || !GetTrackMediaItem || !GetActiveTake ||
        !GetSetMediaItemTakeInfo_String)
    {
        return;
    }

    ReaProject* proj = ActiveProject();
    const int numTracks = (std::min)(CountTracks(proj), 32);
    const int targetCols = (std::max)(numTracks, 1);

    if (static_cast<int>(g_tracks.size()) != targetCols)
        g_tracks.resize(targetCols);

    for (int t = 0; t < targetCols; ++t)
    {
        auto& col = g_tracks[t];
        col.trackIndex = t;
        if (static_cast<int>(col.slots.size()) != kDefaultScenes)
            col.slots.resize(kDefaultScenes);

        MediaTrack* tr = GetTrack(proj, t);
        if (!tr)
        {
            col.name = "Track " + std::to_string(t + 1);
            for (int s = 0; s < kDefaultScenes; ++s)
            {
                col.slots[s].name.clear();
                col.slots[s].itemIndex = -1;
            }
            continue;
        }

        char buf[128] = {};
        GetSetMediaTrackInfo_String(tr, "P_NAME", buf, false);
        col.name = (buf[0] != '\0') ? std::string(buf) : ("Track " + std::to_string(t + 1));

        const int numItems = CountTrackMediaItems(tr);
        for (int s = 0; s < kDefaultScenes; ++s)
        {
            auto& slot = col.slots[s];
            if (s < numItems)
            {
                MediaItem* item = GetTrackMediaItem(tr, s);
                MediaItem_Take* take = item ? GetActiveTake(item) : nullptr;
                char takeName[128] = {};
                if (take)
                    GetSetMediaItemTakeInfo_String(take, "P_NAME", takeName, false);

                slot.itemIndex = s;
                slot.name = (takeName[0] != '\0') ? std::string(takeName) : ("Clip " + std::to_string(s + 1));
            }
            else
            {
                slot.itemIndex = -1;
                slot.name.clear();
            }
        }
    }
}

void QueueLaunch(int trackIdx, int slotIdx, bool isScene, bool isStopAll)
{
    ReaProject* proj = ActiveProject();

    for (int t = 0; t < static_cast<int>(g_tracks.size()); ++t)
    {
        if (!isStopAll && !isScene && t != trackIdx)
            continue;

        for (int s = 0; s < static_cast<int>(g_tracks[t].slots.size()); ++s)
        {
            auto& slot = g_tracks[t].slots[s];
            slot.playQueued = false;
            slot.stopQueued = false;

            if (isStopAll)
            {
                if (slot.isPlaying)
                    slot.stopQueued = true;
            }
            else if (slotIdx < 0)
            {
                if (slot.isPlaying)
                    slot.stopQueued = true;
            }
            else if (s == slotIdx && slot.itemIndex >= 0)
            {
                slot.playQueued = true;
            }
            else if (slot.isPlaying)
            {
                slot.stopQueued = true;
            }
        }
    }

    if (GetPlayStateEx && TimeMap2_timeToBeats && TimeMap2_beatsToTime &&
        SetEditCurPos2 && CSurf_OnPlay)
    {
        if ((GetPlayStateEx(proj) & 1) == 0 && !isStopAll && slotIdx >= 0)
        {
            const double curPos = GetCursorPositionEx ? GetCursorPositionEx(proj) : 0.0;
            int measures = 0;
            TimeMap2_timeToBeats(proj, curPos, &measures, nullptr, nullptr, nullptr);
            const double barStart = TimeMap2_beatsToTime(proj, 0.0, &measures);
            SetEditCurPos2(proj, barStart, true, false);
            CSurf_OnPlay();
        }
    }

    const int flags = (isScene ? 1 : 0) | (isStopAll ? 2 : 0);
    g_rt.reqTrack.store(trackIdx, std::memory_order_relaxed);
    g_rt.reqSlot.store(slotIdx, std::memory_order_relaxed);
    g_rt.reqFlags.store(flags, std::memory_order_relaxed);
    g_rt.requestSeq.fetch_add(1, std::memory_order_release);
}

void OnAudioBuffer(bool isPostProc, int numFrames, int numChannels,
                   double srate, double* buffer, double* sampleClock,
                   double* projTime, int* isPlaying, double* tempoOut,
                   int* ppsOut, int* isRecording)
{
    (void)isPostProc;
    (void)numChannels;
    (void)buffer;
    (void)sampleClock;
    (void)ppsOut;
    (void)isRecording;

    if (!projTime || !tempoOut || srate <= 0.0 || *tempoOut <= 0.0)
        return;

    const double beatsPerSec = (*tempoOut) / 60.0;
    const double curBeat = (*projTime) * beatsPerSec;
    g_rt.lastBeatPos.store(curBeat, std::memory_order_relaxed);

    const uint64_t reqSeq = g_rt.requestSeq.load(std::memory_order_acquire);
    if (reqSeq == g_lastHandledRequestSeq)
        return;

    const auto qMode = static_cast<rcl::QuantisationMode>(g_rt.quantMode.load(std::memory_order_relaxed));
    const double qBeats = rcl::quantBeatsForMode(qMode, 4.0);
    const double blockBeats = (static_cast<double>(numFrames) / srate) * beatsPerSec;

    bool shouldFire = false;
    if (qBeats <= 0.0 || !isPlaying || ((*isPlaying & 1) == 0))
    {
        shouldFire = true;
    }
    else
    {
        const double offset = rcl::computeLaunchOffsetBeats(curBeat, qBeats, std::nullopt);
        g_rt.targetBeatPos.store(curBeat + offset, std::memory_order_relaxed);
        if (offset <= blockBeats)
            shouldFire = true;
    }

    if (shouldFire)
    {
        g_lastHandledRequestSeq = reqSeq;
        g_rt.firedTrack.store(g_rt.reqTrack.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_rt.firedSlot.store(g_rt.reqSlot.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_rt.firedFlags.store(g_rt.reqFlags.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_rt.targetBeatPos.store(-1.0, std::memory_order_relaxed);
        g_rt.firedSeq.fetch_add(1, std::memory_order_release);
    }
}

void ExecuteFiredTransitionOnMainThread()
{
    const uint64_t firedSeq = g_rt.firedSeq.load(std::memory_order_acquire);
    if (firedSeq == g_lastHandledFiredSeq)
        return;

    g_lastHandledFiredSeq = firedSeq;

    const int targetTrack = g_rt.firedTrack.load(std::memory_order_relaxed);
    const int targetSlot = g_rt.firedSlot.load(std::memory_order_relaxed);
    const int flags = g_rt.firedFlags.load(std::memory_order_relaxed);
    const bool isScene = (flags & 1) != 0;
    const bool isStopAll = (flags & 2) != 0;

    if (!CountTrackMediaItems || !GetTrackMediaItem || !SetMediaItemInfo_Value ||
        !Undo_BeginBlock2 || !Undo_EndBlock2)
    {
        return;
    }

    ReaProject* proj = ActiveProject();
    Undo_BeginBlock2(proj);

    for (int t = 0; t < static_cast<int>(g_tracks.size()); ++t)
    {
        if (!isStopAll && !isScene && t != targetTrack)
            continue;

        MediaTrack* tr = GetTrack ? GetTrack(proj, t) : nullptr;
        const int numItems = tr ? CountTrackMediaItems(tr) : 0;

        for (int s = 0; s < static_cast<int>(g_tracks[t].slots.size()); ++s)
        {
            auto& slot = g_tracks[t].slots[s];
            slot.playQueued = false;
            slot.stopQueued = false;

            const bool activate = (!isStopAll && targetSlot >= 0 && s == targetSlot && slot.itemIndex >= 0);
            slot.isPlaying = activate;

            if (tr && s < numItems)
            {
                if (MediaItem* item = GetTrackMediaItem(tr, s))
                    SetMediaItemInfo_Value(item, "B_MUTE", activate ? 0.0 : 1.0);
            }
        }
    }

    if (UpdateArrange)
        UpdateArrange();
    Undo_EndBlock2(proj, "Clip Launcher: Trigger Slot/Scene", -1);
}

#ifdef _WIN32
void PaintLauncher(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    if (!hdc)
        return;

    RECT client {};
    GetClientRect(hwnd, &client);
    const int width = (std::max)(static_cast<int>(client.right - client.left), 200);
    const int height = (std::max)(static_cast<int>(client.bottom - client.top), 120);

    HBRUSH bgBrush = CreateSolidBrush(RGB(34, 36, 40));
    FillRect(hdc, &client, bgBrush);
    DeleteObject(bgBrush);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(235, 238, 242));

    RECT topBar { 0, 0, width, kHeaderHeight };
    HBRUSH topBrush = CreateSolidBrush(RGB(46, 49, 55));
    FillRect(hdc, &topBar, topBrush);
    DeleteObject(topBrush);

    const auto qMode = static_cast<rcl::QuantisationMode>(g_rt.quantMode.load(std::memory_order_relaxed));
    char headerText[160];
    std::snprintf(headerText, sizeof(headerText), "  Clip Launcher  |  Quant: %s (click to cycle)  |  Beat: %.2f",
                  rcl::quantModeLabel(qMode), g_rt.lastBeatPos.load(std::memory_order_relaxed));
    DrawText(hdc, headerText, -1, &topBar, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const int numCols = (std::max)(static_cast<int>(g_tracks.size()), 1);
    const int colWidth = (std::max)((width - kSceneColWidth) / numCols, 72);

    RECT stopAllRect { 2, kHeaderHeight + 2, kSceneColWidth - 2, kHeaderHeight + kRowHeight - 2 };
    HBRUSH stopBrush = CreateSolidBrush(RGB(90, 52, 52));
    FillRect(hdc, &stopAllRect, stopBrush);
    DeleteObject(stopBrush);
    DrawText(hdc, "Stop All", -1, &stopAllRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    for (int s = 0; s < kDefaultScenes; ++s)
    {
        const int y = kHeaderHeight + (s + 1) * kRowHeight;
        RECT sceneRect { 2, y + 2, kSceneColWidth - 2, y + kRowHeight - 2 };
        HBRUSH scBrush = CreateSolidBrush(RGB(56, 60, 68));
        FillRect(hdc, &sceneRect, scBrush);
        DeleteObject(scBrush);

        char scLabel[32];
        std::snprintf(scLabel, sizeof(scLabel), "> Scene %d", s + 1);
        DrawText(hdc, scLabel, -1, &sceneRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    for (int t = 0; t < static_cast<int>(g_tracks.size()); ++t)
    {
        const int x = kSceneColWidth + t * colWidth;
        RECT trHdr { x + 2, kHeaderHeight + 2, x + colWidth - 2, kHeaderHeight + kRowHeight - 2 };
        HBRUSH hdrBrush = CreateSolidBrush(RGB(52, 56, 64));
        FillRect(hdc, &trHdr, hdrBrush);
        DeleteObject(hdrBrush);

        std::string hdr = "[x] " + g_tracks[t].name;
        DrawText(hdc, hdr.c_str(), -1, &trHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        for (int s = 0; s < static_cast<int>(g_tracks[t].slots.size()); ++s)
        {
            const auto& slot = g_tracks[t].slots[s];
            const int y = kHeaderHeight + (s + 1) * kRowHeight;
            RECT cellRect { x + 2, y + 2, x + colWidth - 2, y + kRowHeight - 2 };

            COLORREF cellColor = RGB(42, 45, 50);
            if (slot.playQueued)
                cellColor = RGB(214, 134, 42);
            else if (slot.stopQueued)
                cellColor = RGB(74, 128, 204);
            else if (slot.isPlaying)
                cellColor = RGB(66, 174, 96);
            else if (slot.itemIndex >= 0)
                cellColor = RGB(68, 76, 88);

            HBRUSH cellBrush = CreateSolidBrush(cellColor);
            FillRect(hdc, &cellRect, cellBrush);
            DeleteObject(cellBrush);

            if (slot.itemIndex >= 0)
            {
                std::string label = "> " + slot.name;
                DrawText(hdc, label.c_str(), -1, &cellRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }
    }

    (void)height;
    EndPaint(hwnd, &ps);
}

void HandleLeftClick(HWND hwnd, int x, int y)
{
    RECT client {};
    GetClientRect(hwnd, &client);
    const int width = (std::max)(static_cast<int>(client.right - client.left), 200);
    const int numCols = (std::max)(static_cast<int>(g_tracks.size()), 1);
    const int colWidth = (std::max)((width - kSceneColWidth) / numCols, 72);

    if (y < kHeaderHeight)
    {
        const int cur = g_rt.quantMode.load(std::memory_order_relaxed);
        const int next = (cur + 1) % 7;
        g_rt.quantMode.store(next, std::memory_order_relaxed);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }

    const int row = (y - kHeaderHeight) / kRowHeight;
    if (row < 0 || row > kDefaultScenes)
        return;

    if (x < kSceneColWidth)
    {
        if (row == 0)
            QueueLaunch(-1, -1, false, true);
        else
            QueueLaunch(-1, row - 1, true, false);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }

    const int trackIdx = (x - kSceneColWidth) / colWidth;
    if (trackIdx < 0 || trackIdx >= static_cast<int>(g_tracks.size()))
        return;

    if (row == 0)
        QueueLaunch(trackIdx, -1, false, false);
    else
        QueueLaunch(trackIdx, row - 1, false, false);

    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK LauncherWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
        case WM_CREATE:
            SyncGridFromProject();
            SetTimer(hwnd, kTimerId, 40, nullptr);
            return 0;

        case WM_TIMER:
            if (wParam == kTimerId)
            {
                SyncGridFromProject();
                ExecuteFiredTransitionOnMainThread();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONDOWN:
            HandleLeftClick(hwnd, static_cast<int>(static_cast<short>(LOWORD(lParam))),
                            static_cast<int>(static_cast<short>(HIWORD(lParam))));
            return 0;

        case WM_PAINT:
            PaintLauncher(hwnd);
            return 0;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerId);
            if (hwnd == g_launcherHwnd)
                g_launcherHwnd = nullptr;
            return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}
#endif

HWND EnsureMainHwnd()
{
    if (!g_mainHwnd && GetMainHwnd)
        g_mainHwnd = GetMainHwnd();
    return g_mainHwnd;
}

void ToggleLauncherWindow()
{
#ifdef _WIN32
    if (g_launcherHwnd)
    {
        DestroyWindow(g_launcherHwnd);
        g_launcherHwnd = nullptr;
        return;
    }

    SyncGridFromProject();
    HWND owner = EnsureMainHwnd();
    const int x = 140;
    const int y = 120;
    const int w = 720;
    const int h = kHeaderHeight + (kDefaultScenes + 1) * kRowHeight + 12;

    static bool classRegistered = false;
    if (!classRegistered)
    {
        WNDCLASS wc {};
        wc.lpfnWndProc = LauncherWndProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = kWndClassName;
        RegisterClass(&wc);
        classRegistered = true;
    }

    g_launcherHwnd = CreateWindowEx(WS_EX_TOOLWINDOW, kWndClassName, "Clip Launcher",
                                    WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_VISIBLE,
                                    x, y, w, h,
                                    owner, nullptr, g_hInst, nullptr);
    if (g_launcherHwnd)
    {
        ShowWindow(g_launcherHwnd, SW_SHOW);
        SetForegroundWindow(g_launcherHwnd);
        InvalidateRect(g_launcherHwnd, nullptr, FALSE);
    }
#elif defined(__APPLE__)
    (void)EnsureMainHwnd();
    (void)kWndClassName;
    (void)kHeaderHeight;
    (void)kRowHeight;
    (void)kSceneColWidth;
    (void)kTimerId;
    (void)g_launcherHwnd;
    SyncGridFromProject();
    RclMac_ToggleFloatingWindow();
#else
    (void)EnsureMainHwnd();
    (void)kWndClassName;
    (void)kHeaderHeight;
    (void)kRowHeight;
    (void)kSceneColWidth;
    (void)kTimerId;
    (void)g_launcherHwnd;
    SyncGridFromProject();
    ExecuteFiredTransitionOnMainThread();
#endif
}

bool OnCommand(int command, int flag)
{
    (void)flag;
    if (command != 0 && command == g_cmdToggleWindow)
    {
        ToggleLauncherWindow();
        return true;
    }
    return false;
}

int OnToggleAction(int command)
{
    if (command != 0 && command == g_cmdToggleWindow)
    {
#ifdef _WIN32
        return g_launcherHwnd ? 1 : 0;
#elif defined(__APPLE__)
        return RclMac_IsFloatingWindowOpen() ? 1 : 0;
#else
        return 0;
#endif
    }
    return -1;
}

bool OnHookCustomMenu(const char* menustr, HMENU hMenu, int flag)
{
    (void)flag;
    if (!menustr || !hMenu || g_cmdToggleWindow == 0)
        return false;

    if (std::strcmp(menustr, "Main extensions") == 0 || std::strcmp(menustr, "Extensions") == 0)
    {
#ifdef _WIN32
        const bool isChecked = (g_launcherHwnd != nullptr);
#elif defined(__APPLE__)
        const bool isChecked = RclMac_IsFloatingWindowOpen();
#else
        const bool isChecked = false;
#endif
        const UINT state = isChecked ? MF_CHECKED : MF_UNCHECKED;
        InsertMenu(hMenu, -1, MF_BYPOSITION | MF_STRING | state,
                   static_cast<UINT_PTR>(g_cmdToggleWindow), "Clip Launcher");
        return true;
    }
    return false;
}
} // namespace

#ifdef __APPLE__
void RclMac_PollMainThread()
{
    SyncGridFromProject();
    ExecuteFiredTransitionOnMainThread();
}

void RclMac_OnToggleQuantMode()
{
    const int cur = g_rt.quantMode.load(std::memory_order_relaxed);
    g_rt.quantMode.store((cur + 1) % 7, std::memory_order_relaxed);
}

void RclMac_OnClickCell(int trackIdx, int slotIdx, bool isScene, bool isStopAll)
{
    QueueLaunch(trackIdx, slotIdx, isScene, isStopAll);
}

void RclMac_GetSnapshot(int* outQuantMode, double* outBeatPos,
                        std::vector<std::string>& outTrackNames,
                        std::vector<std::vector<std::string>>& outClipNames,
                        std::vector<std::vector<int>>& outClipStates)
{
    if (outQuantMode)
        *outQuantMode = g_rt.quantMode.load(std::memory_order_relaxed);
    if (outBeatPos)
        *outBeatPos = g_rt.lastBeatPos.load(std::memory_order_relaxed);

    const int numCols = (std::max)(static_cast<int>(g_tracks.size()), 1);
    outTrackNames.clear();
    outClipNames.clear();
    outClipStates.clear();
    outTrackNames.reserve(numCols);
    outClipNames.resize(numCols);
    outClipStates.resize(numCols);

    for (int t = 0; t < numCols; ++t)
    {
        if (t < static_cast<int>(g_tracks.size()))
        {
            outTrackNames.push_back(g_tracks[t].name);
            outClipNames[t].resize(kDefaultScenes);
            outClipStates[t].resize(kDefaultScenes, 0);
            for (int s = 0; s < kDefaultScenes; ++s)
            {
                if (s < static_cast<int>(g_tracks[t].slots.size()))
                {
                    const auto& slot = g_tracks[t].slots[s];
                    outClipNames[t][s] = slot.name;
                    if (slot.playQueued)
                        outClipStates[t][s] = 2;
                    else if (slot.stopQueued)
                        outClipStates[t][s] = 3;
                    else if (slot.isPlaying)
                        outClipStates[t][s] = 4;
                    else if (slot.itemIndex >= 0)
                        outClipStates[t][s] = 1;
                }
            }
        }
        else
        {
            outTrackNames.push_back("Track " + std::to_string(t + 1));
            outClipNames[t].resize(kDefaultScenes);
            outClipStates[t].resize(kDefaultScenes, 0);
        }
    }
}
#endif

extern "C" __attribute__((visibility("default"))) int REAPER_PLUGIN_ENTRYPOINT(
    REAPER_PLUGIN_HINSTANCE hInstance, reaper_plugin_info_t* rec)
{
    g_hInst = hInstance;
    BootLog("REAPER_PLUGIN_ENTRYPOINT invoked");

    if (!rec)
    {
        BootLog("rec is null -> unregistering hooks");
        RegisterPluginItem("-hookcustommenu", reinterpret_cast<void*>(&OnHookCustomMenu));
        RegisterPluginItem("-hookcommand", reinterpret_cast<void*>(&OnCommand));
        RegisterPluginItem("-toggleaction", reinterpret_cast<void*>(&OnToggleAction));
        RegisterPluginItem("-audiohook", reinterpret_cast<void*>(&OnAudioBuffer));
        if (g_accelToggleWindow.accel.cmd != 0)
            RegisterPluginItem("-gaccel", &g_accelToggleWindow);
        return 0;
    }

    if (!rec->GetFunc)
    {
        BootLog("rec->GetFunc is null -> returning 0");
        return 0;
    }

    g_Register = rec->Register;
    g_mainHwnd = rec->hwnd_main;

    // Load available REAPER API pointers without failing the entire extension if an optional symbol is absent.
    REAPERAPI_LoadAPI(rec->GetFunc);

    if (!g_Register)
    {
        g_Register = reinterpret_cast<void* (*)(const char*, void*)>(rec->GetFunc("plugin_register"));
    }

    g_tracks.resize(kDefaultTracks);

    void* cmdPtr = RegisterPluginItem("command_id", const_cast<char*>("REAPER_CLIP_LAUNCHER_TOGGLE"));
    g_cmdToggleWindow = static_cast<int>(reinterpret_cast<intptr_t>(cmdPtr));

    char cmdBuf[128];
    std::snprintf(cmdBuf, sizeof(cmdBuf), "command_id registered: %d", g_cmdToggleWindow);
    BootLog(cmdBuf);

    if (g_cmdToggleWindow != 0)
    {
        g_accelToggleWindow.accel.cmd = static_cast<WORD>(g_cmdToggleWindow);
        g_accelToggleWindow.accel.fVirt = 0;
        g_accelToggleWindow.accel.key = 0;
        g_accelToggleWindow.desc = "Clip Launcher: Toggle Floating Window";
        RegisterPluginItem("gaccel", &g_accelToggleWindow);

        g_customActionToggleWindow.idStr = "REAPER_CLIP_LAUNCHER_TOGGLE";
        g_customActionToggleWindow.name = "Clip Launcher: Toggle Floating Window";
        g_customActionToggleWindow.extra = nullptr;
        RegisterPluginItem("custom_action", &g_customActionToggleWindow);
    }

    if (AddExtensionsMainMenu)
        AddExtensionsMainMenu();

    RegisterPluginItem("hookcustommenu", reinterpret_cast<void*>(&OnHookCustomMenu));
    RegisterPluginItem("hookcommand", reinterpret_cast<void*>(&OnCommand));
    RegisterPluginItem("toggleaction", reinterpret_cast<void*>(&OnToggleAction));
    RegisterPluginItem("audiohook", reinterpret_cast<void*>(&OnAudioBuffer));

    if (ShowConsoleMsg)
        ShowConsoleMsg("REAPER Clip Launcher loaded.\n");
    else
        BootLog("ShowConsoleMsg symbol is null");

    BootLog("REAPER_PLUGIN_ENTRYPOINT returning 1");
    return 1;
}
