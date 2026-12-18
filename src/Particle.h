#pragma once
#include <SFML/Graphics.hpp>

// A tiny effect that floats around for a while and then disappears:
// hearts when you pet Pompom, Z's when it sleeps, crumbs when it eats.
class Particle {
public:
    enum class Type { Heart, Zzz, Crumb, Spark };

    Particle(Type type, sf::Vector2f position, sf::Vector2f velocity, float lifetime, float size);

    void update(float dt);
    void draw(sf::RenderTarget& target) const;
    bool isDead() const { return m_age >= m_lifetime; }

private:
    Type m_type;
    sf::Vector2f m_position;
    sf::Vector2f m_velocity;
    float m_lifetime;
    float m_age = 0.f;
    float m_size;
};
