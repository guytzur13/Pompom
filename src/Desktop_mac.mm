// macOS-only part (Objective-C++): talks to the real Cocoa window that SFML created.
#include "Desktop.h"
#import <Cocoa/Cocoa.h>
#include <OpenGL/gl.h>
#include <climits>
#include <objc/runtime.h>
#include <vector>
#include <mach-o/dyld.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

// ---------------------------------------------------------------- Dock plumbing (Objective-C side)

static std::vector<int> g_dockEvents;   // filled by Cocoa callbacks, drained by the game loop

// Receives the clicks on our Dock menu items; each item's tag is the DockEvent it stands for
@interface PompomMenuTarget : NSObject
- (void)menuItemChosen:(id)sender;
@end
@implementation PompomMenuTarget
- (void)menuItemChosen:(id)sender { g_dockEvents.push_back(static_cast<int>([(NSMenuItem*)sender tag])); }
@end

// Used only if SFML didn't install an application delegate of its own
@interface PompomAppDelegate : NSObject
@end
@implementation PompomAppDelegate
@end

static PompomMenuTarget* g_menuTarget = nil;
static bool g_soundOn = true;

static NSMenuItem* dockItem(NSString* title, desktop::DockEvent event) {
    NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle:title action:@selector(menuItemChosen:) keyEquivalent:@""] autorelease];
    [item setTarget:g_menuTarget];
    [item setTag:static_cast<NSInteger>(event)];
    return item;
}

// -applicationDockMenu: - the menu shown on right-click of the Dock icon (macOS adds "Quit" by itself)
static id dockMenuImp(id, SEL, id) {
    NSMenu* menu = [[[NSMenu alloc] initWithTitle:@"Pompom"] autorelease];
    [menu addItem:dockItem(@"💬 שיחה עם פומפום", desktop::DockEvent::OpenChat)];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:dockItem(@"⚡ טעינה", desktop::DockEvent::Feed)];
    [menu addItem:dockItem(@"העברה לשולחן העבודה", desktop::DockEvent::ToggleHome)];
    [menu addItem:dockItem(g_soundOn ? @"🔇 השתקת צלילים" : @"🔊 הפעלת צלילים", desktop::DockEvent::ToggleSound)];
    return menu;
}

// -applicationShouldHandleReopen:hasVisibleWindows: - called every time the Dock icon is clicked
static BOOL reopenImp(id, SEL, id, BOOL) {
    g_dockEvents.push_back(static_cast<int>(desktop::DockEvent::Click));
    return NO;
}

namespace desktop {

void setupDock() {
    g_menuTarget = [[PompomMenuTarget alloc] init];
    id delegate = [NSApp delegate];
    if (delegate == nil) delegate = [[PompomAppDelegate alloc] init];

    // Teach the app delegate two extra tricks (Dock click + Dock menu) by adding methods to its class at runtime
    Class cls = [delegate class];
    std::string reopenTypes = std::string(@encode(BOOL)) + "@:@" + @encode(BOOL);
    class_replaceMethod(cls, @selector(applicationShouldHandleReopen:hasVisibleWindows:), (IMP)reopenImp, reopenTypes.c_str());
    class_replaceMethod(cls, @selector(applicationDockMenu:), (IMP)dockMenuImp, "@@:@");

    // Set the delegate again so AppKit notices the new methods
    [NSApp setDelegate:nil];
    [NSApp setDelegate:delegate];
}

void setSoundMenuState(bool soundOn) { g_soundOn = soundOn; }

void setDockMode(bool inDock) {
    if (inDock) {
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    } else {
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [NSApp unhide:nil];
    }
}

void setDockIcon(const sf::Image& image) {
    @autoreleasepool {
        sf::Vector2u size = image.getSize();
        // SFML's pixels are RGBA with premultiplied alpha (drawn onto a transparent canvas) - the same layout AppKit uses
        NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                        pixelsWide:size.x
                                                                        pixelsHigh:size.y
                                                                     bitsPerSample:8
                                                                   samplesPerPixel:4
                                                                          hasAlpha:YES
                                                                          isPlanar:NO
                                                                    colorSpaceName:NSDeviceRGBColorSpace
                                                                       bytesPerRow:size.x * 4
                                                                      bitsPerPixel:32];
        std::memcpy([rep bitmapData], image.getPixelsPtr(), size.x * size.y * 4);
        NSImage* icon = [[NSImage alloc] initWithSize:NSMakeSize(size.x, size.y)];
        [icon addRepresentation:rep];
        [NSApp setApplicationIconImage:icon];
        [icon release];
        [rep release];
    }
}

DockEvent nextDockEvent() {
    if (g_dockEvents.empty()) return DockEvent::None;
    int e = g_dockEvents.front();
    g_dockEvents.erase(g_dockEvents.begin());
    return static_cast<DockEvent>(e);
}

