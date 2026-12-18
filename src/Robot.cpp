// The robot look of Pompom: a glossy white 3D robot whose face is a dark glass screen with glowing LED eyes.
// Its chest battery shows how "hungry" it is, and feeding it charges the battery.
//
// Every part is a texture painted once at startup with studio lighting (see FurTexture.cpp).
// Here we only arrange the parts, add soft contact shadows, and draw the glowing face on top.
#include "Pet.h"
#include "Draw.h"
#include <algorithm>
#include <cmath>

namespace {
const sf::Color PINK_GLOW(255, 120, 170);

// Coordinates are relative to the robot's center; the feet touch y = +70.
const sf::Vector2f HEAD_CENTER(0.f, -26.f);
const sf::Vector2f SCREEN_CENTER(0.f, -24.f);
const sf::Vector2f BODY_CENTER(0.f, 36.f);
const float SHOULDER_X = 31.f, SHOULDER_Y = 27.f;

sf::Color lighter(sf::Color c, float t) {   // mix toward white: the hot center of an LED
    return sf::Color(static_cast<sf::Uint8>(c.r + (255 - c.r) * t), static_cast<sf::Uint8>(c.g + (255 - c.g) * t),
                     static_cast<sf::Uint8>(c.b + (255 - c.b) * t), c.a);
}
}

sf::Color Pet::screenColor() const {
    switch (m_mood) {
    case Mood::Hungry:   return sf::Color(255, 185, 70);    // amber = low battery
    case Mood::Sleeping: return sf::Color(55, 115, 130);    // dimmed screen
    case Mood::Happy:
    case Mood::Waving:   return sf::Color(120, 245, 235);
    default:             return sf::Color(90, 232, 228);    // calm cyan
    }
}

sf::Color Pet::glowColor() const {
    return sf::Color(static_cast<sf::Uint8>(m_glow[0]), static_cast<sf::Uint8>(m_glow[1]), static_cast<sf::Uint8>(m_glow[2]));
}

void Pet::drawRobot(sf::RenderTarget& target, const sf::RenderStates& states) const {
    const sf::Color shadow(10, 14, 30);

    // Feet, with a soft shadow where the body sits on them
    drawTexture(target, states, m_robotFoot, {-18.f, 62.f});
    drawTexture(target, states, m_robotFoot, { 18.f, 62.f});
    drawTexture(target, states, m_softTex, {0.f, 58.f}, {0.5f, 0.5f}, 0.f, draw::withAlpha(shadow, 0.35f), {0.42f, 0.09f});

    drawRobotArms(target, states);   // arms behind the body

    // Body + the shadow the head casts on it + the battery panel
    drawTexture(target, states, m_robotBody, BODY_CENTER);
    drawTexture(target, states, m_softTex, {0.f, 16.f}, {0.5f, 0.5f}, 0.f, draw::withAlpha(shadow, 0.45f), {0.5f, 0.14f});
    drawBattery(target, states);

    // Shoulder joints (metal balls), with a little shadow on the body
    for (float side : {-1.f, 1.f}) {
        drawTexture(target, states, m_softTex, {side * (SHOULDER_X - 3.f), SHOULDER_Y + 4.f}, {0.5f, 0.5f}, 0.f,
                    draw::withAlpha(shadow, 0.35f), {0.13f, 0.11f});
        drawTexture(target, states, m_robotJoint, {side * SHOULDER_X, SHOULDER_Y});
    }

    // Neck
    drawTexture(target, states, m_robotNeck, {0.f, 13.f});

    // The head tilts around the neck (the angle is a smoothed spring, see updateSprings)
    sf::RenderStates head = states;
    head.transform.translate(0.f, 12.f).rotate(m_tilt).translate(0.f, -12.f);

    // Antenna: a metal rod with a glowing ball that sways gently and pulses
    sf::Color glow = glowColor();
    float pulse = (m_mood == Mood::Hungry) ? (0.55f + 0.45f * (std::sin(m_time * 12.f) > 0.f ? 1.f : 0.f))
                                           : 0.75f + 0.25f * std::sin(m_time * 3.f);
    if (m_mood == Mood::Sleeping) pulse = 0.35f;
    sf::RenderStates antenna = head;
    antenna.transform.translate(0.f, -64.f).rotate(m_antenna * 180.f / draw::PI);   // springy antenna
    drawTexture(target, antenna, m_robotRod, {0.f, 0.f}, {0.5f, 1.f});
    drawTexture(target, antenna, m_softTex, {0.f, -26.f}, {0.5f, 0.5f}, 0.f, draw::withAlpha(glow, 0.45f * pulse), {0.22f, 0.22f});
    drawTexture(target, antenna, m_robotBall, {0.f, -26.f}, {0.5f, 0.5f}, 0.f, lighter(glow, 0.25f + 0.35f * pulse));

    drawTexture(target, head, m_robotHead, HEAD_CENTER);
    if (!m_renderedRobot) drawTexture(target, head, m_robotScreen, SCREEN_CENTER);   // the rendered head has its glass built in
    drawRobotFace(target, head);

    if (m_mood == Mood::Waving) {   // the waving arm goes in front of the body and head
        drawRobotArms(target, states, true);
        drawTexture(target, states, m_robotJoint, {SHOULDER_X, SHOULDER_Y});
    }
}

