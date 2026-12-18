#include "FurTexture.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace fur {
namespace {

struct RGB { float r, g, b; };

RGB lerp(RGB a, RGB b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

// A float RGBA image with premultiplied alpha, so we can stack thousands of soft strokes correctly.
class Canvas {
public:
    Canvas(int w, int h) : m_w(w), m_h(h), m_px(static_cast<size_t>(w) * h * 4, 0.f) {}

    void blend(int x, int y, RGB c, float a) {
        if (x < 0 || y < 0 || x >= m_w || y >= m_h || a <= 0.f) return;
        float* p = &m_px[(static_cast<size_t>(y) * m_w + x) * 4];
        float keep = 1.f - a;
        p[0] = c.r * a + p[0] * keep;
        p[1] = c.g * a + p[1] * keep;
        p[2] = c.b * a + p[2] * keep;
        p[3] = a + p[3] * keep;
    }

    // A small anti-aliased round brush stamp
    void dab(float x, float y, float radius, RGB c, float a) {
        int x0 = static_cast<int>(std::floor(x - radius - 1)), x1 = static_cast<int>(std::ceil(x + radius + 1));
        int y0 = static_cast<int>(std::floor(y - radius - 1)), y1 = static_cast<int>(std::ceil(y + radius + 1));
        for (int py = y0; py <= y1; ++py)
            for (int px = x0; px <= x1; ++px) {
                float dx = px + 0.5f - x, dy = py + 0.5f - y;
                float coverage = std::clamp(radius + 0.5f - std::sqrt(dx * dx + dy * dy), 0.f, 1.f);
                if (coverage > 0.f) blend(px, py, c, a * coverage);
            }
    }

    sf::Texture toTexture() const {
        sf::Image img;
        img.create(m_w, m_h, sf::Color::Transparent);
        for (int y = 0; y < m_h; ++y)
            for (int x = 0; x < m_w; ++x) {
                const float* p = &m_px[(static_cast<size_t>(y) * m_w + x) * 4];
                float a = p[3];
                if (a <= 0.001f) continue;
                auto ch = [&](float v) { return static_cast<sf::Uint8>(std::clamp(v / a, 0.f, 1.f) * 255.f); };
                img.setPixel(x, y, sf::Color(ch(p[0]), ch(p[1]), ch(p[2]), static_cast<sf::Uint8>(std::min(a, 1.f) * 255.f)));
            }
        sf::Texture tex;
        tex.loadFromImage(img);
        tex.setSmooth(true);
        return tex;
    }

private:
    int m_w, m_h;
    std::vector<float> m_px;
};

// Fake 3D lighting for a point on the ellipse. (nx, ny) are in -1..1 inside the shape.
RGB shade(RGB base, float nx, float ny) {
    float nz = std::sqrt(std::max(0.f, 1.f - nx * nx - ny * ny));
    // Light comes from the upper left, slightly toward the viewer
    float diffuse = std::max(0.f, -0.42f * nx - 0.58f * ny + 0.70f * nz);
    float k = 0.74f + 0.38f * diffuse;
    if (ny > 0.f) k *= 1.f - 0.16f * ny * ny;              // darker underneath (ambient occlusion)
    RGB c{base.r * k, base.g * k, base.b * k};
    float rim = std::pow(1.f - nz, 3.f);                    // warm glow at the edges, like light through fur
    c = lerp(c, RGB{1.f, 0.85f, 0.9f}, rim * 0.12f);
    return {std::min(c.r, 1.f), std::min(c.g, 1.f), std::min(c.b, 1.f)};
}

} // namespace

sf::Texture makeFluffyBlob(float rx, float ry, sf::Color baseColor, float furLength, float density, unsigned seed) {
    const float S = SUPERSAMPLE;
    float rxs = rx * S, rys = ry * S, furS = furLength * S;
    float pad = furS * 1.8f + 4.f;
    int w = static_cast<int>(std::ceil(2.f * (rxs + pad)));
    int h = static_cast<int>(std::ceil(2.f * (rys + pad)));
    float cx = w / 2.f, cy = h / 2.f;

    RGB base{baseColor.r / 255.f, baseColor.g / 255.f, baseColor.b / 255.f};
    Canvas canvas(w, h);
    std::mt19937 rng(seed);
    auto rnd = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };

