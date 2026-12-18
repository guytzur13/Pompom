#include "Pet.h"
#include "Draw.h"
#include "FurTexture.h"
#include "ImageLoader.h"
#include <filesystem>
#include <algorithm>
#include <cmath>

namespace {
const sf::Color BODY(214, 196, 248);
const sf::Color BODY_DARK(188, 168, 232);
const sf::Color BODY_LIGHT(228, 214, 252);
const sf::Color EAR_INSIDE(255, 190, 210);
const float BODY_RX = 64.f;     // body half-width
const float BODY_RY = 62.f;     // body half-height
const sf::Color INK(45, 45, 60);
const sf::Color CHEEK(255, 150, 175, 190);

const float RENDER_PX = 4.f;                  // pixels per unit in assets/robot (see tools/render_parts.cpp)
const float SPIN_TIME = 1.2f;                 // seconds for a full spin
const float BLINK_TIME = 0.18f;               // seconds for one blink
const float HUNGER_PER_SECOND = 1.f / 150.f;  // full -> starving in 2.5 minutes
}

namespace {
// A damped spring: `value` is pulled toward `target` like a weight on a spring.
// stiffness = how fast it gets there, damping = how quickly the wobble dies down.
// Lower damping -> a little overshoot, which is what makes motion feel alive instead of robotic.
void spring(float& value, float& velocity, float target, float stiffness, float damping, float dt) {
    const int steps = 4;                       // small steps keep it stable even if a frame is slow
    float h = dt / steps;
    for (int i = 0; i < steps; ++i) {
        float accel = stiffness * (target - value) - damping * velocity;
        velocity += accel * h;
        value += velocity * h;
    }
}
} // namespace

Pet::Pet(sf::Vector2f position, const std::string& assetsFolder) : m_basePos(position) {
    // Paint the plush parts once. Fixed seeds -> Pompom looks the same every launch.
    m_bodyTex = fur::makeFluffyBlob(BODY_RX, BODY_RY, BODY, 9.f, 2.2f, 1);
    m_armTex  = fur::makeFluffyBlob(13.f, 21.f, BODY, 6.f, 2.2f, 2);
    m_earTex  = fur::makeFluffyBlob(17.f, 17.f, BODY, 5.f, 2.2f, 3);
    m_footTex = fur::makeFluffyBlob(16.f, 10.f, BODY_DARK, 4.f, 2.2f, 4);
    m_softTex = fur::makeSoftCircle(64);

    const sf::Color white(244, 246, 250);
    const sf::Color metal(70, 76, 92);
    m_robotHead   = fur::makeGlossyShape(58.f, 44.f, white, 2.5f, 1.f);
    m_robotScreen = fur::makeScreen(46.f, 32.f, 2.7f);
    m_robotBody   = fur::makeGlossyShape(34.f, 27.f, white, 2.3f, 0.9f);
    m_robotFoot   = fur::makeGlossyShape(15.f, 9.f, white, 2.3f, 0.7f);
    m_robotHand   = fur::makeGlossyShape(9.5f, 9.5f, white, 2.f, 0.9f);
    m_robotJoint  = fur::makeGlossyShape(8.f, 8.f, metal, 2.f, 1.f);
    m_robotNeck   = fur::makeGlossyShape(17.f, 7.f, metal, 2.2f, 0.8f);
    m_robotArm    = fur::makeCylinder(4.3f, 29.f, metal, 2);
    m_robotRod    = fur::makeCylinder(1.9f, 24.f, metal, 0);
    m_robotBall   = fur::makeGlossyShape(6.f, 6.f, sf::Color::White, 2.f, 1.f);   // tinted by the mood color
    m_robotPanel  = fur::makeGlossyShape(16.f, 9.5f, sf::Color(28, 32, 44), 4.f, 0.7f);
    // Real-time 3D robot, if this computer's graphics card can run the shader
    m_use3D = m_robot3D.load();
    if (m_use3D) {
        m_faceCanvas.create(368, 256);   // 4 pixels per unit for the 92x64 screen
        m_faceCanvas.setSmooth(true);
    }

    if (!assetsFolder.empty()) {
        loadRobotRenders(assetsFolder + "/robot");
        loadImages(assetsFolder);
    }
}

