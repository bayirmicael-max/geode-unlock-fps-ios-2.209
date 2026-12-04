#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

extern "C" void setIosHardwareTargetFps(int fps) {
    // CCApplication::setAnimationInterval already configures CADisplayLink natively on iOS.
    // Leaving this function clean avoids stalling UIKit/ProMotion display links at 0 FPS.
    (void)fps;
}
