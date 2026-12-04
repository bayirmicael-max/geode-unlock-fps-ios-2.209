#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <vector>
#include <algorithm>
#include <mutex>

static int g_desiredIosFps = 120;
static std::vector<CADisplayLink*> g_trackedLinks;
static std::mutex g_linksMutex;

static void applyRateToLink(CADisplayLink* link) {
    if (!link) return;
    float fps = (float)g_desiredIosFps;
    if (fps < 30.0f) fps = 30.0f;
    if (fps > 120.0f) fps = 120.0f;

    if (@available(iOS 15.0, *)) {
        link.preferredFrameRateRange = CAFrameRateRangeMake(fps, fps, fps);
    } else {
        link.preferredFramesPerSecond = (NSInteger)fps;
    }
}

static void registerLink(CADisplayLink* link) {
    if (!link || ![link isKindOfClass:[CADisplayLink class]]) return;
    {
        std::lock_guard<std::mutex> lock(g_linksMutex);
        if (std::find(g_trackedLinks.begin(), g_trackedLinks.end(), link) == g_trackedLinks.end()) {
            g_trackedLinks.push_back(link);
        }
    }
    applyRateToLink(link);
}

static void untrackDisplayLink(CADisplayLink* link) {
    if (!link) return;
    std::lock_guard<std::mutex> lock(g_linksMutex);
    g_trackedLinks.erase(
        std::remove(g_trackedLinks.begin(), g_trackedLinks.end(), link),
        g_trackedLinks.end()
    );
}

// Inspect any Objective-C object's ivars to find hidden CADisplayLink* pointers
static void scanObjectForDisplayLinks(id obj) {
    if (!obj) return;
    Class cls = object_getClass(obj);
    while (cls && cls != [NSObject class]) {
        unsigned int count = 0;
        Ivar* ivars = class_copyIvarList(cls, &count);
        for (unsigned int i = 0; i < count; i++) {
            const char* type = ivar_getTypeEncoding(ivars[i]);
            if (type && type[0] == '@') {
                id val = object_getIvar(obj, ivars[i]);
                if (val && [val isKindOfClass:[CADisplayLink class]]) {
                    registerLink((CADisplayLink*)val);
                }
            }
        }
        if (ivars) free(ivars);
        cls = class_getSuperclass(cls);
    }
}

static void findExistingGDDisplayLinks() {
    // 1. Cocos2d-x iOS singleton: [CCDirectorCaller sharedDirectorCaller]
    Class callerCls = NSClassFromString(@"CCDirectorCaller");
    if (callerCls && [callerCls respondsToSelector:@selector(sharedDirectorCaller)]) {
        id caller = ((id (*)(id, SEL))objc_msgSend)(callerCls, @selector(sharedDirectorCaller));
        scanObjectForDisplayLinks(caller);
    }

    // 2. Scan UIApplication windows & views (CCEAGLView / EAGLView / Metal view)
    for (UIWindow* window in [UIApplication sharedApplication].windows) {
        scanObjectForDisplayLinks(window);
        UIView* rootView = window.rootViewController.view;
        scanObjectForDisplayLinks(rootView);
        for (UIView* sub in rootView.subviews) {
            scanObjectForDisplayLinks(sub);
        }
    }
}

// Hook CADisplayLink methods for any future links created
static void (*orig_addToRunLoop)(id, SEL, NSRunLoop*, NSRunLoopMode);
static void hooked_addToRunLoop(CADisplayLink* self, SEL _cmd, NSRunLoop* runloop, NSRunLoopMode mode) {
    registerLink(self);
    orig_addToRunLoop(self, _cmd, runloop, mode);
}

static void (*orig_invalidate)(id, SEL);
static void hooked_invalidate(CADisplayLink* self, SEL _cmd) {
    untrackDisplayLink(self);
    orig_invalidate(self, _cmd);
}

static void (*orig_setPreferredFramesPerSecond)(id, SEL, NSInteger);
static void hooked_setPreferredFramesPerSecond(CADisplayLink* self, SEL _cmd, NSInteger fps) {
    orig_setPreferredFramesPerSecond(self, _cmd, g_desiredIosFps);
    registerLink(self);
}

static void (*orig_setPreferredFrameRateRange)(id, SEL, CAFrameRateRange) API_AVAILABLE(ios(15.0));
static void hooked_setPreferredFrameRateRange(CADisplayLink* self, SEL _cmd, CAFrameRateRange range) API_AVAILABLE(ios(15.0)) {
    float fps = (float)g_desiredIosFps;
    if (fps < 30.0f) fps = 30.0f;
    if (fps > 120.0f) fps = 120.0f;
    CAFrameRateRange forced = CAFrameRateRangeMake(fps, fps, fps);
    orig_setPreferredFrameRateRange(self, _cmd, forced);
    registerLink(self);
}

__attribute__((constructor))
static void initIosFpsHook() {
    Class dlCls = [CADisplayLink class];
    Method m1 = class_getInstanceMethod(dlCls, @selector(addToRunLoop:forMode:));
    if (m1) {
        orig_addToRunLoop = (void (*)(id, SEL, NSRunLoop*, NSRunLoopMode))method_getImplementation(m1);
        method_setImplementation(m1, (IMP)hooked_addToRunLoop);
    }
    Method mInv = class_getInstanceMethod(dlCls, @selector(invalidate));
    if (mInv) {
        orig_invalidate = (void (*)(id, SEL))method_getImplementation(mInv);
        method_setImplementation(mInv, (IMP)hooked_invalidate);
    }
    Method m2 = class_getInstanceMethod(dlCls, @selector(setPreferredFramesPerSecond:));
    if (m2) {
        orig_setPreferredFramesPerSecond = (void (*)(id, SEL, NSInteger))method_getImplementation(m2);
        method_setImplementation(m2, (IMP)hooked_setPreferredFramesPerSecond);
    }
    if (@available(iOS 15.0, *)) {
        Method m3 = class_getInstanceMethod(dlCls, @selector(setPreferredFrameRateRange:));
        if (m3) {
            orig_setPreferredFrameRateRange = (void (*)(id, SEL, CAFrameRateRange))method_getImplementation(m3);
            method_setImplementation(m3, (IMP)hooked_setPreferredFrameRateRange);
        }
    }
}

extern "C" void setIosHardwareTargetFps(int fps) {
    g_desiredIosFps = fps;
    dispatch_async(dispatch_get_main_queue(), ^{
        findExistingGDDisplayLinks();

        std::vector<CADisplayLink*> linksCopy;
        {
            std::lock_guard<std::mutex> lock(g_linksMutex);
            linksCopy = g_trackedLinks;
        }
        for (CADisplayLink* link : linksCopy) {
            applyRateToLink(link);
        }
    });
}
