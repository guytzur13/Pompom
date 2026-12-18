#include "Particle.h"
#include "Draw.h"
#include <cmath>

Particle::Particle(Type type, sf::Vector2f position, sf::Vector2f velocity, float lifetime, float size)
    : m_type(type), m_position(position), m_velocity(velocity), m_lifetime(lifetime), m_size(size) {}

void Particle::update(float dt) {
    m_age += dt;
    if (m_type == Type::Crumb || m_type == Type::Spark) {
        m_velocity.y += 600.f * dt;                       // crumbs fall
    } else {
        m_position.x += std::sin(m_age * 4.f) * 20.f * dt; // hearts and Z's wobble upward
    }
    m_position += m_velocity * dt;
}

void Particle::draw(sf::RenderTarget& target) const {
    float life = 1.f - m_age / m_lifetime;            // 1 -> 0
    sf::RenderStates states;
    states.transform.translate(m_position);

    switch (m_type) {
    case Type::Heart: {
        float s = m_size * (0.6f + 0.4f * (1.f - life)); // grows a little while fading
        sf::Color pink = draw::withAlpha(sf::Color(255, 105, 150), life);
        // A heart = a diamond + two circles on its upper edges
        sf::RectangleShape square({s, s});
        square.setOrigin(s / 2.f, s / 2.f);
        square.setRotation(45.f);
        square.setFillColor(pink);
        target.draw(square, states);
        float h = s / std::sqrt(2.f);
        draw::circle(target, states, {-h / 2.f, -h / 2.f}, s / 2.f, pink);
        draw::circle(target, states, { h / 2.f, -h / 2.f}, s / 2.f, pink);
        break;
    }
    case Type::Zzz: {
        float s = m_size * (0.5f + 0.5f * (1.f - life));
        sf::Color blue = draw::withAlpha(sf::Color(120, 130, 220), life);
        float t = s * 0.18f;
        draw::line(target, states, {-s / 2, -s / 2}, { s / 2, -s / 2}, t, blue);
        draw::line(target, states, { s / 2, -s / 2}, {-s / 2,  s / 2}, t, blue);
        draw::line(target, states, {-s / 2,  s / 2}, { s / 2,  s / 2}, t, blue);
        break;
    }
    case Type::Spark:   // little electric sparks while the robot is charging
        draw::circle(target, states, {0.f, 0.f}, m_size * 2.2f, draw::withAlpha(sf::Color(120, 240, 255), life * 0.35f));
        draw::circle(target, states, {0.f, 0.f}, m_size, draw::withAlpha(sf::Color(230, 255, 255), life));
        break;
    case Type::Crumb:
        draw::circle(target, states, {0.f, 0.f}, m_size, draw::withAlpha(sf::Color(190, 130, 70), life));
        break;
    }
}
