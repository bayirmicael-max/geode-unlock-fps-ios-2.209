#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>

static int g_desiredIosFps = 120;

static void applyDisplayLinkRate(CADisplayLink* link) {
    if (!link) return;
    if (@available(iOS 15.0, *)) {
        float fps = (float)g_desiredIosFps;
        if (fps < 30.0f) fps = 30.0f;
        if (fps > 120.0f) fps = 120.0f;
        link.preferredFrameRateRange = CAFrameRateRangeMake(fps, fps, fps);
    } else {
        link.preferredFramesPerSecond = g_desiredIosFps;
    }
}

static void (*orig_addToRunLoop)(id, SEL, NSRunLoop*, NSRunLoopMode);
static void hooked_addToRunLoop(CADisplayLink* self, SEL _cmd, NSRunLoop* runloop, NSRunLoopMode mode) {
    applyDisplayLinkRate(self);
    orig_addToRunLoop(self, _cmd, runloop, mode);
}

static void (*orig_setPreferredFramesPerSecond)(id, SEL, NSInteger);
static void hooked_setPreferredFramesPerSecond(CADisplayLink* self, SEL _cmd, NSInteger fps) {
    orig_setPreferredFramesPerSecond(self, _cmd, g_desiredIosFps);
    applyDisplayLinkRate(self);
}

__attribute__((constructor))
static void initIosFpsHook() {
    Class cls = [CADisplayLink class];
    Method m1 = class_getInstanceMethod(cls, @selector(addToRunLoop:forMode:));
    if (m1) {
        orig_addToRunLoop = (void (*)(id, SEL, NSRunLoop*, NSRunLoopMode))method_getImplementation(m1);
        method_setImplementation(m1, (IMP)hooked_addToRunLoop);
    }
    Method m2 = class_getInstanceMethod(cls, @selector(setPreferredFramesPerSecond:));
    if (m2) {
        orig_setPreferredFramesPerSecond = (void (*)(id, SEL, NSInteger))method_getImplementation(m2);
        method_setImplementation(m2, (IMP)hooked_setPreferredFramesPerSecond);
    }
}

extern "C" void setIosHardwareTargetFps(int fps) {
    g_desiredIosFps = fps;
    // Also update any currently active CADisplayLink attached to EAGLView / CCDirector
    dispatch_async(dispatch_get_main_queue(), ^{
        for (UIWindow* window in [UIApplication sharedApplication].windows) {
            UIView* rootView = window.rootViewController.view;
            if (!rootView) continue;
            for (UIView* sub in rootView.subviews) {
                @try {
                    id dl = [sub valueForKey:@"displayLink"];
                    if ([dl isKindOfClass:[CADisplayLink class]]) {
                        applyDisplayLinkRate((CADisplayLink*)dl);
                    }
                } @catch (NSException*) {}
            }
        }
    });
}