void Pet::loadRobotRenders(const std::string& folder) {
    struct Item { const char* name; sf::Texture* target; };
    const Item items[] = {{"head", &m_robotHead}, {"body", &m_robotBody}, {"foot", &m_robotFoot}, {"hand", &m_robotHand},
                          {"joint", &m_robotJoint}, {"neck", &m_robotNeck}, {"arm", &m_robotArm}, {"rod", &m_robotRod},
                          {"ball", &m_robotBall}};
    // All or nothing: a robot made half of rendered parts and half of painted ones would look odd
    std::vector<sf::Texture> loaded(std::size(items));
    for (size_t i = 0; i < std::size(items); ++i) {
        std::string path = folder + "/" + items[i].name + ".png";
        if (!std::filesystem::exists(path) || !loaded[i].loadFromFile(path)) return;
        loaded[i].setSmooth(true);
        loaded[i].generateMipmap();   // smooth when drawn smaller than rendered
    }
    for (size_t i = 0; i < std::size(items); ++i) *items[i].target = std::move(loaded[i]);
    m_renderedRobot = true;
}

bool Pet::isRenderedPart(const sf::Texture* tex) const {
    return m_renderedRobot && (tex == &m_robotHead || tex == &m_robotBody || tex == &m_robotFoot || tex == &m_robotHand ||
                               tex == &m_robotJoint || tex == &m_robotNeck || tex == &m_robotArm || tex == &m_robotRod ||
                               tex == &m_robotBall);
}

void Pet::loadImages(const std::string& folder) {
    const char* names[5] = {"pet_idle", "pet_happy", "pet_hungry", "pet_eat", "pet_sleep"};   // same order as Mood
    for (int i = 0; i < 5; ++i)
        for (const char* ext : {".png", ".jpg", ".jpeg"})
            if (!m_hasMoodTex[i] && loadCharacterImage(folder + "/" + names[i] + ext, m_moodTex[i])) m_hasMoodTex[i] = true;
    for (const char* ext : {".png", ".jpg", ".jpeg"})
        if (!m_hasBlink && loadCharacterImage(folder + "/pet_blink" + ext, m_blinkTex)) m_hasBlink = true;
    m_useImages = m_hasMoodTex[static_cast<int>(Mood::Idle)];   // the idle picture is the minimum
}

void Pet::drawTexture(sf::RenderTarget& target, const sf::RenderStates& states, const sf::Texture& tex,
                      sf::Vector2f pos, sf::Vector2f origin01, float rotation, sf::Color tint,
                      sf::Vector2f extraScale) const {
    sf::Sprite sprite(tex);
    sf::Vector2u size = tex.getSize();
    sprite.setOrigin(size.x * origin01.x, size.y * origin01.y);
    sprite.setPosition(pos);
    sprite.setRotation(rotation);
    // Each kind of texture was made at its own resolution: soft glow 1:1, painted parts at 3x, rendered parts at 4x
    float k = (&tex == &m_softTex) ? 1.f : isRenderedPart(&tex) ? 1.f / RENDER_PX : 1.f / fur::SUPERSAMPLE;
    sprite.setScale(k * extraScale.x, k * extraScale.y);
    sprite.setColor(tint);
    target.draw(sprite, states);
}

// Y of the top of the head, relative to m_basePos (pictures are usually taller than the plush)
float Pet::headTop() const {
    if (m_useImages) return m_radius - m_imageHeight;
    return (m_style == Style::Robot) ? -95.f : -m_radius;
}

float Pet::random(float min, float max) {
    return std::uniform_real_distribution<float>(min, max)(m_rng);
}

void Pet::jump(float strength) {
    if (m_jumpOffset >= 0.f) {
        m_jumpVelocity = -strength;
        m_antennaVel += random(-1.f, 1.f) * 2.f + 1.5f;   // the antenna whips as it takes off
    }
}

// ---------------------------------------------------------------- interaction

bool Pet::contains(sf::Vector2f p) const {
    sf::Vector2f d = p - (m_basePos + sf::Vector2f(0.f, m_jumpOffset));
    return d.x * d.x + d.y * d.y <= (m_radius * 1.1f) * (m_radius * 1.1f);
}

