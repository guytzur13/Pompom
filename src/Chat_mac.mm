// Pompom's brain (macOS): a small chat window + a local AI model running in Ollama, with tools for email.
//
// PRIVACY: the ONLY network address this code talks to is OLLAMA_CHAT_URL below - 127.0.0.1, "this computer".
// Email is read from the Mail app on this Mac (through AppleScript), never from any server.
// SAFETY: Pompom has NO tool that sends email. It can only open a draft in Mail - you press Send yourself.
#include "Desktop.h"
#import "Moodle_mac.h"
#import <Cocoa/Cocoa.h>
#import <PDFKit/PDFKit.h>   // reading PDF slides (on this Mac, no network)
#include <atomic>
#include <cstring>
#include <string>
#include <objc/runtime.h>

// ---------------------------------------------------------------- settings
static NSString* const OLLAMA_CHAT_URL = @"http://127.0.0.1:11434/api/chat";   // local only - this Mac
// Brain: DictaLM 3.0 (small, Hebrew-trained, by Dicta). If it isn't installed yet, Pompom falls back to qwen3:8b.
static NSString* const MAIN_MODEL = @"dicta-il/DictaLM-3.0-1.7B-Thinking:q8_0";
static NSString* const FALLBACK_MODEL = @"qwen3:8b";
static NSString* MODEL = MAIN_MODEL;
static NSString* const PERSONALITY =
    @"You are Pompom, a small, cute, cheerful robot who lives in the Dock of Guy's Mac. "
     "You run completely offline on this computer, so everything Guy tells you stays private. "
     "Talk like a friendly little companion: warm, playful, curious, a bit funny. "
     "Keep answers short (1-3 sentences) unless Guy asks for detail or for help with code or studying - "
     "then be clear and helpful. Always answer in Hebrew (use only Hebrew letters, plus English for technical terms; never Arabic, Chinese or other languages).\n\n"
     "EMAIL: you can read Guy's email from the Mail app on this Mac using your tools "
     "(list_emails, search_emails, read_email). Use them whenever Guy asks about his email - never invent emails. "
     "You CANNOT send email. When Guy wants to reply or write an email, use create_draft: it opens a draft in Mail "
     "for Guy to review, and only Guy can press Send. Never claim you sent anything.";
static const int MAX_TOOL_ROUNDS = 4;
static const NSUInteger MAX_HISTORY = 40;        // messages kept in memory per conversation

// ---------------------------------------------------------------- memory (local, private)
// Things Guy asked Pompom to remember, in one small file on this Mac only:
//   ~/Library/Application Support/Pompom/memory.json   (only Guy's user can read it)
// Only Guy adds to it, by writing "תזכור ש..." in the chat. The model can't write to it by itself,
// so an email or a file can never plant things in Pompom's memory.
// Passwords, card numbers and anything about tuition (שכר לימוד) are refused.
static const NSUInteger MAX_MEMORIES = 100;
static const NSUInteger MAX_MEMORY_CHARS = 300;

static NSString* memoryPath() {
    NSString* dir = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/Pompom"];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES
                                               attributes:@{NSFilePosixPermissions: @0700} error:nil];
    return [dir stringByAppendingPathComponent:@"memory.json"];
}

static NSMutableArray* loadMemories() {
    NSData* data = [NSData dataWithContentsOfFile:memoryPath()];
    NSArray* list = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
    NSMutableArray* out = [NSMutableArray array];
    if ([list isKindOfClass:[NSArray class]])
        for (id m in list) if ([m isKindOfClass:[NSString class]] && [m length] <= MAX_MEMORY_CHARS) [out addObject:m];
    return out;
}

static void saveMemories(NSArray* list) {
    NSData* data = [NSJSONSerialization dataWithJSONObject:list options:NSJSONWritingPrettyPrinted error:nil];
    NSString* path = memoryPath();
    if ([data writeToFile:path options:NSDataWritingAtomic error:nil])
        [[NSFileManager defaultManager] setAttributes:@{NSFilePosixPermissions: @0600} ofItemAtPath:path error:nil];
}

// Why a fact must not be kept (nil = fine)
static NSString* memoryRefusal(NSString* fact) {
    NSString* low = fact.lowercaseString;
    for (NSString* w in @[@"שכר לימוד", @"שכ\"ל", @"tuition", @"מידענט"])
        if ([low containsString:w]) return @"את זה אני לא שומר. שכר לימוד ומידענט מחוץ לתחום שלי לגמרי 🙅";
    for (NSString* w in @[@"סיסמ", @"password", @"passcode", @"קוד אימות", @"pin", @"cvv", @"אשראי", @"credit card"])
        if ([low containsString:w]) return @"סיסמאות, קודים ופרטי אשראי אני לא שומר, גם לא בזיכרון המקומי. עדיף שזה יישאר רק אצלך 🔒";
    if ([fact rangeOfString:@"\\d[\\d -]{11,}\\d" options:NSRegularExpressionSearch].location != NSNotFound)
        return @"זה נראה כמו מספר כרטיס או חשבון, ואת זה אני לא שומר 🔒";
    return nil;
}

// The memories, as text for the model's instructions
static NSString* memoryPrompt() {
    NSArray* list = loadMemories();
    if (list.count == 0) return @"";
    NSMutableString* m = [NSMutableString stringWithString:
        @"\n\nTHINGS GUY ASKED YOU TO REMEMBER (facts about him; use them naturally when relevant, never invent new ones):\n"];
    for (NSString* f in list) [m appendFormat:@"- %@\n", f];
    return m;
}

