// Pompom <-> the college's Moodle (macOS).
//
// PRIVACY & SAFETY
// - Pompom talks ONLY to the Moodle address you type in the login window, and only over https.
// - You log in on the college's own Moodle page (in a private window). Pompom never sees your password.
//   Moodle then gives Pompom a "token" (the same way the Moodle phone app logs in), kept in the Mac's Keychain.
// - Pompom can ask Moodle for exactly the four things in ALLOWED_FUNCTIONS below. Anything else is blocked here in code.
//   Pompom never connects to any other college system (for example מידענט, where tuition is). No browsing, no payments.
#include "Desktop.h"
#import "Moodle_mac.h"
#import <Cocoa/Cocoa.h>
#import <Security/Security.h>
#import <WebKit/WebKit.h>

// ---------------------------------------------------------------- the allowlist
static NSArray* allowedFunctions() {
    return @[@"core_webservice_get_site_info",                 // your name / user id (to find your courses)
             @"core_enrol_get_users_courses",                  // the courses you're in
             @"core_course_get_contents",                      // the files in a course (slides)
             @"core_calendar_get_action_events_by_timesort"];  // upcoming assignments and deadlines
}

static NSString* const KEYCHAIN_SERVICE = @"com.pompom.moodle";
static NSString* const URL_KEY = @"PompomMoodleURL";
static NSString* const USERID_KEY = @"PompomMoodleUserId";

// ---------------------------------------------------------------- Keychain (the token)
static NSString* loadToken() {
    NSDictionary* query = @{(id)kSecClass: (id)kSecClassGenericPassword, (id)kSecAttrService: KEYCHAIN_SERVICE,
                            (id)kSecAttrAccount: @"token", (id)kSecReturnData: @YES, (id)kSecMatchLimit: (id)kSecMatchLimitOne};
    CFTypeRef result = NULL;
    if (SecItemCopyMatching((CFDictionaryRef)query, &result) != errSecSuccess || !result) return nil;
    NSString* token = [[[NSString alloc] initWithData:(NSData*)result encoding:NSUTF8StringEncoding] autorelease];
    CFRelease(result);
    return token;
}

static void deleteToken() {
    NSDictionary* query = @{(id)kSecClass: (id)kSecClassGenericPassword, (id)kSecAttrService: KEYCHAIN_SERVICE,
                            (id)kSecAttrAccount: @"token"};
    SecItemDelete((CFDictionaryRef)query);
}

static BOOL saveToken(NSString* token) {
    deleteToken();
    NSDictionary* item = @{(id)kSecClass: (id)kSecClassGenericPassword, (id)kSecAttrService: KEYCHAIN_SERVICE,
                           (id)kSecAttrAccount: @"token", (id)kSecAttrLabel: @"Pompom - Moodle",
                           (id)kSecAttrAccessible: (id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly,
                           (id)kSecValueData: [token dataUsingEncoding:NSUTF8StringEncoding]};
    return SecItemAdd((CFDictionaryRef)item, NULL) == errSecSuccess;
}

static NSString* moodleURL() { return [[NSUserDefaults standardUserDefaults] stringForKey:URL_KEY]; }

BOOL moodleConnected() { return moodleURL().length > 0 && loadToken().length > 0; }

// ---------------------------------------------------------------- talking to Moodle
static NSString* formEncode(NSDictionary* params) {
    NSMutableArray* parts = [NSMutableArray array];
    NSCharacterSet* allowed = [NSCharacterSet characterSetWithCharactersInString:
        @"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~"];
    for (NSString* key in params) {
        NSString* value = [NSString stringWithFormat:@"%@", params[key]];
        [parts addObject:[NSString stringWithFormat:@"%@=%@",
            [key stringByAddingPercentEncodingWithAllowedCharacters:allowed],
            [value stringByAddingPercentEncodingWithAllowedCharacters:allowed]]];
    }
    return [parts componentsJoinedByString:@"&"];
}

// Pompom's own private connection to Moodle: nothing is saved on disk (no cache, no cookies), so the
// token and your course data never end up in a cache folder.
static NSURLSession* moodleSession() {
    static NSURLSession* s = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSURLSessionConfiguration* config = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        config.URLCache = nil;
        config.HTTPCookieStorage = nil;
        config.HTTPShouldSetCookies = NO;
        config.TLSMinimumSupportedProtocolVersion = tls_protocol_version_TLSv12;
        s = [[NSURLSession sessionWithConfiguration:config] retain];
    });
    return s;
}