void Pet::drawRobotArms(sf::RenderTarget& target, const sf::RenderStates& states, bool wavingArmOnly) const {
    bool waving = m_mood == Mood::Waving;
    for (int i = 0; i < 2; ++i) {
        float side = (i == 0) ? -1.f : 1.f;
        if (waving && (i == 1) != wavingArmOnly) continue;   // the waving (right) arm is drawn last, in front
        if (!waving && wavingArmOnly) return;
        sf::RenderStates arm = states;
        arm.transform.translate(side * SHOULDER_X, SHOULDER_Y).rotate(-side * m_armAngle[i]);
        drawTexture(target, arm, m_robotArm, {0.f, 0.f}, {0.5f, 0.f});
        drawTexture(target, arm, m_robotHand, {0.f, 33.f});
    }
}

void Pet::drawRobotFace(sf::RenderTarget& target, const sf::RenderStates& states) const {
    sf::Color c = glowColor();
    sf::Color core = lighter(c, 0.45f);   // LEDs are almost white in the middle
    sf::RenderStates add = states;
    add.blendMode = sf::BlendAdd;
    bool awake = m_mood == Mood::Idle || m_mood == Mood::Hungry;
    sf::Vector2f lookShift = awake ? m_look * 4.f : sf::Vector2f();
    float bright = (m_mood == Mood::Sleeping) ? 0.4f : 1.f;

    // Eyes: two layers of soft "bloom" light, then the LED shape, then its hot core
    for (float side : {-1.f, 1.f}) {
        sf::Vector2f e = SCREEN_CENTER + sf::Vector2f(side * 17.f, -5.f) + lookShift;
        drawTexture(target, add, m_softTex, e, {0.5f, 0.5f}, 0.f, draw::withAlpha(c, 0.30f * bright), {0.42f, 0.42f});
        drawTexture(target, add, m_softTex, e, {0.5f, 0.5f}, 0.f, draw::withAlpha(c, 0.45f * bright), {0.2f, 0.22f});

        bool dozing = m_mood == Mood::Sleeping && m_sleepDepth < 0.3f;          // eyes still closing slowly
        bool content = m_action == IdleAction::Stretch && actionCurve() > 0.3f;  // a good stretch feels nice
        bool squint = m_action == IdleAction::Yawn && actionCurve() > 0.25f;
        if (m_mood == Mood::Sleeping && !dozing) {
            draw::arc(target, states, e + sf::Vector2f(0.f, -3.f), 7.f, 20.f, 160.f, 3.f, c);          // ‿
        } else if (squint) {
            draw::arc(target, states, e + sf::Vector2f(0.f, -2.f), 7.f, 25.f, 155.f, 3.2f, c);         // eyes squeezed shut
        } else if (m_mood == Mood::Happy || m_mood == Mood::Eating || m_mood == Mood::Waving || content) {
            draw::arc(target, states, e + sf::Vector2f(0.f, 5.f), 8.f, 200.f, 340.f, 4.2f, c);         // ^
            draw::arc(target, states, e + sf::Vector2f(0.f, 5.f), 8.f, 205.f, 335.f, 1.8f, core);
        } else {
            float open = eyeOpenness();
            if (dozing) open = std::max(0.05f, 1.f - m_sleepDepth / 0.3f);
            float r = (m_mood == Mood::Hungry) ? 8.f : 6.5f;
            if (open < 0.25f) {
                draw::line(target, states, e + sf::Vector2f(-6.f, 0.f), e + sf::Vector2f(6.f, 0.f), 3.f, c);
            } else {
                draw::circle(target, states, e, r, c, {0.9f, 1.35f * open});
                draw::circle(target, states, e + sf::Vector2f(0.f, 1.f), r * 0.55f, core, {0.9f, 1.3f * open});
                draw::circle(target, states, e + sf::Vector2f(-2.f, -4.f * open), r * 0.28f, sf::Color(255, 255, 255, 230));
            }
            if (m_mood == Mood::Hungry)   // worried eyebrows
                draw::line(target, states, e + sf::Vector2f(-side * 8.f, -15.f), e + sf::Vector2f(side * 5.f, -19.f), 2.5f, c);
        }
    }

    // Mouth (with its own faint glow)
    sf::Vector2f m = SCREEN_CENTER + sf::Vector2f(0.f, 11.f) + lookShift * 0.5f;
    drawTexture(target, add, m_softTex, m, {0.5f, 0.5f}, 0.f, draw::withAlpha(c, 0.22f * bright), {0.2f, 0.12f});
    if (m_chatState == 1 && m_mood != Mood::Sleeping) {   // thinking: three dots bounce one after another
        for (int i = 0; i < 3; ++i) {
            float bounce = std::max(0.f, std::sin(m_time * 6.f - i * 0.9f)) * 3.f;
            draw::circle(target, states, m + sf::Vector2f(-8.f + i * 8.f, -2.f - bounce), 2.6f, c);
        }
        return;
    }
    if (m_chatState == 2 && m_mood != Mood::Sleeping) {   // talking: the mouth opens and closes
        float open = 0.25f + 0.75f * std::fabs(std::sin(m_time * 13.f)) * (0.6f + 0.4f * std::sin(m_time * 3.1f));
        draw::circle(target, states, m + sf::Vector2f(0.f, -1.f), 5.5f, c, {1.1f, std::max(0.2f, open)});
        return;
    }
    if (awake && m_action == IdleAction::Yawn) {          // a big round yawn
        float open = actionCurve();
        sf::CircleShape ring(7.f, 40);
        ring.setOrigin(7.f, 7.f);
        ring.setPosition(m + sf::Vector2f(0.f, 1.f));
        ring.setScale(0.8f + 0.2f * open, 0.3f + 1.0f * open);
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineThickness(2.6f);
        ring.setOutlineColor(c);
        target.draw(ring, states);
        return;
    }
    if (awake && m_action == IdleAction::Stretch && actionCurve() > 0.3f) {   // small "o" mid-stretch
        draw::circle(target, states, m + sf::Vector2f(0.f, -1.f), 3.f, c, {1.f, 1.2f});
        return;
    }
    switch (m_mood) {
    case Mood::Idle:
        draw::arc(target, states, m + sf::Vector2f(0.f, -4.f), 6.f, 25.f, 155.f, 3.f, c);
        break;
    case Mood::Happy:
    case Mood::Waving:
        draw::arc(target, states, m + sf::Vector2f(0.f, -6.f), 9.f, 15.f, 165.f, 3.8f, c);
        draw::arc(target, states, m + sf::Vector2f(0.f, -6.f), 9.f, 25.f, 155.f, 1.6f, core);
        for (float side : {-1.f, 1.f})    // glowing blush on the screen
            drawTexture(target, add, m_softTex, SCREEN_CENTER + sf::Vector2f(side * 31.f, 6.f), {0.5f, 0.5f}, 0.f,
                        draw::withAlpha(PINK_GLOW, 0.75f), {0.17f, 0.11f});
        break;
    case Mood::Hungry:
        draw::arc(target, states, m + sf::Vector2f(0.f, 6.f), 7.f, 215.f, 325.f, 3.f, c);
        break;
    case Mood::Eating: {
        float chomp = (std::sin(m_time * 18.f) + 1.f) / 2.f;
        draw::circle(target, states, m, 5.f, c, {1.f, 0.25f + 0.75f * chomp});
        break;
    }
    case Mood::Sleeping:
        draw::circle(target, states, m, 2.5f + std::sin(m_time * 1.2f) * 0.8f, c);
        break;
    }
}

