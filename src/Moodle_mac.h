// Pompom <-> Moodle (macOS, Objective-C). See Moodle_mac.mm for the privacy rules and the allowlist.
#pragma once
#import <Foundation/Foundation.h>

BOOL moodleConnected();
// Opens the college's own Moodle login page in a private window. Pompom never sees the password.
void moodleLogin(void (^done)(BOOL ok, NSString* message));
// Paste a key from Moodle's "Security keys" page: no login window, Pompom then works in the background
void moodleLoginWithKey(void (^done)(BOOL ok, NSString* message));
void moodleLogout();
// Upcoming assignments / deadlines, as text for the chat
void moodleDeadlines(void (^done)(NSString* text));
// Downloads new slides (PDF, PowerPoint, Word) from your current courses into moodleFolder()
void moodleDownloadSlides(void (^progress)(NSString* status), void (^done)(NSString* text));
NSString* moodleFolder();
// Updates the number on the Dock icon: deadlines in the next 48 hours
void moodleRefreshBadge();