// Only https addresses on this Moodle's own host
static BOOL isMoodleHTTPS(NSString* url) {
    NSURLComponents* c = [NSURLComponents componentsWithString:url ?: @""];
    return c && [c.scheme.lowercaseString isEqualToString:@"https"] && c.host.length > 0;
}

static void postForm(NSString* url, NSDictionary* params, void (^done)(id json, NSString* error)) {
    NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:url]];
    request.HTTPMethod = @"POST";
    request.timeoutInterval = 30;
    [request setValue:@"application/x-www-form-urlencoded" forHTTPHeaderField:@"Content-Type"];
    request.HTTPBody = [formEncode(params) dataUsingEncoding:NSUTF8StringEncoding];
    void (^callback)(id, NSString*) = [[done copy] autorelease];
    [[moodleSession() dataTaskWithRequest:request
                                     completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
        id json = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
        NSString* problem = nil;
        if (error) problem = @"לא הצלחתי להגיע ל-Moodle. יש אינטרנט?";
        else if (!json) problem = @"Moodle החזיר תשובה לא מובנת. אולי הכתובת לא נכונה?";
        else if ([json isKindOfClass:[NSDictionary class]] && (json[@"exception"] || json[@"error"]))
            problem = [NSString stringWithFormat:@"Moodle אומר: %@", json[@"message"] ?: json[@"error"]];
        dispatch_async(dispatch_get_main_queue(), ^{ callback(problem ? nil : json, problem); });
    }] resume];
}

// Every call to Moodle goes through here, and here is the allowlist check.
static void callMoodle(NSString* function, NSDictionary* params, void (^done)(id json, NSString* error)) {
    if (![allowedFunctions() containsObject:function]) {
        done(nil, [NSString stringWithFormat:@"blocked: %@ is not on Pompom's allowlist", function]);
        return;
    }
    NSString* token = loadToken();
    NSString* base = moodleURL();
    if (!token || !base) { done(nil, @"עוד לא התחברנו ל-Moodle."); return; }
    if (!isMoodleHTTPS(base)) { done(nil, @"blocked: Moodle address is not https"); return; }
    NSMutableDictionary* all = [NSMutableDictionary dictionaryWithDictionary:params ?: @{}];
    all[@"wstoken"] = token;
    all[@"wsfunction"] = function;
    all[@"moodlewsrestformat"] = @"json";
    postForm([base stringByAppendingString:@"/webservice/rest/server.php"], all, done);
}

// ---------------------------------------------------------------- login
// The college signs you in on its own login page (single sign-on), so Pompom can't just send a user name and password.
// Instead Pompom opens Moodle's official "log in for an app" page in a small private browser window (the same page the
// Moodle phone app uses). You type your password there, on the college's own page - Pompom never sees it.
// When you're in, Moodle hands back a token through the pompommoodle:// address, which Pompom catches and keeps in the Keychain.
static NSString* const DEFAULT_MOODLE = @"https://moodle.colman.ac.il";   // the College of Management's Moodle
static NSString* const LOGIN_SCHEME = @"pompommoodle";

static void finishLogin(NSString* base, NSString* token, void (^finish)(BOOL, NSString*)) {
    if (!saveToken(token)) { finish(NO, @"לא הצלחתי לשמור את מפתח הגישה ב-Keychain."); return; }
    [[NSUserDefaults standardUserDefaults] setObject:base forKey:URL_KEY];
    callMoodle(@"core_webservice_get_site_info", @{}, ^(id info, NSString* infoError) {
        if (!info) { finish(NO, infoError); return; }
        [[NSUserDefaults standardUserDefaults] setObject:info[@"userid"] forKey:USERID_KEY];
        finish(YES, [NSString stringWithFormat:@"התחברנו ל-%@ 🎉 היי %@! עכשיו אני יכול להראות לך מה צריך להגיש ולהוריד מצגות חדשות.",
                     info[@"sitename"] ?: @"Moodle", info[@"firstname"] ?: @""]);
        moodleRefreshBadge();
    });
}

@interface PompomMoodleLogin : NSObject <WKNavigationDelegate, NSWindowDelegate> {
@public
    NSWindow* window;
    WKWebView* web;
    NSString* base;
    void (^done)(BOOL, NSString*);
    BOOL finished;
}
@end

