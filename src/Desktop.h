#pragma once
#include <SFML/Graphics.hpp>

// Everything that makes Pompom live "on the desktop" instead of in a normal window.
// The macOS parts are in Desktop_mac.mm (Objective-C++); other systems get the no-op versions in Desktop_other.cpp.
namespace desktop {

// Transparent window: only the pet is visible. Also keeps it above other windows and on every desktop Space.
void makeWindowTransparent(sf::RenderWindow& window);

// true = mouse clicks pass through the window to whatever is behind it (used when the mouse isn't on the pet)
void setClickThrough(sf::RenderWindow& window, bool through);

// ---- Living in the Dock ----
// Things that happen to the Dock icon. Clicks and menu choices are queued; the app reads them every frame.
enum class DockEvent { None = 0, Click = 1, Feed = 2, ToggleLook = 3, ToggleHome = 4, ToggleSound = 5, OpenChat = 6 };
// Tell the Dock menu whether sound is on (so it can say "mute" or "unmute")
void setSoundMenuState(bool soundOn);

// Hook up the Dock: clicking the icon, and the menu you get with a right-click on it
void setupDock();
// true = Pompom lives in the Dock (animated icon), false = on the desktop (no Dock icon at all)
void setDockMode(bool inDock);
// Replace the Dock icon with this picture (we redraw it several times a second = animation)
void setDockIcon(const sf::Image& image);
// Next queued Dock event, or DockEvent::None
DockEvent nextDockEvent();
// Give the keyboard/mouse focus back to the app you were using before you clicked the Dock icon
void stepAside();

// Start Pompom automatically when you log in (writes a small launchd file in ~/Library/LaunchAgents)
void enableStartAtLogin();

// Top-left window position (in screen points) that puts a window of this size in the bottom-right corner,
// just above the Dock. `inset` pushes it further into the corner (the window has empty margins around the pet).
sf::Vector2i cornerPosition(sf::Vector2u windowSize, sf::Vector2i inset);

// Only one Pompom at a time: if another copy is running, it is closed and this one takes over
void becomeSingleInstance();

// ---- Pompom's brain (Chat_mac.mm) ----
// A chat window that talks to a local AI model in Ollama, on this computer only (127.0.0.1).
void openChat();
bool chatVisible();
int chatState();
// The picture of Pompom's face shown next to each of its answers in the chat
void setChatFace(const sf::Image& image);
// Opens the Claude app (or claude.ai if the app isn't installed): Pompom's big brain, with the "pompom" skill
void openClaude();

// ---- Moodle (Moodle_mac.mm) ----
// Checks Moodle every few hours and shows the number of deadlines in the next 48 hours on the Dock icon
void ensureBrain();        // download Pompom's Hebrew brain once, in the background (local Ollama)
void startMoodleWatch();   // 0 = idle, 1 = thinking (waiting for the first word), 2 = talking (words arriving)

} // namespace desktop