    // 1) Solid lit core, a bit smaller than the final shape (the fur fills the rest)
    const float core = 0.93f;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float nx = (x + 0.5f - cx) / rxs, ny = (y + 0.5f - cy) / rys;
            float d = std::sqrt(nx * nx + ny * ny);
            float coverage = std::clamp((core - d) * std::min(rxs, rys), 0.f, 1.f);
            if (coverage > 0.f) canvas.blend(x, y, shade(base, nx / core, ny / core), coverage);
        }

    // 2) Fur strands
    int count = static_cast<int>(density * rx * ry * 3.14159f);
    for (int i = 0; i < count; ++i) {
        float angle = rnd(0.f, 6.28318f);
        float r = std::pow(rnd(0.f, 1.f), 0.38f) * 0.98f;   // more strands near the edge
        float nx = std::cos(angle) * r, ny = std::sin(angle) * r;
        float nz = std::sqrt(std::max(0.f, 1.f - r * r));

        // Strands grow outward from the surface, pulled a little down by gravity, with some randomness
        float dx = nx / rxs, dy = ny / rys;
        float len = std::sqrt(dx * dx + dy * dy);
        sf::Vector2f dir = (len > 1e-6f) ? sf::Vector2f(dx / len, dy / len) : sf::Vector2f(0.f, 1.f);
        dir.y += 0.28f;
        float jitter = rnd(-0.4f, 0.4f);
        dir = {dir.x * std::cos(jitter) - dir.y * std::sin(jitter), dir.x * std::sin(jitter) + dir.y * std::cos(jitter)};
        float dl = std::sqrt(dir.x * dir.x + dir.y * dir.y);
        dir /= dl;

        // Strands facing the viewer look short; strands on the silhouette look long
        float length = furS * (0.3f + 0.95f * (1.f - nz)) * rnd(0.65f, 1.2f);
        float curl = rnd(-0.04f, 0.04f);

        float variation = rnd(0.88f, 1.06f);
        RGB root = shade(base, nx, ny);
        root = {root.r * variation, root.g * variation, root.b * variation};
        RGB tip = lerp(root, RGB{1.f, 1.f, 1.f}, 0.3f);

        sf::Vector2f p(cx + nx * rxs, cy + ny * rys);
        const float step = 0.7f;
        int steps = std::max(2, static_cast<int>(length / step));
        for (int s = 0; s < steps; ++s) {
            float t = static_cast<float>(s) / steps;
            float radius = S * 0.75f * (1.f - 0.6f * t);
            float alpha = 0.85f * std::pow(1.f - t, 0.7f);
            canvas.dab(p.x, p.y, radius, lerp(root, tip, t), alpha * 0.55f);
            p += dir * step;
            dir = {dir.x * std::cos(curl) - dir.y * std::sin(curl), dir.x * std::sin(curl) + dir.y * std::cos(curl)};
        }
    }
    return canvas.toTexture();
}

// ------------------------------------------------------------------ 3D plastic & metal

