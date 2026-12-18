#pragma once
#include <SFML/Graphics.hpp>

// Procedural "plush" textures.
// When the app starts we paint fluffy shapes pixel by pixel: a softly lit 3D-looking core,
// then thousands of individual fur strands on top. The result is turned into an sf::Texture,
// so during the game it costs nothing extra to draw.
namespace fur {

// Supersampling: textures are painted at 3x and drawn at 1/3 scale - sharp even in a big Retina Dock icon.
constexpr float SUPERSAMPLE = 3.f;

// A fluffy ellipse with half-sizes rx, ry (in screen pixels).
// furLength = how far strands stick out; density = strands per square pixel.
sf::Texture makeFluffyBlob(float rx, float ry, sf::Color base, float furLength, float density, unsigned seed);

// A smooth, glossy 3D shape (plastic or metal), lit like a studio render.
// roundness: 2 = ellipsoid, higher = closer to a rounded box. specular = how shiny.
sf::Texture makeGlossyShape(float rx, float ry, sf::Color base, float roundness, float specular);

// The robot's face: dark recessed glass with reflections and a thin plastic lip
sf::Texture makeScreen(float rx, float ry, float roundness);

// A shaded metal tube (vertical), with `grooves` rings - for arms and the antenna
sf::Texture makeCylinder(float radius, float length, sf::Color base, int grooves);

// A white circle that fades out softly at the edge (for blush, shadows, glows). Tint it with setColor.
sf::Texture makeSoftCircle(unsigned radius);

}