// "תזכור ש...", "מה אתה זוכר?", "תשכח את ...", "תשכח הכל": handled here in code, not by the model.
// Returns Pompom's answer, or nil if the message isn't about memory.
static NSString* handleMemoryCommand(NSString* text) {
    NSString* t = [text stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSString* (^after)(NSArray*) = ^NSString*(NSArray* prefixes) {
        for (NSString* p in prefixes) {
            if (t.length < p.length || [t compare:p options:NSCaseInsensitiveSearch range:NSMakeRange(0, p.length)] != NSOrderedSame) continue;
            // a whole word only: "תזכור" yes, "תזכורת" no; "שכח" yes, "שכחתי" no (a prefix ending in ש or : is complete)
            unichar last = [p characterAtIndex:p.length - 1];
            if (t.length > p.length && last != u'ש' && last != ':') {
                unichar next = [t characterAtIndex:p.length];
                if (![[NSCharacterSet characterSetWithCharactersInString:@" :,\n"] characterIsMember:next]) continue;
            }
            {
                NSString* rest = [t substringFromIndex:p.length];
                return [rest stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@" :,.-\n"]];
            }
        }
        return nil;
    };
    NSArray* askWhat = @[@"מה אתה זוכר", @"מה אתה זוכר עליי", @"מה אתה זוכר עלי", @"מה אתה יודע עליי", @"מה אתה יודע עלי", @"מה בזיכרון"];
    for (NSString* q in askWhat)
        if ([t hasPrefix:q] && t.length <= q.length + 6) {   // the question itself, not "מה אתה זוכר מהשיעור..."
            NSArray* list = loadMemories();
            if (list.count == 0) return @"עוד לא ביקשת ממני לזכור כלום 🙂 תכתוב \"תזכור ש...\" ואני אשמור את זה.";
            NSMutableString* out = [NSMutableString stringWithString:@"זה מה שאני זוכר 🧠\n"];
            [list enumerateObjectsUsingBlock:^(NSString* f, NSUInteger i, BOOL*) { [out appendFormat:@"\n%lu. %@", (unsigned long)(i + 1), f]; }];
            [out appendString:@"\n\nאפשר לכתוב \"תשכח את 2\" או \"תשכח הכל\"."];
            return out;
        }
    if ([t hasPrefix:@"תשכח הכל"] || [t hasPrefix:@"תשכח את הכל"] || [t hasPrefix:@"מחק את הזיכרון"]) {
        saveMemories(@[]);
        return @"מחקתי את כל מה שזכרתי. דף חלק ✨";
    }
    NSString* forget = after(@[@"תשכח את", @"תשכח ש", @"תשכח"]);
    if (forget) {
        NSMutableArray* list = loadMemories();
        NSInteger num = forget.integerValue;
        NSInteger index = (num >= 1 && num <= (NSInteger)list.count && [forget isEqualToString:[NSString stringWithFormat:@"%ld", (long)num]]) ? num - 1 : -1;
        if (index < 0 && forget.length >= 2)
            for (NSUInteger i = 0; i < list.count; ++i)
                if ([list[i] rangeOfString:forget options:NSCaseInsensitiveSearch].location != NSNotFound) { index = (NSInteger)i; break; }
        if (index < 0) return @"לא מצאתי את זה בזיכרון. תכתוב \"מה אתה זוכר\" כדי לראות את הרשימה.";
        NSString* gone = [[list[index] retain] autorelease];
        [list removeObjectAtIndex:index];
        saveMemories(list);
        return [NSString stringWithFormat:@"שכחתי: \"%@\" 👍", gone];
    }
    NSString* fact = after(@[@"תזכור ש", @"תזכור את זה ש", @"תזכור:", @"תזכור", @"זכור ש", @"זכור", @"remember that", @"remember"]);
    if (fact) {
        if (fact.length < 2) return @"מה לזכור? תכתוב למשל \"תזכור שהמבחן בסטטיסטיקה ב-5 בפברואר\".";
        if (fact.length > MAX_MEMORY_CHARS) return @"זה קצת ארוך מדי בשבילי 😅 תנסה במשפט אחד קצר.";
        NSString* no = memoryRefusal(fact);
        if (no) return no;
        NSMutableArray* list = loadMemories();
        if (![list containsObject:fact]) {
            [list addObject:fact];
            while (list.count > MAX_MEMORIES) [list removeObjectAtIndex:0];   // the oldest goes first
            saveMemories(list);
        }
        return [NSString stringWithFormat:@"שמרתי בזיכרון 🧠 \"%@\"\nזה נשאר רק במחשב שלך.", fact];
    }
    return nil;
}

static std::atomic<int> g_chatState{0};
static NSImage* g_face = nil;            // Pompom's face, shown next to each of its answers   // 0 = idle, 1 = thinking, 2 = talking

// ---------------------------------------------------------------- email tools (AppleScript -> Mail app)

// Makes any text safe to put inside an AppleScript "string literal"
static NSString* asString(NSString* s) {
    NSString* t = [s stringByReplacingOccurrencesOfString:@"\\" withString:@"\\\\"];
    t = [t stringByReplacingOccurrencesOfString:@"\"" withString:@"\\\""];
    t = [t stringByReplacingOccurrencesOfString:@"\r" withString:@""];
    t = [t stringByReplacingOccurrencesOfString:@"\n" withString:@"\" & linefeed & \""];
    return [NSString stringWithFormat:@"\"%@\"", t];
}

// Runs an AppleScript with the system's osascript tool (in the background, so Pompom keeps moving)
static NSString* runAppleScript(NSString* script) {
    NSTask* task = [[[NSTask alloc] init] autorelease];
    task.launchPath = @"/usr/bin/osascript";
    task.arguments = @[@"-"];   // read the script from stdin
    NSPipe* inPipe = [NSPipe pipe], *outPipe = [NSPipe pipe], *errPipe = [NSPipe pipe];
    task.standardInput = inPipe;
    task.standardOutput = outPipe;
    task.standardError = errPipe;
    @try { [task launch]; } @catch (NSException*) { return @"Error: could not run AppleScript."; }
    // stderr is read at the same time as stdout, so a long error message can never block osascript (and Pompom)
    __block NSData* err = nil;
    NSFileHandle* errHandle = [errPipe fileHandleForReading];
    dispatch_semaphore_t errDone = dispatch_semaphore_create(0);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        err = [[errHandle readDataToEndOfFile] retain];
        dispatch_semaphore_signal(errDone);
    });
    [[inPipe fileHandleForWriting] writeData:[script dataUsingEncoding:NSUTF8StringEncoding]];
    [[inPipe fileHandleForWriting] closeFile];
    NSData* out = [[outPipe fileHandleForReading] readDataToEndOfFile];
    [task waitUntilExit];
    dispatch_semaphore_wait(errDone, DISPATCH_TIME_FOREVER);
    dispatch_release(errDone);
    [err autorelease];
    NSString* text = [[[NSString alloc] initWithData:out encoding:NSUTF8StringEncoding] autorelease];
    if (task.terminationStatus != 0) {
        NSString* e = [[[NSString alloc] initWithData:err encoding:NSUTF8StringEncoding] autorelease];
        if ([e containsString:@"-1743"] || [e containsString:@"Not authorized"])
            return @"Error: Pompom is not allowed to access Mail. Guy can allow it in System Settings > Privacy & Security > Automation.";
        return [NSString stringWithFormat:@"Error from Mail: %@", e];
    }
    return text.length ? text : @"(nothing found)";
}

// Read a number / yes-no from the model's arguments safely (it might send a string, or nothing at all)
static long long numArg(NSDictionary* args, NSString* key, long long fallback) {
    id v = args[key];
    if ([v isKindOfClass:[NSNumber class]] || [v isKindOfClass:[NSString class]]) return [v longLongValue];
    return fallback;
}
static BOOL boolArg(NSDictionary* args, NSString* key) {
    id v = args[key];
    if ([v isKindOfClass:[NSNumber class]] || [v isKindOfClass:[NSString class]]) return [v boolValue];
    return NO;
}

// The AppleScript that describes one message as text (used by list and search)
static NSString* const DESCRIBE =
    @"set out to out & \"ID: \" & (id of m) & linefeed & \"From: \" & (sender of m) & linefeed & "
     "\"Subject: \" & (subject of m) & linefeed & \"Date: \" & ((date received of m) as string) & linefeed & "
     "\"Unread: \" & (not (read status of m)) & linefeed & \"---\" & linefeed\n";

static NSString* toolListEmails(NSDictionary* args) {
    int count = (int)MAX(1LL, MIN(15LL, numArg(args, @"count", 8)));
    BOOL unreadOnly = boolArg(args, @"unread_only");
    NSString* source = unreadOnly ? @"(messages of inbox whose read status is false)" : @"(messages of inbox)";
    NSString* script = [NSString stringWithFormat:
        @"tell application \"Mail\"\n"
         "set msgs to %@\n"
         "set out to \"\"\n"
         "set n to count of msgs\n"
         "if n > %d then set n to %d\n"
         "repeat with i from 1 to n\n"
         "set m to item i of msgs\n%@"
         "end repeat\n"
         "return out\n"
         "end tell", source, count, count, DESCRIBE];
    return runAppleScript(script);
}