void Pet::pet() {
    m_idleTimer = 0.f;
    m_action = IdleAction::None;
    if (m_mood == Mood::Sleeping) {          // wake up, and wave hello with a big smile
        m_mood = Mood::Waving;
        m_moodTimer = 2.8f;
        m_soundQueue.push_back(SoundCue::Hello);
        m_particles.clear();                 // no more Z's - it's awake
        jump(220.f);
        return;
    }
    if (m_mood == Mood::Waving) return;      // already waving at you
    if (m_mood == Mood::Eating) return;      // don't interrupt a meal
    if (m_spinTime < 0.f) {                  // a happy spin all the way around (3D only)
        m_spinTime = 0.f;
        m_antennaVel += 3.f;
        m_soundQueue.push_back(SoundCue::Hello);   // same "hi-hi-hiii!" as when it wakes up
    }
    m_mood = Mood::Happy;
    m_moodTimer = 1.6f;
    jump(320.f);
    for (int i = 0; i < 4; ++i) {
        m_particles.emplace_back(Particle::Type::Heart,
                                 m_basePos + sf::Vector2f(random(-50.f, 50.f), headTop()),
                                 sf::Vector2f(random(-20.f, 20.f), random(-90.f, -60.f)),
                                 random(1.2f, 1.8f), random(10.f, 16.f));
    }
}

bool Pet::nextSound(SoundCue& cue) {
    if (m_soundQueue.empty()) return false;
    cue = m_soundQueue.front();
    m_soundQueue.erase(m_soundQueue.begin());
    return true;
}

void Pet::rotateBy(float radians) {
    m_userRotating = true;
    m_userYaw += radians;
    m_userYawVel = 0.f;
    m_sinceUserRotate = 0.f;
    if (m_mood != Mood::Sleeping) m_idleTimer = 0.f;   // playing with it counts as attention
}

void Pet::releaseRotation(float radiansPerSecond) {
    m_userRotating = false;
    m_userYawVel = std::clamp(radiansPerSecond, -25.f, 25.f);
}

void Pet::feed() {
    m_idleTimer = 0.f;
    m_action = IdleAction::None;
    if (m_mood == Mood::Eating) return;
    if (m_mood == Mood::Sleeping) {   // asleep? it wakes up for its snack / charge
        m_particles.clear();
        m_soundQueue.push_back(SoundCue::Hello);
        jump(180.f);
    }
    m_mood = Mood::Eating;
    m_moodTimer = 2.2f;
}

// ---------------------------------------------------------------- update

void Pet::update(float dt, sf::Vector2f mouse) {
    m_time += dt;
    m_idleTimer += dt;

    float hungerRate = (m_mood == Mood::Sleeping) ? HUNGER_PER_SECOND * 0.3f : HUNGER_PER_SECOND;
    m_hunger = std::max(0.f, m_hunger - hungerRate * dt);

    updateMood(dt);
    updateBlink(dt);
    updateJump(dt);
    updateParticles(dt);
    updateSprings(dt);

    // Spin: ease in, whirl around, ease out (smoothstep-like curve over 1.2 seconds)
    if (m_spinTime >= 0.f) {
        m_spinTime += dt;
        float p = std::min(1.f, m_spinTime / SPIN_TIME);
        float eased = p < 0.5f ? 4.f * p * p * p : 1.f - std::pow(-2.f * p + 2.f, 3.f) / 2.f;
        m_spin = eased * 2.f * draw::PI;
        if (p >= 1.f) { m_spinTime = -1.f; m_spin = 0.f; }
    }

    updateIdleActions(dt, mouse);

    // Turned by the mouse: coast with momentum, then after a few seconds gently turn back to face you
    if (!m_userRotating) {
        m_userYaw += m_userYawVel * dt;
        m_userYawVel *= std::exp(-2.2f * dt);             // friction
        m_sinceUserRotate += dt;
        if (std::fabs(m_userYawVel) < 0.3f && m_sinceUserRotate > 2.5f) {
            // Take the shortest way back to the front
            while (m_userYaw > draw::PI) m_userYaw -= 2.f * draw::PI;
            while (m_userYaw < -draw::PI) m_userYaw += 2.f * draw::PI;
            spring(m_userYaw, m_userYawVel, 0.f, 18.f, 8.f, dt);
        }
    }

    // Eyes (and in 3D the head) follow the mouse - unless it's busy looking around by itself
    sf::Vector2f eyes = m_basePos + sf::Vector2f(0.f, m_jumpOffset - 12.f);
    sf::Vector2f d = mouse - eyes;
    float len = std::sqrt(d.x * d.x + d.y * d.y);
    sf::Vector2f target = (len > 1.f) ? d / len * std::min(len / 120.f, 1.f) : sf::Vector2f();
    if (m_chatState == 1) target = sf::Vector2f(0.55f, -0.6f);   // thinking: eyes up and to the side
    if (m_action == IdleAction::LookAround) {
        float p = actionProgress();
        target = p < 0.4f ? sf::Vector2f(-0.85f, -0.35f) : p < 0.8f ? sf::Vector2f(0.85f, 0.1f) : sf::Vector2f(0.f, 0.f);
    }
    float speed = (m_action == IdleAction::LookAround) ? 4.f : 10.f;   // looking around is slower and calmer
    m_look += (target - m_look) * std::min(1.f, dt * speed);

    // Falling asleep slowly: the head droops over a few seconds
    m_sleepDepth = (m_mood == Mood::Sleeping) ? std::min(1.f, m_sleepDepth + dt / 3.f) : 0.f;
}

