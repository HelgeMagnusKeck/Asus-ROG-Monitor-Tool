#include "app/Desktop.h"

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#import <AppKit/AppKit.h>

namespace rog::ui {

void prepareWindow(GLFWwindow* window)
{
    NSWindow* nsWindow = glfwGetCocoaWindow(window);
    if (!nsWindow)
        return;
    // There at once with the click on the menu bar icon, and gone at once.
    nsWindow.animationBehavior = NSWindowAnimationBehaviorNone;
    // A popup of the menu bar: on every Space, not in Mission Control or
    // the window cycle.
    nsWindow.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
        | NSWindowCollectionBehaviorTransient | NSWindowCollectionBehaviorIgnoresCycle;
    // The corners are painted round on a clear ground; the shadow follows
    // what is painted.
    nsWindow.opaque = NO;
    nsWindow.backgroundColor = NSColor.clearColor;
    nsWindow.hasShadow = YES;
}

} // namespace rog::ui
