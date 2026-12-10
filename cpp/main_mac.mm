// macOS entry point (Cocoa). Written after CEF's own cefsimple example: the CEF framework is loaded at run time, NSApplication is our own subclass
// (CEF needs CefAppProtocol), the menu bar is built in code (no .nib file).  Helper processes are separate programs: see process_helper_mac.cc.
#import <Cocoa/Cocoa.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "app.h"
#include "platform.h"
#include "sandbox.h"
#include "include/cef_application_mac.h"
#include "include/cef_command_line.h"
#include "include/wrapper/cef_helpers.h"
#include "include/wrapper/cef_library_loader.h"

@interface SpsAppDelegate : NSObject <NSApplicationDelegate>
- (void)closeEverything;
@end

@interface SpsApplication : NSApplication <CefAppProtocol> {
 @private
  BOOL handlingSendEvent_;
}
@end

@implementation SpsApplication
- (BOOL)isHandlingSendEvent { return handlingSendEvent_; }
- (void)setHandlingSendEvent:(BOOL)handlingSendEvent { handlingSendEvent_ = handlingSendEvent; }
- (void)sendEvent:(NSEvent*)event {
  CefScopedSendingEvent sendingEventScoper;
  [super sendEvent:event];
}
// Cmd+Q / "Quit": close every window the normal way, so the browser can ask about open downloads and save the session; the message loop stops by itself
// when the last browser is gone (see Shell). With no window left, stop it directly.
- (void)terminate:(id)sender {
  SpsAppDelegate* delegate = (SpsAppDelegate*)[NSApp delegate];
  [delegate closeEverything];
}
- (void)cancelTerminate:(id)sender {}
@end

@implementation SpsAppDelegate
- (void)closeEverything {
  NSArray<NSWindow*>* windows = [[NSApp windows] copy];
  BOOL any = NO;
  for (NSWindow* w in windows) {
    if ([w isVisible] || [w isMiniaturized]) { any = YES; [w performClose:nil]; }
  }
  if (!any) CefQuitMessageLoop();
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender { return NSTerminateNow; }
- (BOOL)applicationShouldHandleReopen:(NSApplication*)app hasVisibleWindows:(BOOL)flag {
  if (!flag) { for (NSWindow* w in [NSApp windows]) { if ([w isMiniaturized]) [w deminiaturize:nil]; } }
  return NO;
}
- (BOOL)applicationSupportsSecureRestorableState:(NSApplication*)app { return YES; }
@end

static void AddMenuItem(NSMenu* menu, NSString* title, SEL action, NSString* key, NSEventModifierFlags mods = NSEventModifierFlagCommand) {
  NSMenuItem* item = [menu addItemWithTitle:title action:action keyEquivalent:key];
  [item setKeyEquivalentModifierMask:mods];
}

// Minimal menu bar: application menu (About, Hide, Quit) and Edit (Cut/Copy/Paste/Select All go to the focused web page), Window.
static void BuildMenus() {
  NSString* name = @"SPS Browser";
  NSMenu* bar = [[NSMenu alloc] init];

  NSMenuItem* appItem = [[NSMenuItem alloc] init];
  [bar addItem:appItem];
  NSMenu* app = [[NSMenu alloc] initWithTitle:name];
  AddMenuItem(app, [@"About " stringByAppendingString:name], @selector(orderFrontStandardAboutPanel:), @"");
  [app addItem:[NSMenuItem separatorItem]];
  AddMenuItem(app, [@"Hide " stringByAppendingString:name], @selector(hide:), @"h");
  AddMenuItem(app, @"Hide Others", @selector(hideOtherApplications:), @"h", NSEventModifierFlagCommand | NSEventModifierFlagOption);
  AddMenuItem(app, @"Show All", @selector(unhideAllApplications:), @"");
  [app addItem:[NSMenuItem separatorItem]];
  AddMenuItem(app, [@"Quit " stringByAppendingString:name], @selector(terminate:), @"q");
  [appItem setSubmenu:app];

  NSMenuItem* editItem = [[NSMenuItem alloc] init];
  [bar addItem:editItem];
  NSMenu* edit = [[NSMenu alloc] initWithTitle:@"Edit"];
  AddMenuItem(edit, @"Undo", @selector(undo:), @"z");
  AddMenuItem(edit, @"Redo", @selector(redo:), @"z", NSEventModifierFlagCommand | NSEventModifierFlagShift);
  [edit addItem:[NSMenuItem separatorItem]];
  AddMenuItem(edit, @"Cut", @selector(cut:), @"x");
  AddMenuItem(edit, @"Copy", @selector(copy:), @"c");
  AddMenuItem(edit, @"Paste", @selector(paste:), @"v");
  AddMenuItem(edit, @"Select All", @selector(selectAll:), @"a");
  [editItem setSubmenu:edit];

  NSMenuItem* winItem = [[NSMenuItem alloc] init];
  [bar addItem:winItem];
  NSMenu* win = [[NSMenu alloc] initWithTitle:@"Window"];
  AddMenuItem(win, @"Minimize", @selector(performMiniaturize:), @"m");
  AddMenuItem(win, @"Zoom", @selector(performZoom:), @"");
  [winItem setSubmenu:win];
  [NSApp setWindowsMenu:win];

  [NSApp setMainMenu:bar];
}

int main(int argc, char* argv[]) {
  CefScopedLibraryLoader library_loader;
  if (!library_loader.LoadInMain()) return 1;
  CefMainArgs args(argc, argv);

  @autoreleasepool {
    [SpsApplication sharedApplication];
    if (![NSApp isKindOfClass:[SpsApplication class]]) return 1;

    const char* home = std::getenv("HOME");
    const std::string data = std::string(home ? home : ".") + "/.sps-browser";
    sps::platform::InstallCrashTrace(data);
    const int cdp = sps::CdpPortFromStore(data);
    CefRefPtr<sps::App> app = new sps::App(SPS_VERSION, data, cdp);

    std::stringstream store;
    { std::ifstream f(data + "/store.json", std::ios::binary); store << f.rdbuf(); }
    auto opts = sps::sandbox::LoadOptions(store.str(), sps::platform::ExeDir(), data, sps::platform::DownloadsDir(), home ? home : ".");
    // The Seatbelt profile of SPS is only applied when asked for (SPS_MAC_SEATBELT=1): it has never been tested together with CEF on a real Mac and a too
    // strict profile would stop the browser from starting. Chromium's own macOS sandbox (helpers) stays on. The environment scrub still runs.
    if (!std::getenv("SPS_MAC_SEATBELT")) opts.level = "standard";
    const bool safe = sps::sandbox::StartupBegin(data);
    const auto sbx = safe ? sps::sandbox::SafeModeResult(data) : sps::sandbox::Enter(opts, argc, argv);
    sps::SetSandboxStatus(sps::sandbox::StatusJson(opts, sbx));

    CefSettings settings;
    sps::FillSettings(settings, data, cdp);
#if !defined(CEF_USE_SANDBOX)
    settings.no_sandbox = true;
#endif
    if (std::getenv("SPS_NO_SANDBOX")) settings.no_sandbox = true;

    if (!CefInitialize(args, settings, app.get(), nullptr)) return CefGetExitCode();
    sps::ScheduleStartupDone(data);

    SpsAppDelegate* delegate = [[SpsAppDelegate alloc] init];
    [NSApp setDelegate:delegate];
    BuildMenus();
    [NSApp activateIgnoringOtherApps:YES];

    CefRunMessageLoop();
    CefShutdown();
    sps::sandbox::StartupDone(data);
    [NSApp setDelegate:nil];
  }
  return 0;
}