void Pet::updateMood(float dt) {
    if (m_mood == Mood::Happy || m_mood == Mood::Eating || m_mood == Mood::Waving) {
        m_moodTimer -= dt;
        if (m_mood == Mood::Eating) {
            m_hunger = std::min(1.f, m_hunger + 0.2f * dt);
            if (random(0.f, 1.f) < dt * 12.f) {               // crumbs
                bool robot = m_style == Style::Robot && !m_useImages;
                m_particles.emplace_back(robot ? Particle::Type::Spark : Particle::Type::Crumb,
                                         m_basePos + sf::Vector2f(random(-14.f, 14.f), m_jumpOffset + (robot ? 36.f : 20.f)),
                                         sf::Vector2f(random(-80.f, 80.f), random(-150.f, -60.f)),
                                         0.8f, random(2.f, 3.5f));
            }
        }
        if (m_moodTimer <= 0.f) {
            if (m_mood == Mood::Eating) { m_mood = Mood::Idle; pet(); }   // a full Pompom is a happy Pompom
            else m_mood = Mood::Idle;
        }
        return;
    }

    if (m_mood == Mood::Sleeping) {
        m_zTimer -= dt;
        if (m_zTimer <= 0.f && m_sleepDepth > 0.4f) {   // Z's only once it's really asleep
            m_zTimer = 1.3f;
            m_particles.emplace_back(Particle::Type::Zzz,
                                     m_basePos + sf::Vector2f(m_radius * 0.6f, headTop() + m_radius * 0.2f),
                                     sf::Vector2f(25.f, -35.f), 2.6f, 22.f);
        }
        return;
    }

    // Idle or Hungry
    if (m_idleTimer > m_sleepAfter) {
        m_mood = Mood::Sleeping;
        m_zTimer = 0.5f;
        return;
    }
    m_mood = (m_hunger < 0.3f) ? Mood::Hungry : Mood::Idle;

    // A hungry Pompom hops every few seconds to get your attention
    m_hopTimer -= dt;
    if (m_hopTimer <= 0.f) {
        m_hopTimer = random(1.5f, 3.f);
        if (m_mood == Mood::Hungry) jump(160.f);
    }
}

void Pet::updateBlink(float dt) {
    if (m_blinkLeft > 0.f) { m_blinkLeft -= dt; return; }
    m_blinkTimer -= dt;
    if (m_blinkTimer <= 0.f) {
        m_blinkLeft = BLINK_TIME;
        m_blinkTimer = random(2.f, 5.f);
    }
}

float Pet::eyeOpenness() const {
    if (m_blinkLeft <= 0.f) return 1.f;
    float progress = 1.f - m_blinkLeft / BLINK_TIME;            // 0 -> 1 during the blink
    return 1.f - 0.95f * std::sin(progress * draw::PI);        // closes, then opens - smoothly
}