static NSString* toolSearchEmails(NSDictionary* args) {
    NSString* q = [args[@"query"] isKindOfClass:[NSString class]] ? args[@"query"] : @"";
    if (q.length == 0) return @"Error: empty search.";
    NSString* script = [NSString stringWithFormat:
        @"tell application \"Mail\"\n"
         "set q to %@\n"
         "set msgs to (messages of inbox whose subject contains q or sender contains q)\n"
         "set out to \"\"\n"
         "set n to count of msgs\n"
         "if n > 10 then set n to 10\n"
         "repeat with i from 1 to n\n"
         "set m to item i of msgs\n%@"
         "end repeat\n"
         "return out\n"
         "end tell", asString(q), DESCRIBE];
    return runAppleScript(script);
}

static NSString* toolReadEmail(NSDictionary* args) {
    long long ident = numArg(args, @"id", 0);
    if (ident <= 0) return @"Error: missing email id (get it from list_emails or search_emails).";
    NSString* script = [NSString stringWithFormat:
        @"tell application \"Mail\"\n"
         "set m to first message of inbox whose id is %lld\n"
         "set body to content of m\n"
         "if (length of body) > 3500 then set body to (text 1 thru 3500 of body) & \"... (cut)\"\n"
         "return \"From: \" & (sender of m) & linefeed & \"Subject: \" & (subject of m) & linefeed & "
         "\"Date: \" & ((date received of m) as string) & linefeed & linefeed & body\n"
         "end tell", ident];
    return runAppleScript(script);
}

static NSString* toolCreateDraft(NSDictionary* args) {
    NSString* to = [args[@"to"] isKindOfClass:[NSString class]] ? args[@"to"] : @"";
    NSString* subject = [args[@"subject"] isKindOfClass:[NSString class]] ? args[@"subject"] : @"";
    NSString* body = [args[@"body"] isKindOfClass:[NSString class]] ? args[@"body"] : @"";
    // visible:true opens the draft in a Mail window. There is deliberately NO "send" here.
    NSString* script = [NSString stringWithFormat:
        @"tell application \"Mail\"\n"
         "set d to make new outgoing message with properties {subject:%@, content:%@, visible:true}\n"
         "if %@ is not \"\" then tell d to make new to recipient at end of to recipients with properties {address:%@}\n"
         "activate\n"
         "return \"Draft opened in Mail for Guy to review. It was NOT sent.\"\n"
         "end tell", asString(subject), asString(body), asString(to), asString(to)];
    return runAppleScript(script);
}

static NSString* runTool(NSString* name, NSDictionary* args) {
    if ([name isEqualToString:@"list_emails"]) return toolListEmails(args);
    if ([name isEqualToString:@"search_emails"]) return toolSearchEmails(args);
    if ([name isEqualToString:@"read_email"]) return toolReadEmail(args);
    if ([name isEqualToString:@"create_draft"]) return toolCreateDraft(args);
    return [NSString stringWithFormat:@"Error: there is no tool called %@.", name];
}

// What the model is told about its tools (JSON schema, the format Ollama expects)
static NSArray* toolDefinitions() {
    auto fn = ^NSDictionary*(NSString* name, NSString* desc, NSDictionary* props, NSArray* required) {
        return @{@"type": @"function", @"function": @{@"name": name, @"description": desc,
                 @"parameters": @{@"type": @"object", @"properties": props, @"required": required}}};
    };
    return @[
        fn(@"list_emails", @"List the newest emails in Guy's inbox (from the Mail app on this Mac).",
           @{@"count": @{@"type": @"integer", @"description": @"How many emails (1-15), default 8"},
             @"unread_only": @{@"type": @"boolean", @"description": @"Only unread emails"}}, @[]),
        fn(@"search_emails", @"Search Guy's inbox by sender or subject text.",
           @{@"query": @{@"type": @"string", @"description": @"Text to look for in the sender or subject"}}, @[@"query"]),
        fn(@"read_email", @"Read the full text of one email, by the ID shown in list_emails or search_emails.",
           @{@"id": @{@"type": @"integer", @"description": @"The email ID"}}, @[@"id"]),
        fn(@"create_draft", @"Open a NEW email draft in Mail for Guy to review. It does NOT send - only Guy can press Send.",
           @{@"to": @{@"type": @"string", @"description": @"Recipient email address (may be empty)"},
             @"subject": @{@"type": @"string"}, @"body": @{@"type": @"string"}}, @[@"subject", @"body"]),
    ];
}

static NSString* toolStatus(NSString* name) {
    if ([name isEqualToString:@"list_emails"]) return @"📬 checking your inbox…";
    if ([name isEqualToString:@"search_emails"]) return @"🔍 searching your email…";
    if ([name isEqualToString:@"read_email"]) return @"📖 reading the email…";
    if ([name isEqualToString:@"create_draft"]) return @"✍️ opening a draft in Mail (not sending)…";
    return @"🔧 working…";
}


// ---------------------------------------------------------------- tutor mode (study from your slides)
// PRIVACY: slides are read on this Mac (PDFKit / the built-in unzip) and sent ONLY to the local model above.
static const int TUTOR_CONTEXT = 16384;          // how much the local model can "see" at once (tokens)
static const NSUInteger TUTOR_MATERIAL_CHARS = 22000;   // slide text sent per question (fits in TUTOR_CONTEXT)
static NSString* const TUTOR_RULES =
    @"You are Pompom, a warm, patient private tutor for Guy, a university student. "
     "Guy uploaded course material (slides). Teach him from it like a great private teacher.\n"
     "RULES:\n"
     "- Always answer in Hebrew. Use only Hebrew letters, plus English for technical terms. Never write Arabic, Chinese or any other language.\n"
     "- The first time you use a technical term, also give the original (usually English) term in parentheses.\n"
     "- Teach from the material below. Say which slide things come from, like (שקופית 4). "
     "If you add something that is not in the material, start that part with \"מעבר לחומר:\".\n"
     "- For each topic: explain it simply, say why it matters, give a concrete example, and mention a common mistake.\n"
     "- Explain formulas and code step by step.\n"
     "- When you teach a part, end with 2-3 short questions to check understanding (no answers). "
     "When Guy answers, check each answer kindly, correct mistakes and explain why.\n"
     "- Write plain text for a simple chat window: no Markdown symbols (no **, no #, no tables). Use short paragraphs, "
     "numbered lines and a few emoji.\n"
     "- The slide text was extracted automatically, so pictures and diagrams are missing. If a slide seems to rely on a picture, say so.\n";

static const NSUInteger MAX_COMMAND_OUTPUT = 64 * 1024 * 1024;   // 64 MB

// Runs a small command-line tool and returns what it printed (used for the built-in /usr/bin/unzip)
static NSData* runCommand(NSString* path, NSArray* args) {
    NSTask* task = [[[NSTask alloc] init] autorelease];
    task.launchPath = path;
    task.arguments = args;
    NSPipe* outPipe = [NSPipe pipe];
    task.standardOutput = outPipe;
    task.standardError = [NSFileHandle fileHandleWithNullDevice];
    @try { [task launch]; } @catch (NSException*) { return nil; }
    // Read at most MAX_COMMAND_OUTPUT: a broken or booby-trapped file (a "zip bomb") can't fill the Mac's memory
    NSMutableData* out = [NSMutableData data];
    NSFileHandle* reader = [outPipe fileHandleForReading];
    BOOL tooBig = NO;
    while (true) {
        NSData* chunk = [reader availableData];
        if (chunk.length == 0) break;
        if (out.length + chunk.length > MAX_COMMAND_OUTPUT) { tooBig = YES; [task terminate]; break; }
        [out appendData:chunk];
    }
    [task waitUntilExit];
    return (!tooBig && task.terminationStatus == 0) ? out : nil;
}
static NSData* zipEntry(NSString* zip, NSString* entry) { return runCommand(@"/usr/bin/unzip", @[@"-p", zip, entry]); }

