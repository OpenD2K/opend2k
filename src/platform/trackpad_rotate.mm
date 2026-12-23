#include "platform/trackpad_rotate.hpp"

#include <TargetConditionals.h>

#if TARGET_OS_OSX
#import <AppKit/AppKit.h>
#elif TARGET_OS_IOS
#import <UIKit/UIKit.h>
#endif

#include <cmath>

namespace d2k::platform {
namespace {
float gRotation = 0.0f;  // radians, clockwise on the screen, since the last takeTrackpadRotation (main thread only)
}  // namespace
}  // namespace d2k::platform

#if TARGET_OS_IOS
// UIRotationGestureRecognizer's target and delegate: the trackpad only, together with SDL's pinch recognizer.
@interface D2KTrackpadRotate : NSObject <UIGestureRecognizerDelegate>
@end

@implementation D2KTrackpadRotate
- (void)rotated:(UIRotationGestureRecognizer*)g {
    // `rotation` is in radians, positive = clockwise (UIKit's y-down space); reset to read the change.
    if (g.state == UIGestureRecognizerStateBegan || g.state == UIGestureRecognizerStateChanged) {
        d2k::platform::gRotation += float(g.rotation);
    }
    g.rotation = 0;
}
- (BOOL)gestureRecognizer:(UIGestureRecognizer*)g shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer*)other {
    return YES;  // (rotate while pinching, as on the screen)
}
// Only the trackpad's own gesture events (UIEventTypeTransform): fingers on the screen (UIEventTypeTouches) stay with the
// touch controls, which turn the camera themselves (a twist must not count twice).
- (BOOL)gestureRecognizer:(UIGestureRecognizer*)g shouldReceiveEvent:(UIEvent*)event {
    return event.type == UIEventTypeTransform;
}
- (BOOL)gestureRecognizer:(UIGestureRecognizer*)g shouldReceiveTouch:(UITouch*)touch {
    return touch.type == UITouchTypeIndirectPointer;
}
@end
#endif

namespace d2k::platform {

#if TARGET_OS_OSX
void installTrackpadRotate(SDL_Window* w) {
    static id monitor = nil;
    static __weak NSWindow* target = nil;
    target = w ? (__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr) : nil;
    if (monitor) return;
    monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskRotate
                                                    handler:^NSEvent*(NSEvent* e) {
                                                        // `rotation` is in degrees, positive = counter-clockwise.
                                                        if (target && e.window == target)
                                                            gRotation -= float(e.rotation) * float(M_PI / 180.0);
                                                        return e;
                                                    }];
}
#elif TARGET_OS_IOS
void installTrackpadRotate(SDL_Window* w) {
    static D2KTrackpadRotate* handler = nil;
    static __weak UIRotationGestureRecognizer* recognizer = nil;
    if (!w) return;
    UIWindow* window = (__bridge UIWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
    UIView* view = window.rootViewController.view;
    if (!view) return;
    if (recognizer && recognizer.view == view) return;
    if (recognizer) [recognizer.view removeGestureRecognizer:recognizer];
    if (!handler) handler = [[D2KTrackpadRotate alloc] init];
    UIRotationGestureRecognizer* g = [[UIRotationGestureRecognizer alloc] initWithTarget:handler action:@selector(rotated:)];
    g.allowedTouchTypes = @[ @(UITouchTypeIndirectPointer) ];  // the trackpad only; fingers on the screen: touch_controls
    g.cancelsTouchesInView = NO;
    g.delaysTouchesBegan = NO;
    g.delaysTouchesEnded = NO;
    g.delegate = handler;
    [view addGestureRecognizer:g];
    recognizer = g;
}
#else
void installTrackpadRotate(SDL_Window*) {}
#endif

float takeTrackpadRotation() {
    const float r = gRotation;
    gRotation = 0.0f;
    return std::isfinite(r) ? r : 0.0f;
}

}  // namespace d2k::platform