void Pet::updateJump(float dt) {
    m_jumpVelocity += 1200.f * dt;   // gravity
    m_jumpOffset += m_jumpVelocity * dt;
    if (m_jumpOffset > 0.f) {
        // Landing: the harder it lands, the more it squashes (then wobbles back, see updateSprings)
        if (m_jumpVelocity > 120.f) {
            m_squashVel += m_jumpVelocity * 0.0011f;
            m_antennaVel += (random(0.f, 1.f) < 0.5f ? -1.f : 1.f) * m_jumpVelocity * 0.009f;   // boing!
        }
        m_jumpOffset = 0.f;
        m_jumpVelocity = 0.f;
    }
}

// ---------------------------------------------------------------- smooth motion

// ---------------------------------------------------------------- idle behaviors

void Pet::startAction(IdleAction action, float duration) {
    m_action = action;
    m_actionTime = 0.f;
    m_actionDuration = duration;
}

float Pet::actionProgress() const {
    return m_actionDuration > 0.f ? std::min(1.f, m_actionTime / m_actionDuration) : 1.f;
}

float Pet::actionCurve() const {
    return std::sin(actionProgress() * draw::PI);   // rises and falls smoothly
}

void Pet::updateIdleActions(float dt, sf::Vector2f mouse) {
    sf::Vector2f moved = mouse - m_lastMouse;
    m_mouseStill = (moved.x * moved.x + moved.y * moved.y > 1.f) ? 0.f : m_mouseStill + dt;
    m_lastMouse = mouse;

    if (m_action != IdleAction::None) {
        m_actionTime += dt;
        if (m_actionTime >= m_actionDuration) m_action = IdleAction::None;
    }
    bool awake = m_mood == Mood::Idle || m_mood == Mood::Hungry;
    if (!awake) {
        if (m_action != IdleAction::None) m_action = IdleAction::None;
        return;
    }

    // Getting sleepy: a big yawn a couple of seconds before it dozes off
    if (m_idleTimer > m_sleepAfter - 2.6f && m_action != IdleAction::Yawn) {
        startAction(IdleAction::Yawn, 2.4f);
        return;
    }

    // Now and then, when you're not playing with it: look around, or have a good stretch
    m_nextActionIn -= dt;
    if (m_action == IdleAction::None && m_nextActionIn <= 0.f && m_mood == Mood::Idle) {
        m_nextActionIn = random(7.f, 14.f);
        if (m_mouseStill > 2.f && random(0.f, 1.f) < 0.6f) startAction(IdleAction::LookAround, 3.2f);
        else startAction(IdleAction::Stretch, 2.2f);
    }
}

void Pet::armTargets(float& left, float& right) const {
    switch (m_mood) {
    case Mood::Happy:    left = right = 150.f + std::sin(m_time * 16.f) * 15.f; break;   // both arms up
    case Mood::Eating:   left = right = 45.f + std::sin(m_time * 10.f) * 10.f;  break;
    case Mood::Sleeping: left = right = 9.f;                                   break;
    case Mood::Hungry:   left = right = 32.f + std::sin(m_time * 8.f) * 13.f;  break;    // flapping for attention
    case Mood::Waving:   left = 16.f; right = 125.f + std::sin(m_time * 11.f) * 28.f; break;   // hello!
    default:             left = right = 24.f + std::sin(m_time * 2.f) * 5.f;  break;
    }
    if (m_action == IdleAction::Stretch) {   // arms all the way up, then back down
        float a = actionCurve();
        left = left + (165.f + std::sin(m_time * 3.f) * 4.f - left) * a;
        right = right + (165.f + std::sin(m_time * 3.f + 1.f) * 4.f - right) * a;
    } else if (m_action == IdleAction::Yawn) {
        float a = actionCurve();
        left += 45.f * a;
        right += 45.f * a;
    }
}

float Pet::tiltTarget() const {
    bool awake = m_mood == Mood::Idle || m_mood == Mood::Hungry;
    float t;
    switch (m_mood) {
    case Mood::Happy:    t = std::sin(m_time * 14.f) * 7.f;         break;   // happy wiggle
    case Mood::Waving:   t = 4.f + std::sin(m_time * 5.f) * 4.f;    break;   // leans toward the waving arm
    case Mood::Hungry:   t = std::sin(m_time * 22.f) * 2.f;         break;   // impatient shiver
    case Mood::Eating:   t = std::sin(m_time * 9.f) * 3.f;          break;
    case Mood::Sleeping: t = 8.f * m_sleepDepth + std::sin(m_time * 1.2f) * 1.f; break;   // slowly leans to one side
    default:             t = std::sin(m_time * 1.3f) * 1.5f;        break;
    }
    if (awake) t += m_look.x * 5.f;   // leans toward your mouse
    if (m_action == IdleAction::Stretch) t += std::sin(m_time * 2.f) * 3.f * actionCurve();
    if (m_action == IdleAction::Yawn) t -= 4.f * actionCurve();
    return t;
}