static PompomMoodleLogin* g_login = nil;

@implementation PompomMoodleLogin
- (void)webView:(WKWebView*)webView decidePolicyForNavigationAction:(WKNavigationAction*)action
                                                    decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    NSURL* url = action.request.URL;
    if (![url.scheme.lowercaseString isEqualToString:LOGIN_SCHEME]) { decisionHandler(WKNavigationActionPolicyAllow); return; }
    decisionHandler(WKNavigationActionPolicyCancel);
    // pompommoodle://token=BASE64("signature:::token[:::privatetoken]")
    NSString* s = url.absoluteString;
    NSRange r = [s rangeOfString:@"token="];
    NSString* b64 = r.location == NSNotFound ? @"" : [[s substringFromIndex:NSMaxRange(r)] stringByRemovingPercentEncoding];
    NSData* data = [[[NSData alloc] initWithBase64EncodedString:b64 ?: @"" options:NSDataBase64DecodingIgnoreUnknownCharacters] autorelease];
    NSString* decoded = data ? [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease] : nil;
    NSArray* parts = [decoded componentsSeparatedByString:@":::"];
    NSString* token = parts.count >= 2 ? parts[1] : nil;
    [self close:token];
}

- (void)close:(NSString*)token {
    if (finished) return;
    finished = YES;
    void (^callback)(BOOL, NSString*) = [[done retain] autorelease];
    NSString* site = [[base retain] autorelease];
    web.navigationDelegate = nil;
    window.delegate = nil;
    [window orderOut:nil];
    if (token.length) finishLogin(site, token, callback);
    else callback(NO, @"ההתחברות בוטלה או לא הצליחה. אפשר לנסות שוב מכפתור 🎓.");
    [g_login autorelease];
    g_login = nil;
}

- (void)windowWillClose:(NSNotification*)note { [self close:nil]; }

- (void)dealloc {
    [web release];
    [window release];
    [base release];
    [done release];
    [super dealloc];
}
@end

void moodleLogin(void (^done)(BOOL ok, NSString* message)) {
    if (g_login) { [g_login->window makeKeyAndOrderFront:nil]; return; }
    PompomMoodleLogin* login = [[PompomMoodleLogin alloc] init];
    login->base = [(moodleURL() ?: DEFAULT_MOODLE) copy];
    login->done = [done copy];

    WKWebViewConfiguration* config = [[[WKWebViewConfiguration alloc] init] autorelease];
    config.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];   // private: nothing is kept after the window closes
    NSRect frame = NSMakeRect(0, 0, 480, 640);
    login->web = [[WKWebView alloc] initWithFrame:frame configuration:config];
    login->web.navigationDelegate = login;
    login->window = [[NSWindow alloc] initWithContentRect:frame
                                                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                                                  backing:NSBackingStoreBuffered defer:NO];
    login->window.releasedWhenClosed = NO;
    login->window.title = @"התחברות ל-Moodle (בדף של המכללה)";
    login->window.contentView = login->web;
    login->window.delegate = login;
    login->window.level = NSFloatingWindowLevel;
    [login->window center];
    g_login = login;

    NSString* passport = [NSString stringWithFormat:@"%u", arc4random()];
    NSString* launch = [NSString stringWithFormat:@"%@/admin/tool/mobile/launch.php?service=moodle_mobile_app&passport=%@&urlscheme=%@",
                        login->base, passport, LOGIN_SCHEME];
    [login->web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:launch]]];
    [NSApp activateIgnoringOtherApps:YES];
    [login->window makeKeyAndOrderFront:nil];
}

