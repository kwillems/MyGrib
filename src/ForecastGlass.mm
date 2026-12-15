#import <AppKit/AppKit.h>

// Leave the window frame and all of its views under Qt/AppKit control.
bool forecastAllowsTransparency()
{
    return !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency &&
           !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast;
}