void Pet::updateSprings(float dt) {
    float left, right;
    armTargets(left, right);
    spring(m_armAngle[0], m_armVel[0], left, 220.f, 18.f, dt);
    spring(m_armAngle[1], m_armVel[1], right, 220.f, 18.f, dt);
    spring(m_tilt, m_tiltVel, tiltTarget(), 120.f, 14.f, dt);
    spring(m_squash, m_squashVel, 0.f, 260.f, 9.f, dt);           // bouncy: wobbles a few times after landing

    // Antenna: a stiff spring with little damping = it keeps wobbling for a moment.
    // When the head tilts, the antenna lags behind (inertia).
    m_antennaVel -= m_tiltVel * (draw::PI / 180.f) * 6.f * dt;
    float antennaRest = std::sin(m_time * 2.2f) * 0.03f;
    spring(m_antenna, m_antennaVel, antennaRest, 160.f, 3.2f, dt);
    m_antenna = std::clamp(m_antenna, -0.6f, 0.6f);

    // The screen color fades between moods instead of switching instantly
    sf::Color target = screenColor();
    float k = std::min(1.f, dt * 5.f);
    m_glow[0] += (target.r - m_glow[0]) * k;
    m_glow[1] += (target.g - m_glow[1]) * k;
    m_glow[2] += (target.b - m_glow[2]) * k;
}

void Pet::updateParticles(float dt) {
    for (auto& p : m_particles) p.update(dt);
    m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(),
                                     [](const Particle& p) { return p.isDead(); }),
                      m_particles.end());
}

// ---------------------------------------------------------------- draw

void Pet::draw(sf::RenderTarget& target) const {
    // Breathing: squash and stretch (slower when asleep). Landing makes it squash a bit more.
    float speed = (m_mood == Mood::Sleeping) ? 1.2f : 2.5f;
    float breath = std::sin(m_time * speed) * 0.035f;
    float stretch = std::clamp(-m_jumpVelocity / 3000.f, -0.08f, 0.08f);
    float squash = std::clamp(m_squash, -0.15f, 0.15f);
    float reach = (m_action == IdleAction::Stretch) ? actionCurve() : 0.f;   // stretching = taller and thinner
    float sx = 1.f + breath - stretch + squash - reach * 0.035f;
    float sy = 1.f - breath + stretch - squash * 1.2f + reach * 0.07f;

    // Everything below is drawn around (0,0) = center of the body, with feet on the ground
    sf::RenderStates states;
    states.transform.translate(m_basePos + sf::Vector2f(0.f, m_jumpOffset + m_radius * (1.f - sy)));
    states.transform.scale(sx, sy);

    if (m_useImages) {
        drawImagePet(target, sx, sy);
        if (m_mood == Mood::Eating && !m_hasMoodTex[static_cast<int>(Mood::Eating)]) drawCookie(target, states);
        for (const auto& p : m_particles) p.draw(target);
        return;
    }

    if (m_style == Style::Robot) {
        if (m_use3D) drawRobot3D(target, sx, sy);
        else drawRobot(target, states);
        for (const auto& p : m_particles) p.draw(target);
        return;
    }

    // Feet
    drawTexture(target, states, m_footTex, {-24.f, 58.f});
    drawTexture(target, states, m_footTex, { 24.f, 58.f});

    drawEars(target, states);
    drawArms(target, states);
    drawFluffyBody(target, states);

    // Soft blush on the cheeks (stronger when happy)
    sf::Color cheek = CHEEK;
    cheek.a = (m_mood == Mood::Happy || m_mood == Mood::Waving) ? 230 : 160;
    drawTexture(target, states, m_softTex, {-44.f, 14.f}, {0.5f, 0.5f}, 0.f, cheek, {0.28f, 0.2f});
    drawTexture(target, states, m_softTex, { 44.f, 14.f}, {0.5f, 0.5f}, 0.f, cheek, {0.28f, 0.2f});

    drawEyes(target, states);
    drawMouth(target, states);
    if (m_mood == Mood::Eating) drawCookie(target, states);
    if (m_mood == Mood::Waving) drawArms(target, states, true);

    for (const auto& p : m_particles) p.draw(target);
}