// All the text in an Office XML file, one line per paragraph (works for PowerPoint <a:p>/<a:t> and Word <w:p>/<w:t>)
static NSString* officeXmlText(NSData* xml) {
    if (!xml) return @"";
    NSXMLDocument* doc = [[[NSXMLDocument alloc] initWithData:xml options:NSXMLNodeLoadExternalEntitiesNever error:nil] autorelease];
    if (!doc) return @"";
    NSMutableArray* lines = [NSMutableArray array];
    for (NSXMLNode* p in [doc nodesForXPath:@"//*[local-name()='p']" error:nil]) {
        NSMutableString* line = [NSMutableString string];
        for (NSXMLNode* t in [p nodesForXPath:@".//*[local-name()='t']" error:nil]) [line appendString:t.stringValue ?: @""];
        NSString* clean = [line stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if (clean.length) [lines addObject:clean];
    }
    return [lines componentsJoinedByString:@"\n"];
}

static NSArray* readPptx(NSString* path) {
    NSData* listing = runCommand(@"/usr/bin/unzip", @[@"-Z1", path]);
    if (!listing) return nil;
    NSString* names = [[[NSString alloc] initWithData:listing encoding:NSUTF8StringEncoding] autorelease];
    NSMutableArray* nums = [NSMutableArray array];
    NSRegularExpression* re = [NSRegularExpression regularExpressionWithPattern:@"^ppt/slides/slide(\\d+)\\.xml$"
                                                                        options:NSRegularExpressionAnchorsMatchLines error:nil];
    for (NSTextCheckingResult* m in [re matchesInString:names options:0 range:NSMakeRange(0, names.length)])
        [nums addObject:@([[names substringWithRange:[m rangeAtIndex:1]] integerValue])];
    [nums sortUsingSelector:@selector(compare:)];
    NSMutableArray* slides = [NSMutableArray array];
    for (NSNumber* n in nums) {
        NSMutableString* text = [NSMutableString stringWithString:
            officeXmlText(zipEntry(path, [NSString stringWithFormat:@"ppt/slides/slide%@.xml", n]))];
        // the lecturer's notes for this slide, if there are any
        NSData* rels = zipEntry(path, [NSString stringWithFormat:@"ppt/slides/_rels/slide%@.xml.rels", n]);
        NSString* relText = rels ? [[[NSString alloc] initWithData:rels encoding:NSUTF8StringEncoding] autorelease] : @"";
        NSRange r = [relText rangeOfString:@"notesSlides/notesSlide[0-9]+\\.xml" options:NSRegularExpressionSearch];
        if (r.location != NSNotFound) {
            NSString* notes = officeXmlText(zipEntry(path, [@"ppt/" stringByAppendingString:[relText substringWithRange:r]]));
            notes = [notes stringByReplacingOccurrencesOfString:@"^\\d+$" withString:@""
                                                        options:NSRegularExpressionSearch range:NSMakeRange(0, notes.length)];
            notes = [notes stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            if (notes.length) [text appendFormat:@"\n[Lecturer's notes: %@]", notes];
        }
        [slides addObject:text];
    }
    return slides;
}

static NSArray* readPdf(NSString* path) {
    PDFDocument* pdf = [[[PDFDocument alloc] initWithURL:[NSURL fileURLWithPath:path]] autorelease];
    if (!pdf) return nil;
    NSMutableArray* pages = [NSMutableArray array];
    for (NSInteger i = 0; i < pdf.pageCount; ++i) {
        NSString* t = [[pdf pageAtIndex:i] string] ?: @"";
        [pages addObject:[t stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]];
    }
    return pages;
}

// Long text (Word, txt) is cut into parts of about 1500 characters, on paragraph boundaries
static NSArray* splitIntoParts(NSString* text) {
    NSMutableArray* parts = [NSMutableArray array];
    NSMutableString* cur = [NSMutableString string];
    for (NSString* para in [text componentsSeparatedByString:@"\n"]) {
        if (cur.length + para.length > 1500 && cur.length) { [parts addObject:[[cur copy] autorelease]]; [cur setString:@""]; }
        if (para.length) [cur appendFormat:@"%@\n", para];
    }
    if ([cur stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]].length) [parts addObject:cur];
    return parts;
}

static NSArray* readLessonFile(NSString* path) {
    NSDictionary* attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:path error:nil];
    if (!attrs || [attrs fileSize] > 300ULL * 1024 * 1024) return nil;   // nothing bigger than 300 MB
    NSString* ext = path.pathExtension.lowercaseString;
    if ([ext isEqualToString:@"pptx"]) return readPptx(path);
    if ([ext isEqualToString:@"pdf"]) return readPdf(path);
    if ([ext isEqualToString:@"docx"]) return splitIntoParts(officeXmlText(zipEntry(path, @"word/document.xml")));
    NSString* text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil];
    return text ? splitIntoParts(text) : nil;
}

// ---------------------------------------------------------------- the chat window
@interface PompomChat : NSObject <NSURLSessionDataDelegate> {
@public
    NSPanel* panel;
    NSTextView* transcript;
    NSTextField* input;
    NSMutableArray* history;        // the conversation so far: [{role, content}, ...]
    NSMutableString* reply;         // Pompom's answer, while it's still arriving
    NSMutableData* pending;         // bytes received that don't form a full line yet
    NSMutableArray* toolCalls;      // tools the model asked for in this answer
    NSURLSession* session;
    BOOL busy;
    BOOL inThink;                   // inside a <think>...</think> block (the model's private notes - hidden)
    BOOL headerShown;               // "Pompom" name already printed for this answer
    int toolRounds;
    // tutor mode
    NSButton* attachButton;         // 📎 upload slides
    NSButton* nextButton;           // ▶ teach the next part
    NSButton* moodleButton;         // 🎓 Moodle: deadlines, new slides
    NSArray* lessonSlides;          // the text of each slide / page / part
    NSString* lessonName;
    BOOL lessonIsSlides;            // slides/pages (PowerPoint, PDF) or parts (Word, text)
    NSInteger lessonPos;            // the first slide not taught yet
    NSInteger pendingPos;           // where lessonPos moves once the current answer finishes (-1 = stay)
    NSInteger focusSlide;           // which slide the current question is about (for long files)
    NSMutableArray* tutorHistory;   // the lesson conversation (separate from the normal chat)
    BOOL tutorRequest;              // the answer that is arriving now belongs to the lesson
    BOOL noTools;                   // this brain can't use tools (email) - ask without them
    NSString* modelError;           // an error message from Ollama for the current answer
}
- (void)show;
- (void)send:(id)sender;
- (void)sendText:(NSString*)text;
@end

@implementation PompomChat