// 4 glowing bars = how charged (= not hungry) the robot is. While charging they fill up in a loop.
void Pet::batteryState(float& bars, sf::Color& fill) const {
    float level = m_hunger;
    if (m_mood == Mood::Eating) level = std::fmod(m_time * 1.5f, 1.f) + 0.25f;
    bars = static_cast<float>(std::clamp(static_cast<int>(std::ceil(level * 4.f)), 0, 4));
    fill = m_hunger > 0.5f ? sf::Color(110, 235, 150) : m_hunger > 0.3f ? sf::Color(250, 200, 80) : sf::Color(245, 95, 95);
    if (m_mood == Mood::Eating) fill = sf::Color(110, 230, 255);
    float bright = (m_mood == Mood::Sleeping) ? 0.45f : 1.f;
    fill = sf::Color(static_cast<sf::Uint8>(fill.r * bright), static_cast<sf::Uint8>(fill.g * bright), static_cast<sf::Uint8>(fill.b * bright));
}

void Pet::drawBattery(sf::RenderTarget& target, const sf::RenderStates& states) const {
    const sf::Vector2f c = BODY_CENTER + sf::Vector2f(0.f, 3.f);
    if (!m_renderedRobot) drawTexture(target, states, m_robotPanel, c);   // the rendered body has its panel built in

    float bars;
    sf::Color fill;
    batteryState(bars, fill);
    int segments = static_cast<int>(bars);

    sf::RenderStates add = states;
    add.blendMode = sf::BlendAdd;
    for (int i = 0; i < segments; ++i) {
        sf::Vector2f p = c + sf::Vector2f(-9.f + i * 6.f, 0.f);
        sf::RectangleShape seg({4.4f, 9.f});
        seg.setOrigin(2.2f, 4.5f);
        seg.setPosition(p);
        seg.setFillColor(fill);
        target.draw(seg, states);
        drawTexture(target, add, m_softTex, p, {0.5f, 0.5f}, 0.f, draw::withAlpha(fill, 0.35f), {0.07f, 0.1f});
    }
    if (m_mood == Mood::Eating && std::sin(m_time * 10.f) > -0.3f)
        draw::bolt(target, states, c, 15.f, sf::Color(255, 235, 90));
}