void Pet::drawImagePet(sf::RenderTarget& target, float sx, float sy) const {
    // Pick the picture for the current mood (fall back to idle), or the blink picture while blinking
    int idx = static_cast<int>(m_mood == Mood::Waving ? Mood::Happy : m_mood);   // no separate waving picture
    const sf::Texture* tex = m_hasMoodTex[idx] ? &m_moodTex[idx] : &m_moodTex[static_cast<int>(Mood::Idle)];
    bool awake = m_mood == Mood::Idle || m_mood == Mood::Hungry;
    if (awake && m_blinkLeft > 0.f && m_hasBlink) tex = &m_blinkTex;

    // A still picture comes alive with motion: breathing, tilting (spring-smoothed), jumping
    float tilt = m_tilt;

    sf::Vector2u size = tex->getSize();
    float k = m_imageHeight / static_cast<float>(size.y);
    sf::Sprite sprite(*tex);
    sprite.setOrigin(size.x / 2.f, static_cast<float>(size.y));          // pivot at the feet
    sprite.setPosition(m_basePos + sf::Vector2f(0.f, m_radius + m_jumpOffset));
    sprite.setRotation(tilt);
    sprite.setScale(k * sx, k * sy);
    if (m_mood == Mood::Sleeping) sprite.setColor(sf::Color(205, 205, 235));   // moonlight tint
    target.draw(sprite);
}

void Pet::drawFluffyBody(sf::RenderTarget& target, const sf::RenderStates& states) const {
    drawTexture(target, states, m_bodyTex, {0.f, -4.f});
}

void Pet::drawEars(sf::RenderTarget& target, const sf::RenderStates& states) const {
    float wiggle = (m_mood == Mood::Hungry) ? std::sin(m_time * 10.f) * 6.f : std::sin(m_time * 1.5f) * 3.f;
    for (float side : {-1.f, 1.f}) {
        sf::RenderStates ear = states;
        ear.transform.translate(side * 42.f, -56.f).rotate(side * (20.f + wiggle));
        drawTexture(target, ear, m_earTex, {0.f, 0.f});
        drawTexture(target, ear, m_softTex, {0.f, -1.f}, {0.5f, 0.5f}, 0.f, EAR_INSIDE, {0.2f, 0.2f});
    }
}

void Pet::drawArms(sf::RenderTarget& target, const sf::RenderStates& states, bool wavingArmOnly) const {
    // Each arm hangs from a shoulder and rotates around it (positive angle = clockwise in SFML).
    // The angles are springs (see updateSprings), so the arms swing smoothly into each pose.
    bool waving = m_mood == Mood::Waving;
    for (float side : {-1.f, 1.f}) {
        if (waving && (side > 0.f) != wavingArmOnly) continue;   // the waving arm is drawn last, in front
        if (!waving && wavingArmOnly) return;
        float a = m_armAngle[side > 0.f ? 1 : 0];
        sf::RenderStates arm = states;
        arm.transform.translate(side * 52.f, 0.f).rotate(-side * a);
        drawTexture(target, arm, m_armTex, {0.f, 0.f}, {0.5f, 0.25f});
    }
}