// The simplest way: in Moodle, the "Security keys" page (user/managetoken.php) shows a key for "Moodle mobile web service".
// You copy it once and paste it here. From then on Pompom works quietly in the background - no login window ever.
void moodleLoginWithKey(void (^done)(BOOL ok, NSString* message)) {
    NSString* base = moodleURL() ?: DEFAULT_MOODLE;
    NSAlert* alert = [[[NSAlert alloc] init] autorelease];
    alert.messageText = @"מפתח גישה ל-Moodle";
    alert.informativeText = [NSString stringWithFormat:
        @"ב-Moodle: לחיצה על השם שלך ← העדפות ← מפתחות אבטחה (Security keys), ומעתיקים את המפתח של "
         "\"Moodle mobile web service\".\n\nאו ישירות בכתובת:\n%@/user/managetoken.php", base];
    [alert addButtonWithTitle:@"התחברות"];
    [alert addButtonWithTitle:@"פתח את הדף בדפדפן"];
    [alert addButtonWithTitle:@"ביטול"];
    NSSecureTextField* keyField = [[[NSSecureTextField alloc] initWithFrame:NSMakeRect(0, 0, 300, 24)] autorelease];
    keyField.placeholderString = @"הדבק כאן את המפתח";
    alert.accessoryView = keyField;
    alert.window.initialFirstResponder = keyField;
    [NSApp activateIgnoringOtherApps:YES];
    NSModalResponse answer = [alert runModal];
    if (answer == NSAlertSecondButtonReturn) {
        [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:[base stringByAppendingString:@"/user/managetoken.php"]]];
        return;
    }
    if (answer != NSAlertFirstButtonReturn) return;
    NSString* key = [keyField.stringValue stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    keyField.stringValue = @"";
    NSCharacterSet* notHex = [[NSCharacterSet characterSetWithCharactersInString:@"0123456789abcdefABCDEF"] invertedSet];
    if (key.length < 20 || [key rangeOfCharacterFromSet:notHex].location != NSNotFound) {
        done(NO, @"זה לא נראה כמו מפתח של Moodle (רצף ארוך של אותיות ומספרים). נסה להעתיק אותו שוב.");
        return;
    }
    void (^finish)(BOOL, NSString*) = [[done copy] autorelease];
    finishLogin(base, key, ^(BOOL ok, NSString* message) {
        if (!ok) deleteToken();   // a wrong key is not kept
        finish(ok, ok ? message : [NSString stringWithFormat:@"המפתח לא עבד. %@", message ?: @""]);
    });
}

void moodleLogout() {
    deleteToken();
    [[NSUserDefaults standardUserDefaults] removeObjectForKey:USERID_KEY];
    [[NSApp dockTile] setBadgeLabel:nil];
}

// ---------------------------------------------------------------- deadlines
static NSString* dueText(NSTimeInterval when) {
    NSDate* date = [NSDate dateWithTimeIntervalSince1970:when];
    NSDateFormatter* f = [[[NSDateFormatter alloc] init] autorelease];
    f.locale = [NSLocale localeWithLocaleIdentifier:@"he_IL"];
    f.dateFormat = @"EEEE d/M בשעה HH:mm";
    double hours = (when - [[NSDate date] timeIntervalSince1970]) / 3600.0;
    NSString* soon = hours < 24 ? @" ⏰ פחות מיממה!" : hours < 72 ? @" (בעוד כמה ימים)" : @"";
    return [[f stringFromDate:date] stringByAppendingString:soon];
}

static void fetchEvents(void (^done)(NSArray* events, NSString* error)) {
    NSString* now = [NSString stringWithFormat:@"%lld", (long long)[[NSDate date] timeIntervalSince1970]];
    void (^callback)(NSArray*, NSString*) = [[done copy] autorelease];
    callMoodle(@"core_calendar_get_action_events_by_timesort", @{@"timesortfrom": now, @"limitnum": @"30"},
               ^(id json, NSString* error) {
        NSArray* events = [json isKindOfClass:[NSDictionary class]] ? json[@"events"] : nil;
        callback([events isKindOfClass:[NSArray class]] ? events : nil, error);
    });
}

void moodleRefreshBadge() {
    if (!moodleConnected()) return;
    fetchEvents(^(NSArray* events, NSString* error) {
        if (!events) return;
        double now = [[NSDate date] timeIntervalSince1970];
        int soon = 0;
        for (NSDictionary* e in events) if ([e[@"timesort"] doubleValue] - now < 48 * 3600) ++soon;
        [[NSApp dockTile] setBadgeLabel:soon > 0 ? [NSString stringWithFormat:@"%d", soon] : nil];
    });
}