namespace {

float smoothstep(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

struct Vec3 { float x, y, z; };
Vec3 normalize3(Vec3 v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return {v.x / l, v.y / l, v.z / l};
}
float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// A small "studio" lighting setup, like in 3D animation:
//  key light  - warm, from the upper left (the main light)
//  fill light - cool and weak, from the right (so shadows aren't black)
//  rim light  - from behind, lights the outline so the shape pops from the background
//  bounce     - warm light reflected from the "floor" onto the underside
// plus ambient occlusion (surfaces facing away are a bit darker) and two specular layers:
// a sharp highlight and a softbox reflection, which is what makes plastic look like plastic.
RGB studioLight(RGB base, Vec3 n, float specular) {
    const Vec3 key = normalize3({-0.5f, -0.7f, 0.6f});
    const Vec3 fill = normalize3({0.75f, -0.15f, 0.55f});
    float keyD = std::max(0.f, dot3(n, key));
    float fillD = std::max(0.f, dot3(n, fill));
    float ao = 0.55f + 0.45f * n.z;

    RGB c{0.f, 0.f, 0.f};
    auto add = [&](RGB light, float k) { c.r += base.r * light.r * k; c.g += base.g * light.g * k; c.b += base.b * light.b * k; };
    add({0.92f, 0.95f, 1.f}, 0.36f * ao);                                   // ambient (sky)
    add({1.f, 0.97f, 0.93f}, 0.84f * keyD);                                 // key
    add({0.85f, 0.9f, 1.f}, 0.24f * fillD);                                 // fill
    add({1.f, 0.92f, 0.88f}, 0.20f * std::max(0.f, n.y) * (1.f - n.z));     // floor bounce
    float rim = std::pow(1.f - n.z, 2.5f) * std::clamp(0.4f - n.y * 0.6f, 0.f, 1.f) * 0.35f;
    c.r += rim * 0.9f; c.g += rim * 0.95f; c.b += rim;                      // rim light

    Vec3 h = normalize3({key.x, key.y, key.z + 1.f});
    float nh = std::max(0.f, dot3(n, h));
    float spec = std::pow(nh, 90.f) * 0.9f + std::pow(nh, 12.f) * 0.10f;
    float softbox = smoothstep(0.955f, 0.985f, dot3(n, key)) * 0.45f;
    float s = (spec + softbox) * specular;
    c.r += s; c.g += s; c.b += s;

    auto tone = [](float v) { return std::min(1.f, v / (1.f + 0.12f * v) * 1.08f); };   // gentle highlight roll-off
    return {tone(c.r), tone(c.g), tone(c.b)};
}

float superDistance(float u, float v, float n) {
    return std::pow(std::pow(std::fabs(u), n) + std::pow(std::fabs(v), n), 1.f / n);
}

} // namespace

sf::Texture makeGlossyShape(float rx, float ry, sf::Color baseColor, float roundness, float specular) {
    const float S = SUPERSAMPLE;
    float rxs = rx * S, rys = ry * S;
    int w = static_cast<int>(std::ceil(2.f * rxs + 4.f)), h = static_cast<int>(std::ceil(2.f * rys + 4.f));
    float cx = w / 2.f, cy = h / 2.f;
    RGB base{baseColor.r / 255.f, baseColor.g / 255.f, baseColor.b / 255.f};

    // The shape is a real 3D "superellipsoid": a height field z(u, v) that bulges toward the viewer.
    // Its normals come from the slope of that height field, which is what the lighting needs.
    float depth = std::min(rxs, rys) * 0.9f;
    auto height = [&](float u, float v) {
        float d = superDistance(u, v, roundness);
        return d >= 1.f ? 0.f : depth * std::pow(1.f - std::pow(d, 2.2f), 1.f / 2.2f);
    };

    Canvas canvas(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float px = x + 0.5f - cx, py = y + 0.5f - cy;
            float u = px / rxs, v = py / rys;
            float d = superDistance(u, v, roundness);
            float coverage = std::clamp((1.f - d) * std::min(rxs, rys), 0.f, 1.f);
            if (coverage <= 0.f) continue;

            const float e = 0.75f;   // slope measured over a fraction of a pixel
            float dzdx = (height((px + e) / rxs, v) - height((px - e) / rxs, v)) / (2.f * e);
            float dzdy = (height(u, (py + e) / rys) - height(u, (py - e) / rys)) / (2.f * e);
            Vec3 n = normalize3({-dzdx, -dzdy, 1.f});
            canvas.blend(x, y, studioLight(base, n, specular), coverage);
        }
    return canvas.toTexture();
}

sf::Texture makeScreen(float rx, float ry, float roundness) {
    const float S = SUPERSAMPLE;
    float rxs = rx * S, rys = ry * S;
    int w = static_cast<int>(std::ceil(2.f * rxs + 4.f)), h = static_cast<int>(std::ceil(2.f * rys + 4.f));
    float cx = w / 2.f, cy = h / 2.f;

    Canvas canvas(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float u = (x + 0.5f - cx) / rxs, v = (y + 0.5f - cy) / rys;
            float d = superDistance(u, v, roundness);
            float coverage = std::clamp((1.f - d) * std::min(rxs, rys), 0.f, 1.f);
            if (coverage <= 0.f) continue;

            // Dark glass, a touch lighter at the top where it reflects the "sky"
            RGB c = lerp(RGB{0.035f, 0.04f, 0.06f}, RGB{0.10f, 0.11f, 0.15f}, std::clamp(0.45f - v * 0.45f, 0.f, 1.f));
            // The screen sits recessed in the head: the upper inner edge is in shadow
            float recess = smoothstep(0.75f, 1.f, d) * std::clamp(0.6f - v * 0.8f, 0.f, 1.f);
            c = {c.r * (1.f - 0.7f * recess), c.g * (1.f - 0.7f * recess), c.b * (1.f - 0.7f * recess)};
            // A curved reflection band across the glass, and a small bright reflection of the key light
            float band = std::exp(-std::pow((v - (-0.55f + 0.32f * u * u)) / 0.11f, 2.f)) * smoothstep(1.f, 0.55f, std::fabs(u)) * 0.11f;
            float spot = std::exp(-((u + 0.58f) * (u + 0.58f) / 0.012f + (v + 0.58f) * (v + 0.58f) / 0.006f)) * 0.45f;
            c = lerp(c, RGB{1.f, 1.f, 1.f}, std::min(1.f, band + spot));
            // Thin plastic lip around the glass: lit from above, so the bottom lip catches light
            float lip = smoothstep(0.95f, 0.985f, d);
            RGB lipColor = v > 0.f ? RGB{0.72f, 0.75f, 0.80f} : RGB{0.30f, 0.32f, 0.37f};
            c = lerp(c, lipColor, lip);
            canvas.blend(x, y, c, coverage);
        }
    return canvas.toTexture();
}

sf::Texture makeCylinder(float radius, float length, sf::Color baseColor, int grooves) {
    const float S = SUPERSAMPLE;
    float rs = radius * S, ls = length * S;
    int w = static_cast<int>(std::ceil(2.f * rs + 2.f)), h = static_cast<int>(std::ceil(ls));
    float cx = w / 2.f;
    RGB base{baseColor.r / 255.f, baseColor.g / 255.f, baseColor.b / 255.f};

    Canvas canvas(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float t = (x + 0.5f - cx) / rs;                       // -1..1 across the tube
            float coverage = std::clamp((1.f - std::fabs(t)) * rs, 0.f, 1.f);
            if (coverage <= 0.f) continue;
            Vec3 n{t, 0.f, std::sqrt(std::max(0.f, 1.f - t * t))};
            RGB c = studioLight(base, n, 0.9f);
            // Grooves between segments: a dark line with a lit edge right below it
            for (int g = 1; g <= grooves; ++g) {
                float dist = (static_cast<float>(y) / h - static_cast<float>(g) / (grooves + 1)) * length;
                if (std::fabs(dist) < 0.7f) c = {c.r * 0.45f, c.g * 0.45f, c.b * 0.45f};
                else if (dist >= 0.7f && dist < 1.5f) c = lerp(c, RGB{1.f, 1.f, 1.f}, 0.18f);
            }
            canvas.blend(x, y, c, coverage);
        }
    return canvas.toTexture();
}

sf::Texture makeSoftCircle(unsigned radius) {
    unsigned size = radius * 2;
    sf::Image img;
    img.create(size, size, sf::Color::Transparent);
    for (unsigned y = 0; y < size; ++y)
        for (unsigned x = 0; x < size; ++x) {
            float dx = (x + 0.5f - radius) / radius, dy = (y + 0.5f - radius) / radius;
            float d = std::sqrt(dx * dx + dy * dy);
            float a = std::clamp(1.f - d, 0.f, 1.f);
            a = a * a * (3.f - 2.f * a);                    // smoothstep fade
            img.setPixel(x, y, sf::Color(255, 255, 255, static_cast<sf::Uint8>(a * 255.f)));
        }
    sf::Texture tex;
    tex.loadFromImage(img);
    tex.setSmooth(true);
    return tex;
}

} // namespace fur