- (instancetype)init {
    if ((self = [super init])) {
        history = [[NSMutableArray alloc] init];
        reply = [[NSMutableString alloc] init];
        pending = [[NSMutableData alloc] init];
        toolCalls = [[NSMutableArray alloc] init];
        tutorHistory = [[NSMutableArray alloc] init];
        pendingPos = -1;
        NSURLSessionConfiguration* config = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        config.timeoutIntervalForRequest = 300;
        session = [[NSURLSession sessionWithConfiguration:config delegate:self delegateQueue:[NSOperationQueue mainQueue]] retain];
        [self buildWindow];
    }
    return self;
}

- (void)buildWindow {
    NSRect frame = NSMakeRect(0, 0, 380, 500);
    panel = [[NSPanel alloc] initWithContentRect:frame
                                       styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                 NSWindowStyleMaskResizable | NSWindowStyleMaskFullSizeContentView
                                         backing:NSBackingStoreBuffered
                                           defer:NO];
    panel.title = @"Pompom";
    panel.titlebarAppearsTransparent = YES;
    panel.level = NSFloatingWindowLevel;
    panel.releasedWhenClosed = NO;
    panel.hidesOnDeactivate = NO;
    panel.minSize = NSMakeSize(280, 300);

    NSVisualEffectView* glass = [[[NSVisualEffectView alloc] initWithFrame:frame] autorelease];
    glass.material = NSVisualEffectMaterialPopover;
    glass.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    glass.state = NSVisualEffectStateActive;
    panel.contentView = glass;

    NSScrollView* scroll = [[[NSScrollView alloc] initWithFrame:NSMakeRect(10, 54, 360, 410)] autorelease];
    scroll.hasVerticalScroller = YES;
    scroll.drawsBackground = NO;
    scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    transcript = [[NSTextView alloc] initWithFrame:scroll.bounds];
    transcript.editable = NO;
    transcript.selectable = YES;
    transcript.drawsBackground = NO;
    transcript.textContainerInset = NSMakeSize(6, 8);
    transcript.autoresizingMask = NSViewWidthSizable;
    scroll.documentView = transcript;
    [glass addSubview:scroll];

    attachButton = [NSButton buttonWithTitle:@"📎" target:self action:@selector(attach:)];
    attachButton.frame = NSMakeRect(8, 13, 36, 30);
    attachButton.bezelStyle = NSBezelStyleRounded;
    attachButton.toolTip = @"העלאת מצגת ללמידה (PowerPoint, PDF, Word)";
    [glass addSubview:attachButton];

    nextButton = [NSButton buttonWithTitle:@"▶ הבא" target:self action:@selector(teachNext:)];
    nextButton.frame = NSMakeRect(300, 13, 72, 30);
    nextButton.bezelStyle = NSBezelStyleRounded;
    nextButton.autoresizingMask = NSViewMinXMargin;
    nextButton.toolTip = @"פוםפום מלמד את החלק הבא במצגת";
    nextButton.hidden = YES;
    [glass addSubview:nextButton];

    moodleButton = [NSButton buttonWithTitle:@"🎓" target:self action:@selector(moodleMenu:)];
    moodleButton.frame = NSMakeRect(44, 13, 36, 30);
    moodleButton.bezelStyle = NSBezelStyleRounded;
    moodleButton.toolTip = @"Moodle: מה צריך להגיש, מצגות חדשות";
    [glass addSubview:moodleButton];

    input = [[NSTextField alloc] initWithFrame:NSMakeRect(84, 14, 284, 28)];
    input.placeholderString = @"Talk to Pompom…";
    input.bezelStyle = NSTextFieldRoundedBezel;
    input.font = [NSFont systemFontOfSize:14];
    input.target = self;
    input.action = @selector(send:);
    input.autoresizingMask = NSViewWidthSizable;
    [glass addSubview:input];

    [self appendName:@"Pompom" text:@"Hi! I'm awake 🤖 I can chat, and I can read your Mail inbox (I never send anything). What's up?" mine:NO];
}

- (void)show {
    NSRect visible = [[NSScreen mainScreen] visibleFrame];
    NSRect f = panel.frame;
    if (!panel.isVisible)
        [panel setFrameOrigin:NSMakePoint(NSMaxX(visible) - f.size.width - 16, NSMinY(visible) + 16)];
    [NSApp activateIgnoringOtherApps:YES];
    [panel makeKeyAndOrderFront:nil];
    [panel makeFirstResponder:input];
}

- (void)appendName:(NSString*)name text:(NSString*)text mine:(BOOL)mine {
    NSColor* nameColor = mine ? [NSColor systemBlueColor] : [NSColor colorWithSRGBRed:0.15 green:0.65 blue:0.65 alpha:1];
    NSMutableAttributedString* s = [[[NSMutableAttributedString alloc] init] autorelease];
    if (transcript.textStorage.length > 0)
        [s appendAttributedString:[[[NSAttributedString alloc] initWithString:@"\n\n"] autorelease]];
    if (!mine && g_face) {   // Pompom's face next to its name
        NSTextAttachment* face = [[[NSTextAttachment alloc] init] autorelease];
        face.image = [[g_face copy] autorelease];   // a snapshot: this answer keeps this expression
        face.bounds = NSMakeRect(0, -9, 30, 30);
        [s appendAttributedString:[NSAttributedString attributedStringWithAttachment:face]];
        [s appendAttributedString:[[[NSAttributedString alloc] initWithString:@" "] autorelease]];
    }
    [s appendAttributedString:[[[NSAttributedString alloc] initWithString:[name stringByAppendingString:@"\n"]
        attributes:@{NSFontAttributeName: [NSFont boldSystemFontOfSize:12], NSForegroundColorAttributeName: nameColor}] autorelease]];
    [s appendAttributedString:[[[NSAttributedString alloc] initWithString:text
        attributes:@{NSFontAttributeName: [NSFont systemFontOfSize:14], NSForegroundColorAttributeName: [NSColor labelColor]}] autorelease]];
    [transcript.textStorage appendAttributedString:s];
    [transcript scrollToEndOfDocument:nil];
}

- (void)appendText:(NSString*)text {
    NSAttributedString* s = [[[NSAttributedString alloc] initWithString:text
        attributes:@{NSFontAttributeName: [NSFont systemFontOfSize:14], NSForegroundColorAttributeName: [NSColor labelColor]}] autorelease];
    [transcript.textStorage appendAttributedString:s];
    [transcript scrollToEndOfDocument:nil];
}

- (void)appendStatus:(NSString*)text {   // small grey line, e.g. "checking your inbox…"
    NSAttributedString* s = [[[NSAttributedString alloc] initWithString:[NSString stringWithFormat:@"\n%@", text]
        attributes:@{NSFontAttributeName: [NSFont systemFontOfSize:12], NSForegroundColorAttributeName: [NSColor secondaryLabelColor]}] autorelease];
    [transcript.textStorage appendAttributedString:s];
    [transcript scrollToEndOfDocument:nil];
}

