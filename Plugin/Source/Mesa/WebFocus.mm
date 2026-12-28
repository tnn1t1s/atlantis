#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

#include "WebFocus.h"

namespace mesa::modern
{
    static NSView* findWebView (NSView* view)
    {
        if ([view isKindOfClass: [WKWebView class]])
            return view;
        for (NSView* child in [view subviews])
            if (NSView* found = findWebView (child))
                return found;
        return nil;
    }

    void focusWebView (void* windowView)
    {
        NSView* root = (__bridge NSView*) windowView;
        if (root == nil) return;
        if (NSView* web = findWebView (root))
            [[web window] makeFirstResponder: web];
    }
}
