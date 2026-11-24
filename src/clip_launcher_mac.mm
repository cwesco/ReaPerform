#import <Cocoa/Cocoa.h>
#include <cstdio>
#include <string>
#include <vector>

namespace rcl
{
struct ClipSlotModel;
struct TrackColumnModel;
}

extern void RclMac_OnToggleQuantMode();
extern void RclMac_OnClickCell(int trackIdx, int slotIdx, bool isScene, bool isStopAll);
extern void RclMac_OnWindowClosed();
extern void RclMac_GetSnapshot(int* outQuantMode, double* outBeatPos,
                               std::vector<std::string>& outTrackNames,
                               std::vector<std::vector<std::string>>& outClipNames,
                               std::vector<std::vector<int>>& outClipStates);

@interface RclLauncherView : NSView
@end

@implementation RclLauncherView

- (BOOL)isFlipped
{
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect
{
    [super drawRect:dirtyRect];

    int quantMode = 4;
    double beatPos = 0.0;
    std::vector<std::string> trackNames;
    std::vector<std::vector<std::string>> clipNames;
    std::vector<std::vector<int>> clipStates; // 0=empty, 1=clip, 2=queuedPlay, 3=queuedStop, 4=playing
    RclMac_GetSnapshot(&quantMode, &beatPos, trackNames, clipNames, clipStates);

    const char* quantLabels[] = { "None", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" };
    const char* qLabel = (quantMode >= 0 && quantMode < 7) ? quantLabels[quantMode] : "1 Bar";

    NSRect bounds = [self bounds];
    [[NSColor colorWithCalibratedRed:0.13 green:0.14 blue:0.16 alpha:1.0] set];
    NSRectFill(bounds);

    const CGFloat headerH = 40.0;
    const CGFloat rowH = 28.0;
    const CGFloat sceneW = 96.0;
    const int numScenes = 8;
    const int numCols = trackNames.empty() ? 8 : static_cast<int>(trackNames.size());
    const CGFloat colW = MAX((bounds.size.width - sceneW) / numCols, 72.0);

    NSRect topRect = NSMakeRect(0.0, 0.0, bounds.size.width, headerH);
    [[NSColor colorWithCalibratedRed:0.18 green:0.19 blue:0.22 alpha:1.0] set];
    NSRectFill(topRect);

    char topBuf[160];
    std::snprintf(topBuf, sizeof(topBuf), "  Clip Launcher  |  Quant: %s (click to cycle)  |  Beat: %.2f", qLabel, beatPos);
    NSDictionary* attrs = @{
        NSFontAttributeName: [NSFont systemFontOfSize:12.0 weight:NSFontWeightMedium],
        NSForegroundColorAttributeName: [NSColor colorWithCalibratedWhite:0.93 alpha:1.0]
    };
    [[NSString stringWithUTF8String:topBuf] drawInRect:NSMakeRect(6.0, 10.0, bounds.size.width - 12.0, 22.0) withAttributes:attrs];

    NSRect stopRect = NSMakeRect(2.0, headerH + 2.0, sceneW - 4.0, rowH - 4.0);
    [[NSColor colorWithCalibratedRed:0.36 green:0.20 blue:0.20 alpha:1.0] set];
    NSRectFill(stopRect);
    [@"Stop All" drawInRect:NSMakeRect(stopRect.origin.x, stopRect.origin.y + 5.0, stopRect.size.width, 18.0) withAttributes:attrs];

    for (int s = 0; s < numScenes; ++s)
    {
        CGFloat y = headerH + (s + 1) * rowH;
        NSRect scRect = NSMakeRect(2.0, y + 2.0, sceneW - 4.0, rowH - 4.0);
        [[NSColor colorWithCalibratedRed:0.22 green:0.24 blue:0.27 alpha:1.0] set];
        NSRectFill(scRect);
        char scBuf[32];
        std::snprintf(scBuf, sizeof(scBuf), "> Scene %d", s + 1);
        [[NSString stringWithUTF8String:scBuf] drawInRect:NSMakeRect(scRect.origin.x + 6.0, scRect.origin.y + 5.0, scRect.size.width - 8.0, 18.0) withAttributes:attrs];
    }

    for (int t = 0; t < numCols; ++t)
    {
        CGFloat x = sceneW + t * colW;
        NSRect trRect = NSMakeRect(x + 2.0, headerH + 2.0, colW - 4.0, rowH - 4.0);
        [[NSColor colorWithCalibratedRed:0.20 green:0.22 blue:0.25 alpha:1.0] set];
        NSRectFill(trRect);
        std::string tName = (t < static_cast<int>(trackNames.size())) ? trackNames[t] : ("Track " + std::to_string(t + 1));
        std::string hdr = "[x] " + tName;
        [[NSString stringWithUTF8String:hdr.c_str()] drawInRect:NSMakeRect(trRect.origin.x + 6.0, trRect.origin.y + 5.0, trRect.size.width - 8.0, 18.0) withAttributes:attrs];

        for (int s = 0; s < numScenes; ++s)
        {
            CGFloat y = headerH + (s + 1) * rowH;
            NSRect cellRect = NSMakeRect(x + 2.0, y + 2.0, colW - 4.0, rowH - 4.0);
            int st = (t < static_cast<int>(clipStates.size()) && s < static_cast<int>(clipStates[t].size())) ? clipStates[t][s] : 0;
            std::string cName = (t < static_cast<int>(clipNames.size()) && s < static_cast<int>(clipNames[t].size())) ? clipNames[t][s] : "";

            NSColor* bg = [NSColor colorWithCalibratedRed:0.16 green:0.18 blue:0.20 alpha:1.0];
            if (st == 2)
                bg = [NSColor colorWithCalibratedRed:0.84 green:0.52 blue:0.16 alpha:1.0];
            else if (st == 3)
                bg = [NSColor colorWithCalibratedRed:0.29 green:0.50 blue:0.80 alpha:1.0];
            else if (st == 4)
                bg = [NSColor colorWithCalibratedRed:0.26 green:0.68 blue:0.38 alpha:1.0];
            else if (st == 1)
                bg = [NSColor colorWithCalibratedRed:0.27 green:0.30 blue:0.35 alpha:1.0];

            [bg set];
            NSRectFill(cellRect);

            if (!cName.empty())
            {
                std::string label = "> " + cName;
                [[NSString stringWithUTF8String:label.c_str()] drawInRect:NSMakeRect(cellRect.origin.x + 6.0, cellRect.origin.y + 5.0, cellRect.size.width - 8.0, 18.0) withAttributes:attrs];
            }
        }
    }
    (void)dirtyRect;
}

- (void)mouseDown:(NSEvent*)event
{
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    NSRect bounds = [self bounds];
    const CGFloat headerH = 40.0;
    const CGFloat rowH = 28.0;
    const CGFloat sceneW = 96.0;
    const int numScenes = 8;

    if (pt.y < headerH)
    {
        RclMac_OnToggleQuantMode();
        [self setNeedsDisplay:YES];
        return;
    }

    int row = static_cast<int>((pt.y - headerH) / rowH);
    if (row < 0 || row > numScenes)
        return;

    if (pt.x < sceneW)
    {
        if (row == 0)
            RclMac_OnClickCell(-1, -1, false, true);
        else
            RclMac_OnClickCell(-1, row - 1, true, false);
        [self setNeedsDisplay:YES];
        return;
    }

    int numCols = 8;
    {
        int q = 4;
        double b = 0.0;
        std::vector<std::string> tn;
        std::vector<std::vector<std::string>> cn;
        std::vector<std::vector<int>> cs;
        RclMac_GetSnapshot(&q, &b, tn, cn, cs);
        numCols = tn.empty() ? 8 : static_cast<int>(tn.size());
    }
    const CGFloat colW = MAX((bounds.size.width - sceneW) / numCols, 72.0);
    int trackIdx = static_cast<int>((pt.x - sceneW) / colW);
    if (trackIdx < 0 || trackIdx >= numCols)
        return;

    if (row == 0)
        RclMac_OnClickCell(trackIdx, -1, false, false);
    else
        RclMac_OnClickCell(trackIdx, row - 1, false, false);

    [self setNeedsDisplay:YES];
}

@end

@interface RclPanelDelegate : NSObject <NSWindowDelegate>
@end

@implementation RclPanelDelegate
- (void)windowWillClose:(NSNotification*)notification
{
    (void)notification;
    RclMac_OnWindowClosed();
}
@end

namespace
{
NSPanel* g_panel = nil;
RclLauncherView* g_view = nil;
RclPanelDelegate* g_delegate = nil;
NSTimer* g_refreshTimer = nil;
}

extern void RclMac_PollMainThread();

@interface RclTimerBridge : NSObject
- (void)onTick:(NSTimer*)timer;
@end

@implementation RclTimerBridge
- (void)onTick:(NSTimer*)timer
{
    (void)timer;
    RclMac_PollMainThread();
    if (g_view)
        [g_view setNeedsDisplay:YES];
}
@end

namespace
{
RclTimerBridge* g_timerBridge = nil;
}

bool RclMac_IsFloatingWindowOpen()
{
    return g_panel != nil && [g_panel isVisible];
}

void RclMac_ToggleFloatingWindow()
{
    auto showBlock = ^{
        if (g_panel != nil)
        {
            [g_panel close];
            g_panel = nil;
            g_view = nil;
            g_delegate = nil;
            if (g_refreshTimer)
            {
                [g_refreshTimer invalidate];
                g_refreshTimer = nil;
            }
            g_timerBridge = nil;
            return;
        }

        const CGFloat w = 720.0;
        const CGFloat h = 280.0;
        NSRect frame = NSMakeRect(160.0, 180.0, w, h);
        NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable | NSWindowStyleMaskUtilityWindow;

        g_panel = [[NSPanel alloc] initWithContentRect:frame styleMask:mask backing:NSBackingStoreBuffered defer:NO];
        [g_panel setTitle:@"Clip Launcher"];
        [g_panel setFloatingPanel:YES];
        [g_panel setLevel:NSFloatingWindowLevel];
        [g_panel setReleasedWhenClosed:NO];

        g_delegate = [[RclPanelDelegate alloc] init];
        [g_panel setDelegate:g_delegate];

        g_view = [[RclLauncherView alloc] initWithFrame:NSMakeRect(0.0, 0.0, w, h)];
        [g_view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        [g_panel setContentView:g_view];

        [g_panel makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];

        if (!g_timerBridge)
            g_timerBridge = [[RclTimerBridge alloc] init];
        g_refreshTimer = [NSTimer scheduledTimerWithTimeInterval:0.05 target:g_timerBridge selector:@selector(onTick:) userInfo:nil repeats:YES];
    };

    if ([NSThread isMainThread])
        showBlock();
    else
        dispatch_async(dispatch_get_main_queue(), showBlock);
}

void RclMac_OnWindowClosed()
{
    g_panel = nil;
    g_view = nil;
    g_delegate = nil;
    if (g_refreshTimer)
    {
        [g_refreshTimer invalidate];
        g_refreshTimer = nil;
    }
    g_timerBridge = nil;
}