- (void)send:(id)sender {
    NSString* text = [input.stringValue stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (text.length == 0 || busy) return;
    input.stringValue = @"";
    [self sendText:text];
}

- (void)sendText:(NSString*)text {
    if (busy) return;
    [self appendName:@"You" text:text mine:YES];
    NSString* memoryAnswer = handleMemoryCommand(text);
    if (memoryAnswer) {               // remember / forget: done right here, nothing goes to the model
        [self appendName:@"Pompom" text:memoryAnswer mine:NO];
        return;
    }
    busy = YES;
    toolRounds = 0;
    [self appendName:@"Pompom" text:@"" mine:NO];
    headerShown = YES;
    if (lessonSlides) {               // a lesson is open: Pompom the tutor answers
        [tutorHistory addObject:@{@"role": @"user", @"content": text}];
        [self askTutor];
        return;
    }
    [history addObject:@{@"role": @"user", @"content": text}];
    [self askModel];
}

// ---- Moodle ----
- (void)moodleMenu:(id)sender {
    if (busy) return;
    NSMenu* menu = [[[NSMenu alloc] init] autorelease];
    menu.autoenablesItems = NO;
    auto add = ^(NSString* title, SEL action) {
        NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:@""] autorelease];
        item.target = self;
        [menu addItem:item];
    };
    if (moodleConnected()) {
        add(@"📅 מה צריך להגיש?", @selector(moodleDeadlines:));
        add(@"📥 הורד מצגות חדשות", @selector(moodleSlides:));
        [menu addItem:[NSMenuItem separatorItem]];
        add(@"התנתקות מ-Moodle", @selector(moodleLogout:));
    } else {
        add(@"🔑 התחברות עם מפתח גישה (בלי חלון)…", @selector(moodleKey:));
        add(@"🌐 התחברות דרך דף המכללה…", @selector(moodleLogin:));
    }
    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0, NSHeight(moodleButton.bounds) + 4) inView:moodleButton];
}

- (void)moodleSay:(NSString*)text {
    busy = NO;
    g_chatState = 0;
    [self appendName:@"Pompom" text:text mine:NO];
}

- (void)moodleLogin:(id)sender {
    moodleLogin(^(BOOL ok, NSString* message) { [self moodleSay:message]; });
}

- (void)moodleKey:(id)sender {
    moodleLoginWithKey(^(BOOL ok, NSString* message) { [self moodleSay:message]; });
}

- (void)moodleLogout:(id)sender {
    moodleLogout();
    [self moodleSay:@"התנתקתי מ-Moodle ומחקתי את מפתח הגישה מה-Keychain."];
}

- (void)moodleDeadlines:(id)sender {
    busy = YES;
    g_chatState = 1;
    [self appendStatus:@"📅 בודק ב-Moodle…"];
    moodleDeadlines(^(NSString* text) { [self moodleSay:text]; });
}

- (void)moodleSlides:(id)sender {
    busy = YES;
    g_chatState = 1;
    [self appendStatus:@"📥 מחפש מצגות חדשות ב-Moodle…"];
    moodleDownloadSlides(^(NSString* status) { [self appendStatus:status]; },
                         ^(NSString* text) { [self moodleSay:text]; });
}

// ---- tutor mode ----
- (NSString*)labelFor:(NSInteger)i {
    return [NSString stringWithFormat:lessonIsSlides ? @"שקופית %ld" : @"חלק %ld", (long)(i + 1)];
}

- (void)attach:(id)sender {
    if (busy) return;
    NSOpenPanel* open = [NSOpenPanel openPanel];
    open.allowedFileTypes = @[@"pptx", @"pdf", @"docx", @"txt", @"md"];
    open.allowsMultipleSelection = NO;
    open.message = @"בחר מצגת או קובץ ללמידה";
    if ([[NSFileManager defaultManager] fileExistsAtPath:moodleFolder()])   // start in the slides downloaded from Moodle
        open.directoryURL = [NSURL fileURLWithPath:moodleFolder()];
    [NSApp activateIgnoringOtherApps:YES];
    if ([open runModal] != NSModalResponseOK || !open.URL) return;
    NSString* path = open.URL.path;
    busy = YES;
    [self appendStatus:[NSString stringWithFormat:@"📖 קורא את %@…", path.lastPathComponent]];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSArray* slides = readLessonFile(path);
        dispatch_async(dispatch_get_main_queue(), ^{
            self->busy = NO;
            NSUInteger chars = 0;
            for (NSString* s in slides) chars += s.length;
            if (slides.count == 0 || chars == 0) {
                [self appendName:@"Pompom" text:@"לא הצלחתי למצוא טקסט בקובץ הזה 😕 אם זו מצגת של תמונות סרוקות, אני עוד לא יודע לקרוא אותה." mine:NO];
                return;
            }
            [self->lessonSlides release];
            self->lessonSlides = [slides retain];
            [self->lessonName release];
            self->lessonName = [path.lastPathComponent.stringByDeletingPathExtension copy];
            NSString* ext = path.pathExtension.lowercaseString;
            self->lessonIsSlides = [ext isEqualToString:@"pptx"] || [ext isEqualToString:@"pdf"];
            self->lessonPos = 0;
            self->pendingPos = -1;
            [self->tutorHistory removeAllObjects];
            self->panel.title = [NSString stringWithFormat:@"Pompom · %@", self->lessonName];
            self->nextButton.title = @"▶ התחל";
            self->nextButton.hidden = NO;
            NSRect f = self->input.frame;
            f.size.width = NSMinX(self->nextButton.frame) - 6 - f.origin.x;
            self->input.frame = f;
            [self appendName:@"Pompom" text:[NSString stringWithFormat:
                @"קראתי את \"%@\" (%lu %@) 🎓\nלחץ ▶ ואני אלמד אותך את החומר חלק אחרי חלק, או שאל אותי כל שאלה עליו. "
                 "אפשר גם לבקש סיכום, שאלות תרגול למבחן, או הסבר על שקופית מסוימת.",
                self->lessonName, (unsigned long)slides.count, self->lessonIsSlides ? @"שקופיות" : @"חלקים"] mine:NO];
        });
    });
}

- (void)teachNext:(id)sender {
    if (busy || !lessonSlides) return;
    NSInteger n = (NSInteger)lessonSlides.count;
    if (lessonPos >= n) {
        [self sendText:@"סיימנו את כל החומר! תעשה לי חזרה קצרה על הנושאים הכי חשובים, ואז 5 שאלות לבדיקה."];
        return;
    }
    // up to 3 slides, or less if they're long
    NSInteger from = lessonPos, to = lessonPos;
    NSUInteger len = [lessonSlides[from] length];
    while (to + 1 < n && to - from < 2 && len + [lessonSlides[to + 1] length] < 4000) len += [lessonSlides[++to] length];
    NSString* what = from == to ? [self labelFor:from]
        : [NSString stringWithFormat:@"%@ עד %ld", [self labelFor:from], (long)(to + 1)];
    focusSlide = from;
    pendingPos = to + 1;
    [self sendText:[NSString stringWithFormat:@"%@ תלמד אותי את %@.", from == 0 ? @"בוא נתחיל!" : @"ממשיכים.", what]];
}

// The slides the model gets with each question. Long files: the part around where we are now.
- (NSString*)lessonMaterial {
    NSInteger n = (NSInteger)lessonSlides.count;
    NSInteger start = MAX(0, MIN(focusSlide, n - 1) - 1);
    NSMutableString* m = [NSMutableString string];
    NSInteger i = start;
    for (; i < n; ++i) {
        NSString* block = [NSString stringWithFormat:@"=== %@ ===\n%@\n\n", [self labelFor:i], lessonSlides[i]];
        if (m.length + block.length > TUTOR_MATERIAL_CHARS && m.length) break;
        [m appendString:block];
    }
    NSString* note = (start > 0 || i < n)
        ? [NSString stringWithFormat:@"(The file has %ld parts; only %@ to %ld are shown here. If Guy asks about another part, tell him to ask about it by its number.)\n\n",
              (long)n, [self labelFor:start], (long)i]
        : @"";
    return [NSString stringWithFormat:@"Course file: %@\n%@<material>\n%@</material>", lessonName, note, m];
}

