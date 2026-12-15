#include "app/TrayIcon.h"

#import <AppKit/AppKit.h>

#include <utility>

// The status item's target, and the app menu's Quit's.
@interface RogTrayTarget : NSObject
@property(nonatomic, assign) rog::ui::TrayIcon::Impl* owner;
- (void)clicked:(id)sender;
- (void)quit:(id)sender;
- (void)handleQuitEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)reply;
@end

namespace rog::ui {

struct TrayIcon::Impl {
    NSStatusItem* item = nil;
    RogTrayTarget* target = nil;
    TrayIcon* self = nullptr;
};

namespace {

std::function<void()>& quitHandler()
{
    static std::function<void()> handler;
    return handler;
}

RogTrayTarget* quitTarget()
{
    static RogTrayTarget* target = [RogTrayTarget new];
    return target;
}

// The app menu's Quit (and any other item that terminates) to `quitTarget`,
// wherever in the menus it is.
void retargetQuit(NSMenu* menu)
{
    for (NSMenuItem* item in menu.itemArray) {
        if (item.action == @selector(terminate:)) {
            item.target = quitTarget();
            item.action = @selector(quit:);
        }
        if (item.submenu)
            retargetQuit(item.submenu);
    }
}

// The menu bar's glyph: SF Symbols' display, a template the bar tints.
NSImage* trayImage()
{
    NSImage* image = nil;
    if (@available(macOS 11.0, *))
        image = [NSImage imageWithSystemSymbolName:@"display" accessibilityDescription:@"ROG Monitor Tool"];
    if (!image) {
        // Drawn: a screen on its stand.
        image = [NSImage imageWithSize:NSMakeSize(18, 18)
                               flipped:NO
                        drawingHandler:^BOOL(NSRect r) {
                            (void)r;
                            [[NSColor blackColor] set];
                            NSBezierPath* screen = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(2, 6, 14, 9.5)
                                                                                   xRadius:1.6
                                                                                   yRadius:1.6];
                            screen.lineWidth = 1.4;
                            [screen stroke];
                            NSBezierPath* stand = [NSBezierPath bezierPath];
                            [stand moveToPoint:NSMakePoint(9, 6)];
                            [stand lineToPoint:NSMakePoint(9, 3.2)];
                            [stand moveToPoint:NSMakePoint(6, 3.2)];
                            [stand lineToPoint:NSMakePoint(12, 3.2)];
                            stand.lineWidth = 1.4;
                            stand.lineCapStyle = NSLineCapStyleRound;
                            [stand stroke];
                            return YES;
                        }];
    }
    [image setTemplate:YES];
    return image;
}

} // namespace

TrayIcon::TrayIcon()
    : d(std::make_unique<Impl>())
{
    d->self = this;
    d->target = [RogTrayTarget new];
    d->target.owner = d.get();
    d->item = [[NSStatusBar systemStatusBar] statusItemWithLength:NSSquareStatusItemLength];
    d->item.button.image = trayImage();
    d->item.button.target = d->target;
    d->item.button.action = @selector(clicked:);
    [d->item.button sendActionOn:NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp];
    d->item.button.toolTip = @"ROG Monitor Tool";
}

TrayIcon::~TrayIcon()
{
    if (d->item)
        [[NSStatusBar systemStatusBar] removeStatusItem:d->item];
    d->target.owner = nullptr;
}

Rect TrayIcon::geometry() const
{
    // The button's rectangle on the screen, AppKit's bottom-up points
    // turned into the windows' top-down ones from the primary screen's top
    // left.
    NSButton* button = d->item.button;
    if (!button.window)
        return {};
    NSRect r = [button convertRect:button.bounds toView:nil];
    r = [button.window convertRectToScreen:r];
    const CGFloat top = NSScreen.screens.count ? NSMaxY(NSScreen.screens[0].frame) : 0;
    return Rect(static_cast<int>(r.origin.x), static_cast<int>(top - NSMaxY(r)), static_cast<int>(r.size.width),
                       static_cast<int>(r.size.height));
}

bool TrayIcon::available() const
{
    return d->item != nil;
}

void TrayIcon::setToolTip(const std::string& text)
{
    d->item.button.toolTip = [NSString stringWithUTF8String:text.c_str()];
}

void TrayIcon::showInDock(bool shown)
{
    const NSApplicationActivationPolicy want =
        shown ? NSApplicationActivationPolicyRegular : NSApplicationActivationPolicyAccessory;
    if (NSApp.activationPolicy != want)
        [NSApp setActivationPolicy:want];
}

void TrayIcon::activateApplication()
{
    if (@available(macOS 14.0, *))
        [NSApp activate];
    else
        [NSApp activateIgnoringOtherApps:YES];
}

void TrayIcon::onQuit(std::function<void()> quit)
{
    quitHandler() = std::move(quit);
    // The quit Apple Event too -- a script's, logging out, shutting down:
    // AppKit would ask every window to close, and the application has none
    // whose closing ends it, so the logout would wait on it.
    [[NSAppleEventManager sharedAppleEventManager] setEventHandler:quitTarget()
                                                       andSelector:@selector(handleQuitEvent:withReplyEvent:)
                                                     forEventClass:kCoreEventClass
                                                        andEventID:kAEQuitApplication];
    retargetQuit(NSApp.mainMenu);
    // The menu bar GLFW makes may come a little after: once more then.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{
      retargetQuit(NSApp.mainMenu);
    });
}

} // namespace rog::ui

@implementation RogTrayTarget

- (void)clicked:(id)sender
{
    (void)sender;
    rog::ui::TrayIcon::Impl* owner = self.owner;
    if (!owner || !owner->self || !owner->self->activated)
        return;
    owner->self->activated(owner->self->geometry());
}

- (void)handleQuitEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)reply
{
    (void)event;
    (void)reply;
    [self quit:nil];
}

- (void)quit:(id)sender
{
    (void)sender;
    if (rog::ui::quitHandler())
        rog::ui::quitHandler()();
    else
        [NSApp terminate:nil];
}

@end