// ---------------------------------------------------------------- real-time 3D version

void Pet::drawRobot3D(sf::RenderTarget& target, float squashX, float squashY) const {
    // 1) The glowing face, drawn flat (same code as the 2D robot) into a texture the 3D glass shows
    m_faceCanvas.setView(sf::View(SCREEN_CENTER, {92.f, 64.f}));
    m_faceCanvas.clear(sf::Color::Transparent);
    drawRobotFace(m_faceCanvas, sf::RenderStates::Default);
    m_faceCanvas.display();

    // 2) Pose and lights for the 3D scene
    const float RAD = draw::PI / 180.f;
    bool awake = m_mood == Mood::Idle || m_mood == Mood::Hungry;
    Robot3D::State s;
    s.origin = m_basePos;
    s.jump = -m_jumpOffset;
    s.squashX = squashX;
    s.squashY = squashY;
    // The whole body sways gently from side to side (so you feel it's 3D), plus the full spin when clicked
    s.spin = m_spin + m_userYaw + (awake ? std::sin(m_time * 0.6f) * 0.12f : 0.f);
    s.headYaw = awake ? m_look.x * 0.45f : 0.f;      // turns its head toward your mouse
    s.headPitch = awake ? -m_look.y * 0.2f : 0.f;
    if (m_action == IdleAction::Yawn) s.headPitch += 0.16f * actionCurve();   // head tips back for the yawn
    if (m_mood == Mood::Sleeping) {
        // Dozing off: the head droops forward, with a couple of little nods on the way down
        float nod = std::sin(m_time * 4.f) * 0.05f * (1.f - m_sleepDepth);
        s.headPitch = -0.30f * m_sleepDepth + nod;
    }
    s.headRoll = m_tilt * RAD;
    s.armLeft = m_armAngle[0] * RAD;
    s.armRight = m_armAngle[1] * RAD;
    s.antennaSway = m_antenna;

    float pulse = (m_mood == Mood::Hungry) ? (0.55f + 0.45f * (std::sin(m_time * 12.f) > 0.f ? 1.f : 0.f))
                                           : 0.75f + 0.25f * std::sin(m_time * 3.f);
    if (m_mood == Mood::Sleeping) pulse = 0.35f;
    sf::Color g = glowColor();
    s.glow = sf::Color(static_cast<sf::Uint8>(g.r * pulse), static_cast<sf::Uint8>(g.g * pulse), static_cast<sf::Uint8>(g.b * pulse));
    batteryState(s.battery, s.batteryColor);

    // Light thrown by the glowing face and the antenna bulb onto the white plastic
    float faceStrength = (m_mood == Mood::Sleeping) ? 0.12f : 0.45f;
    s.faceLight = sf::Color(static_cast<sf::Uint8>(g.r * faceStrength), static_cast<sf::Uint8>(g.g * faceStrength),
                            static_cast<sf::Uint8>(g.b * faceStrength));
    s.antennaLight = sf::Color(static_cast<sf::Uint8>(s.glow.r * 0.6f), static_cast<sf::Uint8>(s.glow.g * 0.6f),
                               static_cast<sf::Uint8>(s.glow.b * 0.6f));

    m_robot3D.render(target, s, m_renderPx, m_faceCanvas.getTexture());
}
