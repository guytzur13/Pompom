#include "App.h"
#include "Desktop.h"
#include "Draw.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>

namespace {
// Everything is drawn on a 300x300 "canvas", then shrunk by SCALE to the real window size.
// Want Pompom bigger or smaller? Just change SCALE (1.0 = original size).
const float SCALE = 0.5f;
const unsigned DOCK_ICON_SIZE = 512;
const unsigned WIDTH = 300;
const unsigned HEIGHT = 300;
const float GROUND_Y = 230.f;   // where Pompom's feet touch the "floor"
}

// Anti-aliasing (MSAA): smooth edges on everything drawn with shapes. Ask for 8x, but never more than this Mac supports.
sf::ContextSettings smoothEdges(unsigned maxLevel) {
    sf::ContextSettings settings;
    settings.antialiasingLevel = std::min(8u, maxLevel);
    return settings;
}

App::App()
    : m_window(sf::VideoMode(static_cast<unsigned>(WIDTH * SCALE), static_cast<unsigned>(HEIGHT * SCALE)),
               "Pompom", sf::Style::None, smoothEdges(8)),
      m_pet({WIDTH / 2.f, GROUND_Y - 70.f}, ASSETS_DIR) {
    m_window.setFramerateLimit(60);
    m_window.setView(sf::View(sf::FloatRect(0.f, 0.f, WIDTH, HEIGHT)));   // draw at 300x300, shown at SCALE

    // See-through window for desktop mode, Dock hooks for Dock mode, and start by itself at login
    desktop::makeWindowTransparent(m_window);
    desktop::setClickThrough(m_window, true);
    desktop::setupDock();
    desktop::ensureBrain();        // gets the Hebrew brain (DictaLM) once if it is missing
    desktop::startMoodleWatch();   // number of upcoming deadlines on the Dock icon (only once you log in to Moodle)
    desktop::enableStartAtLogin();
    // Dock icon canvas: 512x512 - sharp even when the Dock magnifies it on a Retina screen
    m_dockCanvas.create(DOCK_ICON_SIZE, DOCK_ICON_SIZE, smoothEdges(sf::RenderTexture::getMaximumAntialiasingLevel()));
    m_faceCanvas.create(160, 160, smoothEdges(sf::RenderTexture::getMaximumAntialiasingLevel()));

    // Bottom-right corner of the screen, right above the Dock.
    // The window has empty space around Pompom, so we push it a bit past the corner to sit snug.
    sf::Vector2i inset(static_cast<int>(50 * SCALE), static_cast<int>((HEIGHT - 275) * SCALE));
    m_window.setPosition(desktop::cornerPosition(m_window.getSize(), inset));

    loadState();
    setHome(m_inDock);
    checkNightTime();
}

// ---------------------------------------------------------------- memory between runs

static std::string statePath() {
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.pompom";
}

void App::loadState() {
    std::ifstream in(statePath());
    if (!in) return;
    std::string key;
    double savedAt = 0, hunger = -1;
    std::string style, home, sound;
    while (in >> key) {
        if (key == "hunger") in >> hunger;
        else if (key == "saved_at") in >> savedAt;
        else if (key == "style") in >> style;
        else if (key == "home") in >> home;
        else if (key == "sound") in >> sound;
    }
    if (hunger >= 0.0) {
        // While you were away it got a bit hungry - slowly, and never down to starving
        double awaySeconds = std::max(0.0, static_cast<double>(std::time(nullptr)) - savedAt);
        double h = hunger - awaySeconds / 150.0 * 0.15;
        m_pet.setHunger(static_cast<float>(std::clamp(h, 0.2, 1.0)));
    }
    if (style == "plush") m_pet.setStyle(Style::Plush);
#ifdef __APPLE__
    if (home == "desktop") m_inDock = false;
#endif
    m_sounds.setEnabled(sound != "off");
    desktop::setSoundMenuState(m_sounds.isEnabled());
}

