// Non-macOS builds: the desktop features are macOS-only, so these do nothing
// (Pompom still runs, just in a normal borderless window).
#include "Desktop.h"

namespace desktop {
void makeWindowTransparent(sf::RenderWindow&) {}
void setClickThrough(sf::RenderWindow&, bool) {}
void setupDock() {}
void setSoundMenuState(bool) {}
void setDockMode(bool) {}
void setDockIcon(const sf::Image&) {}
DockEvent nextDockEvent() { return DockEvent::None; }
void stepAside() {}
void openChat() {}
bool chatVisible() { return false; }
int chatState() { return 0; }
void setChatFace(const sf::Image&) {}
void openClaude() {}
void ensureBrain() {}
void startMoodleWatch() {}
void enableStartAtLogin() {}
void becomeSingleInstance() {}
sf::Vector2i cornerPosition(sf::Vector2u windowSize, sf::Vector2i inset) {
    auto mode = sf::VideoMode::getDesktopMode();
    return {static_cast<int>(mode.width) - static_cast<int>(windowSize.x) + inset.x,
            static_cast<int>(mode.height) - static_cast<int>(windowSize.y) - 60 + inset.y};
}
}