void Pet::drawEyes(sf::RenderTarget& target, const sf::RenderStates& states) const {
    const float eyeX = 26.f, eyeY = -12.f;

    for (float side : {-1.f, 1.f}) {
        sf::Vector2f c(side * eyeX, eyeY);

        if (m_mood == Mood::Sleeping) {                    // closed: ‿ ‿
            draw::arc(target, states, c + sf::Vector2f(0.f, -4.f), 10.f, 20.f, 160.f, 4.f, INK);
            continue;
        }
        if (m_mood == Mood::Happy || m_mood == Mood::Eating || m_mood == Mood::Waving) {   // happy: ^ ^
            draw::arc(target, states, c + sf::Vector2f(0.f, 6.f), 11.f, 200.f, 340.f, 4.5f, INK);
            continue;
        }

        // Shiny bead eyes, like on a plush toy. The whole bead shifts a bit toward the mouse.
        float open = eyeOpenness();
        float size = (m_mood == Mood::Hungry) ? 13.5f : 11.f;   // bigger pleading eyes when hungry
        sf::Vector2f e = c + m_look * 3.f;
        if (open < 0.35f) {
            draw::arc(target, states, e + sf::Vector2f(0.f, -6.f), 9.f, 30.f, 150.f, 3.5f, INK);
            continue;
        }
        draw::circle(target, states, e + sf::Vector2f(0.f, 1.5f), size + 1.5f, sf::Color(0, 0, 0, 40), {0.95f, 1.05f}); // soft shadow
        draw::circle(target, states, e, size, sf::Color(30, 24, 42), {0.92f, 1.05f * open});
        draw::circle(target, states, e + sf::Vector2f(0.f, size * 0.35f), size * 0.6f, sf::Color(85, 62, 120), {1.1f, 0.6f}); // depth glow
        sf::Vector2f shine = e - m_look * 2.f;   // highlight stays on the "lit" side
        draw::circle(target, states, shine + sf::Vector2f(-size * 0.32f, -size * 0.38f), size * 0.36f, sf::Color(255, 255, 255, 240));
        draw::circle(target, states, shine + sf::Vector2f(size * 0.35f, size * 0.3f), size * 0.14f, sf::Color(255, 255, 255, 200));
    }
}

void Pet::drawMouth(sf::RenderTarget& target, const sf::RenderStates& states) const {
    sf::Vector2f c(0.f, 14.f);
    switch (m_mood) {
    case Mood::Idle:
        draw::arc(target, states, c + sf::Vector2f(-6.f, 0.f), 6.f, 10.f, 170.f, 3.5f, INK);  // cat-like "w" mouth
        draw::arc(target, states, c + sf::Vector2f( 6.f, 0.f), 6.f, 10.f, 170.f, 3.5f, INK);
        break;
    case Mood::Waving:
    case Mood::Happy: {
        sf::ConvexShape open;                                // open D-shaped smile
        const int n = 16;
        open.setPointCount(n + 1);
        for (int i = 0; i <= n; ++i) {
            float a = draw::PI * i / n;
            open.setPoint(i, c + sf::Vector2f(std::cos(a) * 13.f, std::sin(a) * 13.f));
        }
        open.setFillColor(sf::Color(120, 40, 60));
        target.draw(open, states);
        draw::circle(target, states, c + sf::Vector2f(0.f, 8.f), 6.f, sf::Color(255, 120, 140), {1.f, 0.6f});
        break;
    }
    case Mood::Hungry:
        draw::arc(target, states, c + sf::Vector2f(0.f, 10.f), 9.f, 210.f, 330.f, 3.5f, INK);  // small frown
        break;
    case Mood::Eating: {
        float chomp = (std::sin(m_time * 18.f) + 1.f) / 2.f;   // opens and closes fast
        draw::circle(target, states, c + sf::Vector2f(0.f, 4.f), 9.f, sf::Color(120, 40, 60), {1.f, 0.2f + chomp * 0.8f});
        break;
    }
    case Mood::Sleeping:
        draw::circle(target, states, c + sf::Vector2f(0.f, 4.f), 5.f + std::sin(m_time * 1.2f) * 1.5f, sf::Color(120, 40, 60));
        break;
    }
}

void Pet::drawCookie(sf::RenderTarget& target, const sf::RenderStates& states) const {
    float left = std::max(0.f, m_moodTimer / 2.2f);          // cookie gets smaller as it's eaten
    sf::Vector2f c(0.f, 42.f);
    float r = 8.f + 10.f * left;
    draw::circle(target, states, c, r, sf::Color(215, 160, 90));
    draw::circle(target, states, c + sf::Vector2f(-r * 0.4f, -r * 0.3f), r * 0.18f, sf::Color(90, 55, 30));
    draw::circle(target, states, c + sf::Vector2f( r * 0.35f, r * 0.1f), r * 0.16f, sf::Color(90, 55, 30));
    draw::circle(target, states, c + sf::Vector2f(-r * 0.05f, r * 0.45f), r * 0.14f, sf::Color(90, 55, 30));
}