- (void)askTutor {
    // if the question names a slide number ("שקופית 12", "slide 12"), show the model that part of the file
    NSString* q = [tutorHistory.lastObject objectForKey:@"content"];
    NSRegularExpression* re = [NSRegularExpression regularExpressionWithPattern:@"(?:שקופית|שקופיות|עמוד|חלק|slide|page)\\s*(\\d+)"
                                                                        options:NSRegularExpressionCaseInsensitive error:nil];
    NSTextCheckingResult* m = [re firstMatchInString:q options:0 range:NSMakeRange(0, q.length)];
    if (m) focusSlide = [[q substringWithRange:[m rangeAtIndex:1]] integerValue] - 1;
    else if (pendingPos < 0) focusSlide = MAX(0, lessonPos - 1);

    NSMutableArray* messages = [NSMutableArray arrayWithObject:@{@"role": @"system",
        @"content": [NSString stringWithFormat:@"%@%@\n%@", TUTOR_RULES, memoryPrompt(), [self lessonMaterial]]}];
    trimHistory(tutorHistory, MAX_HISTORY);
    NSUInteger keep = MIN((NSUInteger)8, tutorHistory.count);   // the last few turns of the lesson
    [messages addObjectsFromArray:[tutorHistory subarrayWithRange:NSMakeRange(tutorHistory.count - keep, keep)]];
    NSDictionary* body = @{@"model": MODEL, @"messages": messages, @"stream": @YES, @"think": @NO, @"keep_alive": @"30m",
                           @"options": @{@"num_ctx": @(TUTOR_CONTEXT)}};
    NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:OLLAMA_CHAT_URL]];
    request.HTTPMethod = @"POST";
    [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    request.HTTPBody = [NSJSONSerialization dataWithJSONObject:body options:0 error:nil];

    tutorRequest = YES;
    inThink = NO;
    [reply setString:@""];
    [pending setLength:0];
    [toolCalls removeAllObjects];
    g_chatState = 1;   // thinking...
    [[session dataTaskWithRequest:request] resume];
}

// Keep only the recent part of a conversation, so a long session doesn't grow Pompom's memory forever.
// It always starts again at one of Guy's messages (never in the middle of a tool call and its answer).
static void trimHistory(NSMutableArray* h, NSUInteger maxCount) {
    if (h.count <= maxCount) return;
    NSUInteger cut = h.count - maxCount;
    while (cut < h.count && ![[h[cut] objectForKey:@"role"] isEqual:@"user"]) ++cut;
    [h removeObjectsInRange:NSMakeRange(0, MIN(cut, h.count - 1))];
}

// One request to the local model. Streaming = the answer arrives word by word.
- (void)askModel {
    trimHistory(history, MAX_HISTORY);
    NSMutableArray* messages = [NSMutableArray arrayWithObject:@{@"role": @"system",
        @"content": [PERSONALITY stringByAppendingString:memoryPrompt()]}];
    [messages addObjectsFromArray:history];
    NSMutableDictionary* body = [NSMutableDictionary dictionaryWithDictionary:
        @{@"model": MODEL, @"messages": messages, @"stream": @YES, @"think": @NO, @"keep_alive": @"30m"}];
    if (!noTools) body[@"tools"] = toolDefinitions();
    NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:OLLAMA_CHAT_URL]];
    request.HTTPMethod = @"POST";
    [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    request.HTTPBody = [NSJSONSerialization dataWithJSONObject:body options:0 error:nil];

    tutorRequest = NO;
    inThink = NO;
    [reply setString:@""];
    [pending setLength:0];
    [toolCalls removeAllObjects];
    g_chatState = 1;   // thinking...
    [[session dataTaskWithRequest:request] resume];
}

- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)task didReceiveData:(NSData*)data {
    [pending appendData:data];
    if (pending.length > 16 * 1024 * 1024) { [pending setLength:0]; return; }   // a broken stream can't grow forever
    while (true) {
        NSRange nl = [pending rangeOfData:[NSData dataWithBytes:"\n" length:1] options:0 range:NSMakeRange(0, pending.length)];
        if (nl.location == NSNotFound) break;
        NSData* line = [pending subdataWithRange:NSMakeRange(0, nl.location)];
        [pending replaceBytesInRange:NSMakeRange(0, nl.location + 1) withBytes:NULL length:0];
        NSDictionary* json = [NSJSONSerialization JSONObjectWithData:line options:0 error:nil];
        if (![json isKindOfClass:[NSDictionary class]]) continue;
        if ([json[@"error"] isKindOfClass:[NSString class]]) { [modelError release]; modelError = [json[@"error"] copy]; continue; }
        NSDictionary* message = json[@"message"];
        NSString* piece = message[@"content"];
        if ([piece isKindOfClass:[NSString class]] && piece.length > 0) [self showPiece:piece];
        NSArray* calls = message[@"tool_calls"];
        if ([calls isKindOfClass:[NSArray class]]) [toolCalls addObjectsFromArray:calls];
        if ([json[@"done"] boolValue]) [self answerDone];
    }
}

- (void)showPiece:(NSString*)piece {
    NSMutableString* visible = [NSMutableString string];
    NSString* rest = piece;
    while (rest.length > 0) {
        if (inThink) {
            NSRange end = [rest rangeOfString:@"</think>"];
            if (end.location == NSNotFound) return;
            inThink = NO;
            rest = [rest substringFromIndex:NSMaxRange(end)];
        } else {
            NSRange start = [rest rangeOfString:@"<think>"];
            if (start.location == NSNotFound) { [visible appendString:rest]; break; }
            [visible appendString:[rest substringToIndex:start.location]];
            inThink = YES;
            rest = [rest substringFromIndex:NSMaxRange(start)];
        }
    }
    // The small local model sometimes slips in Arabic or Chinese words while writing Hebrew: drop them
    [visible replaceOccurrencesOfString:@"[\\x{0600}-\\x{06FF}\\x{0750}-\\x{077F}\\x{08A0}-\\x{08FF}\\x{FB50}-\\x{FDFF}\\x{FE70}-\\x{FEFF}\\x{3000}-\\x{303F}\\x{3400}-\\x{4DBF}\\x{4E00}-\\x{9FFF}\\x{FF00}-\\x{FFEF}]+"
                             withString:@"" options:NSRegularExpressionSearch range:NSMakeRange(0, visible.length)];
    if (reply.length == 0)
        visible = [[[visible stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] mutableCopy] autorelease];
    if (visible.length == 0) return;
    if (!headerShown) { [self appendName:@"Pompom" text:@"" mine:NO]; headerShown = YES; }
    [reply appendString:visible];
    [self appendText:visible];
    g_chatState = 2;   // talking!
}