void App::saveState() {
    std::ofstream out(statePath());
    out << "hunger " << m_pet.getHunger() << "\n"
        << "saved_at " << static_cast<long long>(std::time(nullptr)) << "\n"
        << "style " << (m_pet.getStyle() == Style::Plush ? "plush" : "robot") << "\n"
        << "home " << (m_inDock ? "dock" : "desktop") << "\n"
        << "sound " << (m_sounds.isEnabled() ? "on" : "off") << "\n";
}

void App::checkNightTime() {
    // Between 23:00 and 07:00 it gets sleepy much faster
    std::time_t now = std::time(nullptr);
    std::tm local = *std::localtime(&now);
    bool night = local.tm_hour >= 23 || local.tm_hour < 7;
    m_pet.setSleepAfter(night ? 10.f : 25.f);
}

void App::setHome(bool inDock) {
    m_inDock = inDock;
    // 3D resolution: the Dock icon is big and sharp (512px), the desktop window is small
    m_pet.setRenderDetail(inDock ? 4.f : 2.f);
    desktop::setDockMode(inDock);
    m_window.setVisible(!inDock);
    m_dockTimer = 1.f;   // redraw the Dock icon right away
}

void App::run() {
    sf::Clock clock;
    while (m_window.isOpen()) {
        float dt = std::min(clock.restart().asSeconds(), 0.05f);
        handleEvents();
        update(dt);
        render();
        if (m_inDock) sf::sleep(sf::milliseconds(16));   // no visible window to pace the loop, so rest a bit
    }
    saveState();
}

void App::handleEvents() {
    sf::Event event;
    while (m_window.pollEvent(event)) {
        switch (event.type) {
        case sf::Event::Closed:
            m_window.close();
            break;

        case sf::Event::KeyPressed:
            if (event.key.code == sf::Keyboard::Escape || event.key.code == sf::Keyboard::Q) m_window.close();
            if (event.key.code == sf::Keyboard::F) m_pet.feed();
            if (event.key.code == sf::Keyboard::Space) m_pet.pet();
            if (event.key.code == sf::Keyboard::L) m_pet.toggleStyle();   // robot <-> plush
            if (event.key.code == sf::Keyboard::C) openChat();             // chat
            if (event.key.code == sf::Keyboard::D) setHome(true);         // back into the Dock
            if (event.key.code == sf::Keyboard::S) {                       // sound on/off
                m_sounds.setEnabled(!m_sounds.isEnabled());
                desktop::setSoundMenuState(m_sounds.isEnabled());
            }
            break;

        case sf::Event::MouseButtonPressed:
            if (event.mouseButton.button == sf::Mouse::Left) {
                m_mouseDown = true;
                m_dragging = false;
                m_dragMode = DragMode::Undecided;
                m_pressScreenPos = sf::Mouse::getPosition();
                m_pressWindowPos = m_window.getPosition();
                m_pressClock.restart();
            } else if (event.mouseButton.button == sf::Mouse::Right) {
                m_pet.feed();
            }
            break;

        case sf::Event::MouseMoved:
            if (m_mouseDown) {
                sf::Vector2i now = sf::Mouse::getPosition();
                sf::Vector2i delta = now - m_pressScreenPos;
                if (!m_dragging && std::abs(delta.x) + std::abs(delta.y) > 4) {   // small moves still count as a click
                    m_dragging = true;
                    // Started moving right away -> rotate (3D robot only). Held still first -> move the window.
                    bool quick = m_pressClock.getElapsedTime().asSeconds() < 0.35f;
                    bool canRotate = m_pet.getStyle() == Style::Robot && m_pet.uses3D() && !m_pet.usesImages();
                    m_dragMode = (quick && canRotate) ? DragMode::Rotate : DragMode::Move;
                    m_lastDragX = now.x;
                    m_dragClock.restart();
                    m_rotateSpeed = 0.f;
                }
                if (m_dragMode == DragMode::Move) {
                    m_window.setPosition(m_pressWindowPos + delta);
                } else if (m_dragMode == DragMode::Rotate) {
                    float radians = (now.x - m_lastDragX) * 0.015f;
                    float dt = std::max(m_dragClock.restart().asSeconds(), 0.004f);
                    m_rotateSpeed = m_rotateSpeed * 0.6f + (radians / dt) * 0.4f;   // smoothed, for the throw
                    m_pet.rotateBy(radians);
                    m_lastDragX = now.x;
                }
            }
            break;

        case sf::Event::MouseButtonReleased:
            if (event.mouseButton.button == sf::Mouse::Left) {
                sf::Vector2f p = m_window.mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
                if (!m_dragging && m_pet.contains(p)) openChat();   // click Pompom = wave + chat
                if (m_dragMode == DragMode::Rotate) {
                    // Let go: keep spinning with the speed you threw it, if you were still moving
                    float sinceMove = m_dragClock.getElapsedTime().asSeconds();
                    m_pet.releaseRotation(sinceMove < 0.1f ? m_rotateSpeed : 0.f);
                }
                m_mouseDown = false;
                m_dragging = false;
                m_dragMode = DragMode::Undecided;
            }
            break;

        default:
            break;
        }
    }

    // Clicks and menu choices on the Dock icon
    for (auto e = desktop::nextDockEvent(); e != desktop::DockEvent::None; e = desktop::nextDockEvent()) {
        switch (e) {
        case desktop::DockEvent::Click:
            openChat();                          // wakes up, waves at you, and the chat opens
            break;
        case desktop::DockEvent::Feed:       m_pet.feed(); break;
        case desktop::DockEvent::OpenChat:
            openChat();
            break;
        case desktop::DockEvent::ToggleLook: m_pet.toggleStyle(); break;
        case desktop::DockEvent::ToggleHome: setHome(!m_inDock); break;
        case desktop::DockEvent::ToggleSound:
            m_sounds.setEnabled(!m_sounds.isEnabled());
            desktop::setSoundMenuState(m_sounds.isEnabled());
            break;
        default: break;
        }
    }
}

