#pragma once

#import <AppKit/AppKit.h>

@interface EmulatorView : NSView
{
    BOOL pressed;
    BOOL powerPressed;
    NSPoint contact;
    NSSize displaySize;
}
- (void)ReleaseContact;
- (void)SetDisplaySize:(NSSize)size;
@end