// The model finished this answer. Either it's done talking, or it asked to use tools.
- (void)answerDone {
    if (!busy) return;
    if (tutorRequest) {               // a lesson answer: no tools, it goes into the lesson's history
        busy = NO;
        g_chatState = 0;
        if (reply.length > 0) {
            [tutorHistory addObject:@{@"role": @"assistant", @"content": [[reply copy] autorelease]}];
            if (pendingPos >= 0) lessonPos = MAX(lessonPos, pendingPos);
        }
        pendingPos = -1;
        nextButton.title = lessonPos >= (NSInteger)lessonSlides.count ? @"▶ חזרה" : @"▶ הבא";
        return;
    }
    if (toolCalls.count > 0 && toolRounds < MAX_TOOL_ROUNDS) {
        ++toolRounds;
        NSArray* calls = [[toolCalls copy] autorelease];
        [history addObject:@{@"role": @"assistant", @"content": [[reply copy] autorelease], @"tool_calls": calls}];
        for (NSDictionary* call in calls) [self appendStatus:toolStatus(call[@"function"][@"name"])];
        g_chatState = 1;
        // Run the tools in the background (Mail can take a moment), then let the model continue
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            NSMutableArray* results = [NSMutableArray array];
            for (NSDictionary* call in calls) {
                NSString* name = call[@"function"][@"name"];
                NSDictionary* args = call[@"function"][@"arguments"];
                if (![args isKindOfClass:[NSDictionary class]]) args = @{};
                NSString* result = runTool(name, args);
                [results addObject:@{@"role": @"tool", @"tool_name": name ?: @"", @"content": result}];
            }
            dispatch_async(dispatch_get_main_queue(), ^{
                [self->history addObjectsFromArray:results];
                self->headerShown = NO;
                [self askModel];
            });
        });
        return;
    }
    busy = NO;
    g_chatState = 0;
    if (reply.length > 0) [history addObject:@{@"role": @"assistant", @"content": [[reply copy] autorelease]}];
}

- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)task didCompleteWithError:(NSError*)error {
    // Ollama said no (e.g. the new brain isn't installed yet, or it can't use tools): adjust and ask again
    if (!error && busy && pending.length > 0) {
        NSDictionary* json = [NSJSONSerialization JSONObjectWithData:pending options:0 error:nil];
        if ([json isKindOfClass:[NSDictionary class]] && [json[@"error"] isKindOfClass:[NSString class]]) {
            [modelError release]; modelError = [json[@"error"] copy];
        }
        [pending setLength:0];
    }
    if (!error && busy && modelError) {
        NSString* e = [[modelError autorelease] lowercaseString];
        modelError = nil;
        if ([e containsString:@"not found"] && ![MODEL isEqualToString:FALLBACK_MODEL]) {
            MODEL = FALLBACK_MODEL;
            if (tutorRequest) [self askTutor]; else [self askModel];
            return;
        }
        if ([e containsString:@"tools"] && !noTools && !tutorRequest) {
            noTools = YES;
            [self askModel];
            return;
        }
        error = [NSError errorWithDomain:@"Ollama" code:1 userInfo:nil];
    }
    if (error && busy) {
        [self appendText:@"(I can't reach my brain right now — is Ollama running? 🦙)"];
        if (tutorRequest) { pendingPos = -1; if (tutorHistory.count) [tutorHistory removeLastObject]; }
        busy = NO;
        g_chatState = 0;
    }
}
@end

static PompomChat* g_chat = nil;

namespace desktop {

// When the file picker (📎) closed, AppKit thought Pompom's last window was gone and quit the app
// (SFML's app delegate says "quit after the last window closes"). Pompom lives in the Dock, so it keeps running.
static BOOL keepRunningImp(id, SEL, id) { return NO; }

void openChat() {
    if (!g_chat) {
        id delegate = [NSApp delegate];
        if (delegate) {
            std::string types = std::string(@encode(BOOL)) + "@:@";
            class_replaceMethod([delegate class], @selector(applicationShouldTerminateAfterLastWindowClosed:),
                                (IMP)keepRunningImp, types.c_str());
            [NSApp setDelegate:nil];
            [NSApp setDelegate:delegate];
        }
        g_chat = [[PompomChat alloc] init];
    }
    [g_chat show];
}

int chatState() { return g_chatState.load(); }

// The Hebrew brain (DictaLM) isn't on this Mac yet? Ask the local Ollama to download it, in the background.
// Until it's ready Pompom keeps answering with qwen3:8b. Only the model name goes out (to Ollama's model library).
void ensureBrain() {
    NSURLSessionConfiguration* config = [NSURLSessionConfiguration ephemeralSessionConfiguration];
    config.timeoutIntervalForRequest = 600;       // the download reports progress, so this is the idle limit
    config.timeoutIntervalForResource = 4 * 3600;
    NSURLSession* s = [NSURLSession sessionWithConfiguration:config];
    NSURL* tagsURL = [NSURL URLWithString:@"http://127.0.0.1:11434/api/tags"];
    [[s dataTaskWithURL:tagsURL completionHandler:^(NSData* data, NSURLResponse*, NSError* error) {
        if (error || !data) { [s finishTasksAndInvalidate]; return; }   // Ollama isn't running - try again next launch
        NSDictionary* tags = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        NSArray* models = [tags isKindOfClass:[NSDictionary class]] ? tags[@"models"] : nil;
        if ([models isKindOfClass:[NSArray class]])
            for (NSDictionary* m in models)
                if ([m isKindOfClass:[NSDictionary class]] && [m[@"name"] isEqual:MAIN_MODEL]) {   // already here
                    [s finishTasksAndInvalidate];
                    return;
                }
        NSMutableURLRequest* pull = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:@"http://127.0.0.1:11434/api/pull"]];
        pull.HTTPMethod = @"POST";
        [pull setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
        pull.HTTPBody = [NSJSONSerialization dataWithJSONObject:@{@"model": MAIN_MODEL, @"stream": @YES} options:0 error:nil];
        [[s dataTaskWithRequest:pull completionHandler:^(NSData* body, NSURLResponse*, NSError* pullError) {
            NSString* text = body ? [[[NSString alloc] initWithData:body encoding:NSUTF8StringEncoding] autorelease] : @"";
            if (!pullError && [text containsString:@"\"success\""])
                dispatch_async(dispatch_get_main_queue(), ^{ MODEL = MAIN_MODEL; });
        }] resume];
        [s finishTasksAndInvalidate];   // the session goes away by itself after the download
    }] resume];
}

void setChatFace(const sf::Image& image) {
    @autoreleasepool {
        sf::Vector2u size = image.getSize();
        NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:size.x pixelsHigh:size.y
            bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
            bytesPerRow:size.x * 4 bitsPerPixel:32];
        std::memcpy([rep bitmapData], image.getPixelsPtr(), size.x * size.y * 4);
        NSImage* face = [[NSImage alloc] initWithSize:NSMakeSize(size.x, size.y)];
        [face addRepresentation:rep];
        [rep release];
        [g_face release];
        g_face = face;
    }
}

void openClaude() {
    NSWorkspace* ws = [NSWorkspace sharedWorkspace];
    NSURL* app = [ws URLForApplicationWithBundleIdentifier:@"com.anthropic.claudefordesktop"];
    if (app) {
        NSWorkspaceOpenConfiguration* config = [NSWorkspaceOpenConfiguration configuration];
        config.activates = YES;
        [ws openApplicationAtURL:app configuration:config completionHandler:nil];
    } else {
        [ws openURL:[NSURL URLWithString:@"https://claude.ai/new"]];
    }
}

bool chatVisible() { return g_chat && g_chat->panel.isVisible; }

} // namespace desktop