void moodleDeadlines(void (^done)(NSString* text)) {
    void (^callback)(NSString*) = [[done copy] autorelease];
    fetchEvents(^(NSArray* events, NSString* error) {
        if (!events) { callback(error ?: @"לא הצלחתי לקרוא את המטלות."); return; }
        if (events.count == 0) { callback(@"אין שום הגשה קרובה ב-Moodle 🎉 זמן ללמוד בשקט."); return; }
        NSMutableString* text = [NSMutableString stringWithString:@"מה צריך להגיש בקרוב 📅\n"];
        for (NSDictionary* e in events) {
            NSString* course = [e[@"course"] isKindOfClass:[NSDictionary class]] ? e[@"course"][@"fullname"] : nil;
            [text appendFormat:@"\n📌 %@\n    %@%@\n", e[@"name"] ?: @"",
                course ? [course stringByAppendingString:@" · "] : @"", dueText([e[@"timesort"] doubleValue])];
        }
        callback(text);
        moodleRefreshBadge();
    });
}

// ---------------------------------------------------------------- slides
NSString* moodleFolder() {
    return [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/Pompom Moodle"];
}

static NSString* safeName(NSString* s) {
    if (![s isKindOfClass:[NSString class]]) s = @"";
    NSMutableCharacterSet* bad = [NSMutableCharacterSet characterSetWithCharactersInString:@"/:\\"];
    [bad formUnionWithCharacterSet:[NSCharacterSet controlCharacterSet]];
    NSString* t = [[s componentsSeparatedByCharactersInSet:bad] componentsJoinedByString:@"-"];
    t = [t stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@" \t\n."]];   // no "..", no hidden files
    if (t.length > 120) t = [t substringToIndex:120];
    return t.length ? t : @"קורס";
}

// The final path must stay inside ~/Documents/Pompom Moodle
static BOOL insideMoodleFolder(NSString* path) {
    NSString* root = [moodleFolder().stringByStandardizingPath stringByAppendingString:@"/"];
    return [path.stringByStandardizingPath hasPrefix:root];
}

// Only files from this Moodle's own file service, never another address
static NSURL* downloadURL(NSString* fileurl, NSString* token) {
    if (![fileurl isKindOfClass:[NSString class]] || !token || !moodleURL()) return nil;
    NSURLComponents* file = [NSURLComponents componentsWithString:fileurl];
    NSURLComponents* site = [NSURLComponents componentsWithString:moodleURL()];
    if (!file || !site.host || ![file.host.lowercaseString isEqualToString:site.host.lowercaseString] ||
        ![file.scheme.lowercaseString isEqualToString:@"https"]) return nil;
    if (![file.path containsString:@"/webservice/pluginfile.php/"]) return nil;
    NSMutableArray* items = [NSMutableArray arrayWithArray:file.queryItems ?: @[]];
    [items addObject:[NSURLQueryItem queryItemWithName:@"token" value:token]];
    file.queryItems = items;
    return file.URL;
}

