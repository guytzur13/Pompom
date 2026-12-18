#pragma once
#include <SFML/Graphics.hpp>
#include "Pet.h"
#include "Sounds.h"

// Pompom's home. Two options:
//  - in the Dock: the Dock icon IS Pompom, animated live (click it to wake it up)
//  - on the desktop: an invisible window where only the pet shows, and you can drag it anywhere
class App {
public:
    App();
    void run();

private:
    void handleEvents();
    void update(float dt);
    void render();
    void drawHungerBar();
    void drawShadow(sf::RenderTarget& target);
    void renderDockIcon();
    void updateChatFace();       // a picture of Pompom's face for the chat window
    void openChat();             // wake up (and wave) + open the local chat
    void openClaude();           // wake up (and wave) + open Claude, Pompom's big brain
    void setHome(bool inDock);   // move Pompom between the Dock and the desktop
    void loadState();            // remembers hunger, look, home and sound between runs (~/.pompom)
    void saveState();
    void checkNightTime();       // sleepy at night

    sf::RenderWindow m_window;
    Pet m_pet;
    Sounds m_sounds;
    float m_saveTimer = 0.f;
    float m_clockTimer = 0.f;

    // Dragging the window with the mouse
    // Living in the Dock: the icon is redrawn from this canvas a few times a second
#ifdef __APPLE__
    bool m_inDock = true;
#else
    bool m_inDock = false;
#endif
    sf::RenderTexture m_dockCanvas;
    float m_dockTimer = 0.f;
    sf::RenderTexture m_faceCanvas;
    float m_faceTimer = 0.f;

    bool m_mouseDown = false;
    bool m_hovered = false;       // mouse is over Pompom
    bool m_interactive = false;   // window currently catches clicks (otherwise they pass through)
    bool m_dragging = false;
    sf::Vector2i m_pressScreenPos;
    sf::Vector2i m_pressWindowPos;

    // What a drag does: a quick drag spins Pompom around; press-and-hold first, then drag, moves the window
    enum class DragMode { Undecided, Rotate, Move };
    DragMode m_dragMode = DragMode::Undecided;
    sf::Clock m_pressClock;
    int m_lastDragX = 0;
    sf::Clock m_dragClock;
    float m_rotateSpeed = 0.f;   // radians per second, measured while dragging (for the "throw" when you let go)
};