void stepAside() {
    [NSApp hide:nil];   // Pompom has no visible window in the Dock, so this just hands focus back
}

void makeWindowTransparent(sf::RenderWindow& window) {
    NSWindow* w = (NSWindow*)window.getSystemHandle();   // on macOS SFML gives us the NSWindow
    [w setOpaque:NO];
    [w setBackgroundColor:[NSColor clearColor]];
    [w setHasShadow:NO];
    [w setLevel:NSFloatingWindowLevel];                   // stays above normal windows
    [w setCollectionBehavior:NSWindowCollectionBehaviorCanJoinAllSpaces |
                             NSWindowCollectionBehaviorStationary |
                             NSWindowCollectionBehaviorIgnoresCycle];

    // The OpenGL surface must also be see-through, otherwise transparent pixels show as black
    window.setActive(true);
    NSOpenGLContext* context = [NSOpenGLContext currentContext];
    GLint opacity = 0;
    [context setValues:&opacity forParameter:NSOpenGLContextParameterSurfaceOpacity];
}

void setClickThrough(sf::RenderWindow& window, bool through) {
    NSWindow* w = (NSWindow*)window.getSystemHandle();
    [w setIgnoresMouseEvents:(through ? YES : NO)];
}

sf::Vector2i cornerPosition(sf::Vector2u windowSize, sf::Vector2i inset) {
    // visibleFrame = the screen minus the menu bar and the Dock. Cocoa measures from the BOTTOM-left,
    // SFML from the TOP-left, so we flip the y axis.
    NSScreen* screen = [NSScreen mainScreen];
    NSRect full = [screen frame];
    NSRect visible = [screen visibleFrame];
    int x = static_cast<int>(visible.origin.x + visible.size.width) - static_cast<int>(windowSize.x) + inset.x;
    int y = static_cast<int>(full.size.height - visible.origin.y) - static_cast<int>(windowSize.y) + inset.y;
    return {x, y};
}


static std::string homeDir() {
    const char* home = std::getenv("HOME");
    return home ? home : "";
}

static std::string executablePath() {
    char buffer[4096];
    uint32_t size = sizeof(buffer);
    if (_NSGetExecutablePath(buffer, &size) != 0) return "";
    char resolved[PATH_MAX];
    return realpath(buffer, resolved) ? resolved : buffer;
}

void enableStartAtLogin() {
    std::string home = homeDir();
    if (home.empty()) return;

    // Prefer the installed copy in ~/Applications (the build copies it there), else this very program
    std::string installed = home + "/Applications/Pompom.app/Contents/MacOS/PompomPet";
    std::string program = (access(installed.c_str(), X_OK) == 0) ? installed : executablePath();
    if (program.empty()) return;

    std::string dir = home + "/Library/LaunchAgents";
    std::string plist = dir + "/com.pompom.desktoppet.plist";
    [[NSFileManager defaultManager] createDirectoryAtPath:[NSString stringWithUTF8String:dir.c_str()]
                              withIntermediateDirectories:YES attributes:nil error:nil];
    // the program path goes inside XML: escape it, so an unusual folder name can't break the file
    std::string safeProgram;
    for (char c : program) {
        if (c == '&') safeProgram += "&amp;";
        else if (c == '<') safeProgram += "&lt;";
        else if (c == '>') safeProgram += "&gt;";
        else safeProgram += c;
    }
    std::ofstream out(plist);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
           "<plist version=\"1.0\">\n<dict>\n"
           "    <key>Label</key><string>com.pompom.desktoppet</string>\n"
           "    <key>ProgramArguments</key><array><string>" << safeProgram << "</string></array>\n"
           "    <key>RunAtLoad</key><true/>\n"
           "</dict>\n</plist>\n";
}

void becomeSingleInstance() {
    static int lockFd = -1;   // kept open for the whole run - the lock lives as long as the program
    std::string path = std::string(NSTemporaryDirectory().UTF8String) + "pompom.lock";
    lockFd = open(path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
    if (lockFd < 0) return;

    if (flock(lockFd, LOCK_EX | LOCK_NB) != 0) {
        // Another Pompom holds the lock: ask it to close, then wait for the lock
        char buf[32] = {};
        if (read(lockFd, buf, sizeof(buf) - 1) > 0) {
            pid_t other = static_cast<pid_t>(std::atoi(buf));
            if (other > 0 && other != getpid()) kill(other, SIGTERM);
        }
        for (int i = 0; i < 30 && flock(lockFd, LOCK_EX | LOCK_NB) != 0; ++i) usleep(100000);
    }
    ftruncate(lockFd, 0);
    std::string pid = std::to_string(getpid());
    pwrite(lockFd, pid.c_str(), pid.size(), 0);
}

} // namespace desktop
