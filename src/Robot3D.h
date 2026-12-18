#pragma once
#include <SFML/Graphics.hpp>

// Real-time 3D rendering of the robot, on the graphics card (GPU).
//
// The robot is described as a 3D shape by a "signed distance function" inside a GLSL shader.
// For every pixel, the GPU shoots a ray from a perspective camera into the scene and marches
// along it until it hits the robot, then lights that point like a 3D studio: soft shadows
// (including the shadows parts cast on each other), ambient occlusion, reflections of studio
// softboxes in the plastic, metal and glass, and a soft shadow on the "floor".
//
// Because it's real 3D, the robot can turn its head toward you and spin all the way around.
// The glowing face is drawn by normal 2D code into a texture, and the shader "projects" it onto the glass.
class Robot3D {
public:
    // Everything that changes from frame to frame (all angles in radians, sizes in canvas units)
    struct State {
        sf::Vector2f origin;     // canvas position of the robot's body center (when standing on the ground)
        float jump = 0.f;        // how high it is in the air
        float squashX = 1.f, squashY = 1.f;
        float spin = 0.f;        // whole-body turn around the vertical axis
        float headYaw = 0.f, headPitch = 0.f, headRoll = 0.f;
        float armLeft = 0.f, armRight = 0.f;   // 0 = hanging down, bigger = raised sideways
        float antennaSway = 0.f;
        sf::Color glow;          // antenna light color
        float battery = 4.f;     // how many battery bars are lit (0..4)
        sf::Color batteryColor;
        sf::Color faceLight;     // light the face throws on the plastic around the screen
        sf::Color antennaLight;  // light the antenna bulb throws on the head
    };

    // Compiles the shader. Returns false if this computer can't run it (then the app uses the 2D robot).
    bool load();

    // Renders the robot into `target` (in canvas coordinates). pxPerUnit = render resolution:
    // higher is sharper and slower. The result is drawn scaled down, so edges come out smooth.
    void render(sf::RenderTarget& target, const State& state, float pxPerUnit, const sf::Texture& face);

private:
    void makeDecal();            // paints "POMPOM" for the back of the body

    sf::Shader m_shader;
    sf::RenderTexture m_decal;
    sf::RenderTexture m_canvas;
    float m_canvasPx = 0.f;
    bool m_ready = false;
};
