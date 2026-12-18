#pragma once
#include <SFML/Graphics.hpp>
#include <random>
#include <string>
#include <vector>
#include "Particle.h"
#include "Robot3D.h"
#include "Sounds.h"

// Waving = just woke up because you touched it: one arm waves at you, with a big smile.
enum class Mood { Idle, Happy, Hungry, Eating, Sleeping, Waving };
enum class Style { Robot, Plush };   // two built-in looks, switch with L
// Little things it does by itself when nobody is playing with it
enum class IdleAction { None, LookAround, Stretch, Yawn };

// Pompom: a little desktop companion. Built-in looks: a glossy robot with a screen face, or a fluffy plush.
// It breathes, blinks, follows the mouse with its eyes, gets hungry, and falls asleep if ignored.
class Pet {
public:
    // If assetsFolder contains pet_idle.png, Pompom is drawn from your pictures;
    // otherwise the built-in procedural plush is used.
    explicit Pet(sf::Vector2f position, const std::string& assetsFolder = "");
    bool usesImages() const { return m_useImages; }
    void toggleStyle() { m_style = Style::Robot; }   // Pompom is a robot only (the plush look is turned off)
    void setStyle(Style) { m_style = Style::Robot; }   // robot only
    // While chatting: 0 = not, 1 = thinking (dots on the screen), 2 = talking (mouth moves)
    void setChatState(int state) { m_chatState = state; if (state != 0) m_idleTimer = 0.f; }
    // Sounds Pompom wants to make (the app plays them). Returns false when there are none left.
    bool nextSound(SoundCue& cue);
    Style getStyle() const { return m_style; }
    bool uses3D() const { return m_use3D; }
    // 3D render resolution in pixels per canvas unit: more = sharper (the Dock icon wants more than the desktop)
    void setRenderDetail(float pxPerUnit) { m_renderPx = pxPerUnit; }

    void update(float dt, sf::Vector2f mouse);
    void draw(sf::RenderTarget& target) const;

    bool contains(sf::Vector2f point) const;
    void pet();    // left click on Pompom
    void feed();   // right click or F
    // Turning it around with the mouse (3D): rotate while dragging, then let go with some speed
    void rotateBy(float radians);
    void releaseRotation(float radiansPerSecond);

    float getHunger() const { return m_hunger; }   // 1 = full, 0 = starving
    void setSleepAfter(float seconds) { m_sleepAfter = seconds; }
    float getJumpHeight() const { return -m_jumpOffset; }
    float getSleepAfter() const { return m_sleepAfter; }
    void setHunger(float h) { m_hunger = h; }
    Mood getMood() const { return m_mood; }

private:
    void updateMood(float dt);
    void updateBlink(float dt);
    void updateJump(float dt);
    void updateParticles(float dt);

    void drawFluffyBody(sf::RenderTarget& target, const sf::RenderStates& states) const;
    // wavingArmOnly: the waving arm is drawn again on top, so it is in front of the body/head
    void drawArms(sf::RenderTarget& target, const sf::RenderStates& states, bool wavingArmOnly = false) const;
    void drawEars(sf::RenderTarget& target, const sf::RenderStates& states) const;
    void drawEyes(sf::RenderTarget& target, const sf::RenderStates& states) const;
    void drawMouth(sf::RenderTarget& target, const sf::RenderStates& states) const;
    void drawCookie(sf::RenderTarget& target, const sf::RenderStates& states) const;

    // Robot look (Robot.cpp)
    void drawRobot(sf::RenderTarget& target, const sf::RenderStates& states) const;
    void drawRobotArms(sf::RenderTarget& target, const sf::RenderStates& states, bool wavingArmOnly = false) const;
    void drawRobotFace(sf::RenderTarget& target, const sf::RenderStates& states) const;
    void drawBattery(sf::RenderTarget& target, const sf::RenderStates& states) const;
    void batteryState(float& bars, sf::Color& color) const;
    void drawRobot3D(sf::RenderTarget& target, float squashX, float squashY) const;
    sf::Color screenColor() const;   // the color the screen is heading toward (depends on mood)
    sf::Color glowColor() const;     // the color it shows right now (fades smoothly between moods)

    // Smooth animation: instead of jumping straight to a pose, arms / head / body follow "springs"
    void armTargets(float& left, float& right) const;
    float tiltTarget() const;
    void updateSprings(float dt);
    float eyeOpenness() const;       // 1 = open, 0 = closed (smooth blink)