void App::update(float dt) {
    // Mouse position relative to this window (works even when the mouse is outside it)
    sf::Vector2i screenMouse = sf::Mouse::getPosition();
    sf::Vector2i local = screenMouse - m_window.getPosition();
    // Thinking / talking while it chats with you
    m_pet.setChatState(desktop::chatState());

    // Play any sounds Pompom wants to make
    SoundCue cue;
    while (m_pet.nextSound(cue)) m_sounds.play(cue);

    // Save every 30 seconds (in case the Mac shuts down), check the clock every minute
    m_saveTimer += dt;
    if (m_saveTimer > 30.f) { m_saveTimer = 0.f; saveState(); }
    m_clockTimer += dt;
    if (m_clockTimer > 60.f) { m_clockTimer = 0.f; checkNightTime(); }

    sf::Vector2f mouse = m_window.mapPixelToCoords(local);   // window points -> 300x300 canvas
    if (m_inDock) {
        mouse = {WIDTH / 2.f, GROUND_Y - 82.f};      // in the Dock: look straight ahead
        m_dockTimer += dt;
    }
    m_faceTimer += dt;
    m_pet.update(dt, mouse);

    // The window is invisible except for Pompom, so it only "catches" the mouse when the mouse is on Pompom.
    // Anywhere else, clicks go straight through to the desktop / apps behind it.
    m_hovered = m_pet.contains(mouse);
    bool interactive = m_hovered || m_mouseDown;
    if (interactive != m_interactive) {
        m_interactive = interactive;
        desktop::setClickThrough(m_window, !interactive);
    }
}

void App::openChat() {
    m_pet.pet();            // asleep -> wakes up and waves at you
    updateChatFace();
    desktop::openChat();
}

void App::openClaude() {
    m_pet.pet();            // asleep -> wakes up and waves at you
    desktop::openClaude();
}

void App::updateChatFace() {
    m_faceTimer = 0.f;
    // Frame Pompom's head: the top part of the 300x300 canvas
    m_faceCanvas.setView(sf::View({WIDTH / 2.f, 122.f}, {130.f, 130.f}));
    m_faceCanvas.clear(sf::Color::Transparent);
    m_pet.draw(m_faceCanvas);
    m_faceCanvas.display();
    desktop::setChatFace(m_faceCanvas.getTexture().copyToImage());
}

