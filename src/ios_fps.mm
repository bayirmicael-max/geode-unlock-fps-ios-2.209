#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>

static volatile int g_desiredIosFps = 120;

static inline void enforceFpsOnLink(CADisplayLink* link) {
    if (!link) return;
    int target = g_desiredIosFps;
    if (target < 30) target = 30;
    if (target > 120) target = 120;

    if (link.preferredFramesPerSecond != target) {
        link.preferredFramesPerSecond = target;
    }
    if (@available(iOS 15.0, *)) {
        CAFrameRateRange current = link.preferredFrameRateRange;
        float f = (float)target;
        if (current.maximum != f || current.preferred != f) {
            // Keep minimum at 30 so iOS ProMotion never stalls at 0 FPS
            link.preferredFrameRateRange = CAFrameRateRangeMake(30.0f, f, f);
        }
    }
}

static CFTimeInterval (*orig_timestamp)(id, SEL);
static CFTimeInterval hooked_timestamp(CADisplayLink* self, SEL _cmd) {
    enforceFpsOnLink(self);
    return orig_timestamp(self, _cmd);
}

static CFTimeInterval (*orig_targetTimestamp)(id, SEL);
static CFTimeInterval hooked_targetTimestamp(CADisplayLink* self, SEL _cmd) {
    enforceFpsOnLink(self);
    return orig_targetTimestamp(self, _cmd);
}

static void (*orig_setPreferredFramesPerSecond)(id, SEL, NSInteger);
static void hooked_setPreferredFramesPerSecond(CADisplayLink* self, SEL _cmd, NSInteger fps) {
    int target = g_desiredIosFps;
    if (target < 30) target = 30;
    if (target > 120) target = 120;
    orig_setPreferredFramesPerSecond(self, _cmd, target);
}

__attribute__((constructor))
static void initIosFpsHook() {
    Class dlCls = [CADisplayLink class];

    Method mTs = class_getInstanceMethod(dlCls, @selector(timestamp));
    if (mTs) {
        orig_timestamp = (CFTimeInterval (*)(id, SEL))method_getImplementation(mTs);
        method_setImplementation(mTs, (IMP)hooked_timestamp);
    }

    Method mTts = class_getInstanceMethod(dlCls, @selector(targetTimestamp));
    if (mTts) {
        orig_targetTimestamp = (CFTimeInterval (*)(id, SEL))method_getImplementation(mTts);
        method_setImplementation(mTts, (IMP)hooked_targetTimestamp);
    }

    Method mSet = class_getInstanceMethod(dlCls, @selector(setPreferredFramesPerSecond:));
    if (mSet) {
        orig_setPreferredFramesPerSecond = (void (*)(id, SEL, NSInteger))method_getImplementation(mSet);
        method_setImplementation(mSet, (IMP)hooked_setPreferredFramesPerSecond);
    }
}

extern "C" void setIosHardwareTargetFps(int fps) {
    g_desiredIosFps = fps;
}