    // Idle behaviors
    void updateIdleActions(float dt, sf::Vector2f mouse);
    void startAction(IdleAction action, float duration);
    float actionProgress() const;    // 0 -> 1 through the current action
    float actionCurve() const;       // 0 -> 1 -> 0 (smooth hump) through the current action

    float random(float min, float max);
    float headTop() const;
    void jump(float strength);

    sf::Vector2f m_basePos;
    float m_radius = 70.f;
    float m_time = 0.f;

    Mood m_mood = Mood::Idle;
    float m_moodTimer = 0.f;     // how long Happy / Eating still lasts
    float m_idleTimer = 0.f;     // seconds since the last interaction
    float m_hunger = 0.8f;
    float m_sleepAfter = 25.f;   // seconds without attention before it dozes off

    float m_blinkTimer = 2.f;
    float m_blinkLeft = 0.f;
    float m_jumpOffset = 0.f;
    float m_jumpVelocity = 0.f;
    float m_zTimer = 0.f;
    float m_hopTimer = 4.f;

    sf::Vector2f m_look;         // where the pupils point, length 0..1

    Style m_style = Style::Robot;

    // Textures painted once at startup (see FurTexture)
    sf::Texture m_bodyTex, m_armTex, m_earTex, m_footTex, m_softTex;                  // plush
    sf::Texture m_robotHead, m_robotScreen, m_robotBody, m_robotFoot, m_robotHand;   // robot
    sf::Texture m_robotJoint, m_robotNeck, m_robotArm, m_robotRod, m_robotBall, m_robotPanel;

    // Studio-quality parts rendered offline by tools/render_parts.cpp (assets/robot/*.png).
    // If they're there they replace the code-painted parts; if not, the code-painted ones are used.
    bool m_renderedRobot = false;
    void loadRobotRenders(const std::string& folder);
    bool isRenderedPart(const sf::Texture* tex) const;

    // Real-time 3D (GPU). If the shader can't run on this computer, the 2D robot is used instead.
    mutable Robot3D m_robot3D;
    mutable sf::RenderTexture m_faceCanvas;   // the glowing face, drawn flat, then projected onto the 3D glass
    bool m_use3D = false;
    float m_renderPx = 3.f;
    float m_spin = 0.f;          // current spin angle (radians)
    float m_spinTime = -1.f;     // seconds into the current spin, or -1 when not spinning
    float m_userYaw = 0.f;       // how far you've turned it with the mouse (radians)
    float m_userYawVel = 0.f;
    bool m_userRotating = false;
    float m_sinceUserRotate = 99.f;

    // Idle behaviors and falling asleep
    IdleAction m_action = IdleAction::None;
    float m_actionTime = 0.f, m_actionDuration = 0.f;
    float m_nextActionIn = 8.f;
    float m_mouseStill = 0.f;              // seconds since the mouse last moved
    sf::Vector2f m_lastMouse;
    float m_sleepDepth = 0.f;              // 0 = just dozed off, 1 = deep asleep (head drooped)

    // The antenna is on a springy rod: it wobbles after jumps, spins and head movements
    float m_antenna = 0.f, m_antennaVel = 0.f;   // radians

    // Spring-driven animation state
    float m_armAngle[2] = {24.f, 24.f};   // [0] left, [1] right (degrees)
    float m_armVel[2] = {0.f, 0.f};
    float m_tilt = 0.f, m_tiltVel = 0.f;
    float m_squash = 0.f, m_squashVel = 0.f;
    float m_glow[3] = {90.f, 232.f, 228.f};

    // Picture mode: one optional picture per mood (index = Mood), plus an optional blink picture
    bool m_useImages = false;
    sf::Texture m_moodTex[5];
    bool m_hasMoodTex[5] = {};
    sf::Texture m_blinkTex;
    bool m_hasBlink = false;
    float m_imageHeight = 165.f;   // how tall the character is drawn, in pixels
    void loadImages(const std::string& folder);
    void drawImagePet(sf::RenderTarget& target, float sx, float sy) const;
    void drawTexture(sf::RenderTarget& target, const sf::RenderStates& states, const sf::Texture& tex,
                     sf::Vector2f pos, sf::Vector2f origin01 = {0.5f, 0.5f}, float rotation = 0.f,
                     sf::Color tint = sf::Color::White, sf::Vector2f extraScale = {1.f, 1.f}) const;

    int m_chatState = 0;
    std::vector<SoundCue> m_soundQueue;
    std::vector<Particle> m_particles;
    std::mt19937 m_rng{std::random_device{}()};
};