void moodleDownloadSlides(void (^progress)(NSString* status), void (^done)(NSString* text)) {
    void (^say)(NSString*) = [[progress copy] autorelease];
    void (^finish)(NSString*) = [[done copy] autorelease];
    id userid = [[NSUserDefaults standardUserDefaults] objectForKey:USERID_KEY];
    if (!userid) { finish(@"עוד לא התחברנו ל-Moodle."); return; }

    callMoodle(@"core_enrol_get_users_courses", @{@"userid": userid}, ^(id json, NSString* error) {
        if (![json isKindOfClass:[NSArray class]]) { finish(error ?: @"לא הצלחתי לקרוא את רשימת הקורסים."); return; }
        double now = [[NSDate date] timeIntervalSince1970];
        NSMutableArray* courses = [NSMutableArray array];
        for (NSDictionary* c in json) {
            double end = [c[@"enddate"] doubleValue];
            if ([c[@"hidden"] boolValue] || (end > 0 && end < now - 30 * 86400)) continue;   // only current courses
            [courses addObject:c];
        }
        if (courses.count == 0) { finish(@"לא מצאתי קורסים פעילים ב-Moodle."); return; }

        say([NSString stringWithFormat:@"🔍 בודק %lu קורסים ב-Moodle…", (unsigned long)courses.count]);
        NSString* token = loadToken();
        NSArray* types = @[@"pdf", @"pptx", @"ppt", @"docx", @"doc"];
        __block NSInteger remaining = (NSInteger)courses.count;
        NSMutableArray* newFiles = [NSMutableArray array];
        dispatch_group_t downloads = dispatch_group_create();

        for (NSDictionary* course in courses) {
            NSString* courseName = safeName(course[@"fullname"] ?: course[@"shortname"] ?: @"");
            callMoodle(@"core_course_get_contents", @{@"courseid": course[@"id"]}, ^(id sections, NSString* err) {
                if ([sections isKindOfClass:[NSArray class]]) {
                    NSString* dir = [moodleFolder() stringByAppendingPathComponent:courseName];
                    for (NSDictionary* section in sections) {
                        NSArray* modules = section[@"modules"];
                        if (![modules isKindOfClass:[NSArray class]]) continue;
                        for (NSDictionary* mod in modules) {
                            if (![@[@"resource", @"folder"] containsObject:mod[@"modname"] ?: @""]) continue;
                            NSArray* contents = mod[@"contents"];
                            if (![contents isKindOfClass:[NSArray class]]) continue;
                            for (NSDictionary* f in contents) {
                                NSString* name = f[@"filename"];
                                if (![f[@"type"] isEqual:@"file"] || ![name isKindOfClass:[NSString class]]) continue;
                                if (![types containsObject:name.pathExtension.lowercaseString]) continue;
                                NSString* target = [dir stringByAppendingPathComponent:safeName(name)];
                                if (!insideMoodleFolder(target)) continue;
                                if ([f[@"filesize"] unsignedLongLongValue] > 300ULL * 1024 * 1024) continue;   // no huge files (disk space)
                                NSDictionary* attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:target error:nil];
                                if (attrs && [attrs fileSize] == [f[@"filesize"] unsignedLongLongValue]) continue;   // already have it
                                NSURL* url = downloadURL(f[@"fileurl"], token);
                                if (!url) continue;
                                dispatch_group_enter(downloads);
                                [[moodleSession() downloadTaskWithURL:url
                                    completionHandler:^(NSURL* location, NSURLResponse* response, NSError* dlError) {
                                    NSURL* finalURL = response.URL;   // after any redirect: still the same Moodle, over https
                                    BOOL sameSite = [finalURL.scheme isEqualToString:@"https"] && [finalURL.host isEqualToString:url.host];
                                    if (location && !dlError && sameSite && [response isKindOfClass:[NSHTTPURLResponse class]] &&
                                        [(NSHTTPURLResponse*)response statusCode] == 200) {
                                        NSFileManager* fm = [NSFileManager defaultManager];
                                        [fm createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
                                        [fm removeItemAtPath:target error:nil];
                                        if ([fm moveItemAtURL:location toURL:[NSURL fileURLWithPath:target] error:nil]) {
                                            dispatch_async(dispatch_get_main_queue(), ^{
                                                [newFiles addObject:[NSString stringWithFormat:@"%@ · %@", courseName, name]];
                                            });
                                        }
                                    }
                                    dispatch_async(dispatch_get_main_queue(), ^{ dispatch_group_leave(downloads); });
                                }] resume];
                            }
                        }
                    }
                }
                if (--remaining == 0) {   // all courses checked: wait for the downloads, then report
                    dispatch_group_notify(downloads, dispatch_get_main_queue(), ^{
                        if (newFiles.count == 0) {
                            finish(@"אין מצגות חדשות ב-Moodle, יש לך כבר הכל 👍");
                        } else {
                            NSMutableString* text = [NSMutableString stringWithFormat:
                                @"הורדתי %lu קבצים חדשים 📥\n", (unsigned long)newFiles.count];
                            for (NSString* n in newFiles) [text appendFormat:@"\n• %@", n];
                            [text appendString:@"\n\nהם בתיקייה Documents/Pompom Moodle. לחץ 📎 כדי שאלמד אותך מאחד מהם."];
                            finish(text);
                        }
                        dispatch_release(downloads);
                    });
                }
            });
        }
    });
}

// ---------------------------------------------------------------- background check (the Dock badge)
@interface PompomMoodleTimer : NSObject
- (void)tick:(NSTimer*)timer;
@end
@implementation PompomMoodleTimer
- (void)tick:(NSTimer*)timer { moodleRefreshBadge(); }
@end

namespace desktop {
void startMoodleWatch() {
    static PompomMoodleTimer* target = nil;
    if (target) return;
    target = [[PompomMoodleTimer alloc] init];
    // a little after start, then every 3 hours: how many deadlines are in the next 48 hours (number on the Dock icon)
    [NSTimer scheduledTimerWithTimeInterval:15 target:target selector:@selector(tick:) userInfo:nil repeats:NO];
    [NSTimer scheduledTimerWithTimeInterval:3 * 3600 target:target selector:@selector(tick:) userInfo:nil repeats:YES];
}
}
