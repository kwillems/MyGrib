#import <AppKit/AppKit.h>

// Keep the Qt content view in place so Qt retains keyboard and mouse handling.
bool installForecastGlass(void *nativeView)
{
    NSView *content = (__bridge NSView *)nativeView;
    NSWindow *window = content.window;
    if (!window || window.contentView != content || !content.superview ||
        NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency ||
        NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast)
        return false;

    NSVisualEffectView *glass = [[NSVisualEffectView alloc] initWithFrame:content.frame];
    glass.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    glass.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    glass.material = NSVisualEffectMaterialUnderWindowBackground;
    glass.state = NSVisualEffectStateActive;
    glass.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    window.opaque = NO;
    window.backgroundColor = NSColor.clearColor;
    [content.superview addSubview:glass positioned:NSWindowBelow relativeTo:content];
    return true;
}