void App::render() {
    // While the chat is open, keep its picture of Pompom's face fresh (twice a second, only when awake)
    if (desktop::chatVisible() && m_faceTimer > 0.5f && m_pet.getMood() != Mood::Sleeping) updateChatFace();
    if (m_inDock) {
        renderDockIcon();
        return;
    }
    m_window.clear(sf::Color::Transparent);
    drawShadow(m_window);
    m_pet.draw(m_window);
    // The energy bar only shows when you hover over Pompom, or when it's hungry
    if (m_hovered || m_mouseDown || m_pet.getHunger() < 0.3f) drawHungerBar();
    m_window.display();
}

void App::drawShadow(sf::RenderTarget& target) {
    // The 3D robot casts its own real shadow on the floor
    if (m_pet.getStyle() == Style::Robot && m_pet.uses3D() && !m_pet.usesImages()) return;
    // Soft shadow under Pompom: shrinks when it jumps
    float shadow = std::max(0.4f, 1.f - m_pet.getJumpHeight() / 150.f);
    draw::circle(target, sf::RenderStates::Default, {WIDTH / 2.f, GROUND_Y + 2.f}, 60.f * shadow,
                 sf::Color(80, 60, 90, 60), {1.f, 0.22f});
}

void App::renderDockIcon() {
    // The Dock can't show 60 frames a second, so ~12 is plenty for breathing, blinking and waving
    if (m_dockTimer < 1.f / 12.f) return;
    m_dockTimer = 0.f;

    // Frame the pet: a 210x210 square of the 300x300 canvas, centered on Pompom
    m_dockCanvas.setView(sf::View({WIDTH / 2.f, 150.f}, {210.f, 210.f}));
    m_dockCanvas.clear(sf::Color::Transparent);
    drawShadow(m_dockCanvas);
    m_pet.draw(m_dockCanvas);
    m_dockCanvas.display();
    desktop::setDockIcon(m_dockCanvas.getTexture().copyToImage());
}

void App::drawHungerBar() {
    const float x = 100.f, y = 262.f, w = 120.f, hgt = 10.f;

    // Icon: a lightning bolt for the robot (energy), a cookie for the plush
    if (m_pet.getStyle() == Style::Robot && !m_pet.usesImages()) {
        draw::bolt(m_window, sf::RenderStates::Default, {86.f, y + hgt / 2}, 18.f, sf::Color(250, 200, 60));
    } else {
        draw::circle(m_window, sf::RenderStates::Default, {86.f, y + hgt / 2}, 8.f, sf::Color(215, 160, 90));
        draw::circle(m_window, sf::RenderStates::Default, {84.f, y + 3.f}, 2.f, sf::Color(90, 55, 30));
        draw::circle(m_window, sf::RenderStates::Default, {89.f, y + 7.f}, 2.f, sf::Color(90, 55, 30));
    }

    // Rounded bar: background, then the fill
    auto roundedBar = [&](float width, sf::Color color) {
        if (width < hgt) width = hgt;
        sf::RectangleShape mid({width - hgt, hgt});
        mid.setPosition(x + hgt / 2, y);
        mid.setFillColor(color);
        m_window.draw(mid);
        draw::circle(m_window, sf::RenderStates::Default, {x + hgt / 2, y + hgt / 2}, hgt / 2, color);
        draw::circle(m_window, sf::RenderStates::Default, {x + width - hgt / 2, y + hgt / 2}, hgt / 2, color);
    };
    roundedBar(w + 4.f, sf::Color(40, 44, 56, 170));   // dark outline, readable on any wallpaper
    roundedBar(w, sf::Color(255, 255, 255, 170));

    float hunger = m_pet.getHunger();
    sf::Color fill = hunger > 0.5f ? sf::Color(120, 200, 140)
                   : hunger > 0.3f ? sf::Color(240, 190, 80)
                                   : sf::Color(235, 100, 100);
    if (hunger > 0.01f) roundedBar(w * hunger, fill);
}
