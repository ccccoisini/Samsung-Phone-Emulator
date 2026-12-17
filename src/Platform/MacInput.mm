#include "MacInput.hpp"
#include "ResetGate.hpp"
#include "Spmi.hpp"
#include "Touchscreen.hpp"

#include <algorithm>

static void GatedContact(double x, double y, bool down)
{
    if (!ResetGate::TryEnter()) return;
    Touchscreen::Contact(x, y, down);
    ResetGate::Leave();
}

static void GatedPowerKey(bool pressed)
{
    if (!ResetGate::TryEnter()) return;
    Spmi::SetPowerKey(pressed);
    ResetGate::Leave();
}

@implementation EmulatorView
- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (void)SendContact:(NSEvent*)event down:(BOOL)down
{
    const NSSize image = displaySize;
    const NSRect bounds = [self bounds];
    if (image.width <= 0 || image.height <= 0 || bounds.size.width <= 0 || bounds.size.height <= 0) return;

    const double scale = std::min(bounds.size.width / image.width, bounds.size.height / image.height);
    const double width = image.width * scale;
    const double height = image.height * scale;
    const NSPoint point = [self convertPoint:[event locationInWindow] fromView:nil];
    const double x = (point.x - (bounds.size.width - width) * 0.5) / width;
    const double y = 1.0 - (point.y - (bounds.size.height - height) * 0.5) / height;
    if (!pressed && (x < 0 || x >= 1 || y < 0 || y >= 1)) return;

    contact = NSMakePoint(std::clamp(x, 0.0, 1.0) * 4095.0, std::clamp(y, 0.0, 1.0) * 4095.0);
    GatedContact(contact.x, contact.y, down);
    pressed = down;
}

- (void)mouseDown:(NSEvent*)event
{
    [[self window] makeFirstResponder:self];
    [self SendContact:event down:YES];
}

- (void)mouseDragged:(NSEvent*)event
{
    if (pressed) [self SendContact:event down:YES];
}

- (void)mouseUp:(NSEvent*)event
{
    if (pressed) [self SendContact:event down:NO];
}

- (BOOL)IsPowerKey:(NSEvent*)event
{
    return [[event charactersIgnoringModifiers] caseInsensitiveCompare:@"p"] == NSOrderedSame;
}

- (void)keyDown:(NSEvent*)event
{
    if (![self IsPowerKey:event])
    {
        [super keyDown:event];
        return;
    }
    if ([event isARepeat] || powerPressed) return;
    GatedPowerKey(true);
    powerPressed = YES;
}

- (void)keyUp:(NSEvent*)event
{
    if (![self IsPowerKey:event])
    {
        [super keyUp:event];
        return;
    }
    if (!powerPressed) return;
    GatedPowerKey(false);
    powerPressed = NO;
}

- (void)SetDisplaySize:(NSSize)size
{
    displaySize = size;
}

- (BOOL)isOpaque
{
    return YES;
}

- (void)ReleaseContact
{
    if (pressed) GatedContact(contact.x, contact.y, false);
    pressed = NO;
    if (powerPressed) GatedPowerKey(false);
    powerPressed = NO;
}

- (BOOL)resignFirstResponder
{
    [self ReleaseContact];
    return YES;
}
@end
