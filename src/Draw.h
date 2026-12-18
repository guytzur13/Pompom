#pragma once
// Small drawing helpers: thick lines and arcs with round ends.
// Everything is drawn with plain SFML shapes, so the project needs no image or font files.
#include <SFML/Graphics.hpp>
#include <cmath>

namespace draw {

constexpr float PI = 3.14159265f;

inline void circle(sf::RenderTarget& target, const sf::RenderStates& states,
                   sf::Vector2f center, float radius, sf::Color color,
                   sf::Vector2f scale = {1.f, 1.f}) {
    sf::CircleShape c(radius, 40);
    c.setOrigin(radius, radius);
    c.setPosition(center);
    c.setScale(scale);
    c.setFillColor(color);
    target.draw(c, states);
}

inline void line(sf::RenderTarget& target, const sf::RenderStates& states,
                 sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color color) {
    sf::Vector2f d = b - a;
    float len = std::sqrt(d.x * d.x + d.y * d.y);
    sf::RectangleShape r({len, thickness});
    r.setOrigin(0.f, thickness / 2.f);
    r.setPosition(a);
    r.setRotation(std::atan2(d.y, d.x) * 180.f / PI);
    r.setFillColor(color);
    target.draw(r, states);
    circle(target, states, a, thickness / 2.f, color);   // round caps
    circle(target, states, b, thickness / 2.f, color);
}

// Angles in degrees. In SFML y points down, so 0..180 is the LOWER half (a smile).
inline void arc(sf::RenderTarget& target, const sf::RenderStates& states,
                sf::Vector2f center, float radius, float startDeg, float endDeg,
                float thickness, sf::Color color, int segments = 24) {
    sf::VertexArray strip(sf::TriangleStrip);
    float inner = radius - thickness / 2.f;
    float outer = radius + thickness / 2.f;
    for (int i = 0; i <= segments; ++i) {
        float t = (startDeg + (endDeg - startDeg) * i / segments) * PI / 180.f;
        sf::Vector2f dir(std::cos(t), std::sin(t));
        strip.append(sf::Vertex(center + dir * inner, color));
        strip.append(sf::Vertex(center + dir * outer, color));
    }
    target.draw(strip, states);
    float s = startDeg * PI / 180.f, e = endDeg * PI / 180.f;
    circle(target, states, center + sf::Vector2f(std::cos(s), std::sin(s)) * radius, thickness / 2.f, color);
    circle(target, states, center + sf::Vector2f(std::cos(e), std::sin(e)) * radius, thickness / 2.f, color);
}

// A lightning bolt (charging symbol), centered, roughly size x size
inline void bolt(sf::RenderTarget& target, const sf::RenderStates& states, sf::Vector2f c, float size, sf::Color color) {
    sf::ConvexShape b(6);
    const sf::Vector2f pts[6] = {{0.1f, -0.5f}, {-0.3f, 0.05f}, {-0.02f, 0.05f}, {-0.1f, 0.5f}, {0.3f, -0.08f}, {0.02f, -0.08f}};
    for (int i = 0; i < 6; ++i) b.setPoint(i, c + pts[i] * size);
    b.setFillColor(color);
    target.draw(b, states);
}

inline sf::Color withAlpha(sf::Color c, float alpha01) {
    c.a = static_cast<sf::Uint8>(std::max(0.f, std::min(1.f, alpha01)) * 255.f);
    return c;
}

} // namespace draw
