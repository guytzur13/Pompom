#include "Robot3D.h"
#include "Draw.h"
#include <cmath>
#include <iostream>

namespace {

// Region of the canvas the robot can occupy, relative to its body center (room for jumps, raised arms, antenna)
const float REGION_LEFT = -100.f, REGION_TOP = -165.f, REGION_W = 200.f, REGION_H = 245.f;

const char* VERTEX_SHADER = R"(
#version 120
varying vec2 v_canvas;   // canvas coordinates of this pixel
void main() {
    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
    v_canvas = gl_MultiTexCoord0.xy;
    gl_FrontColor = gl_Color;
}
)";

// ---------------------------------------------------------------------------------------------
// The robot, in 3D. World units = canvas units; y points UP; origin = body center; +z toward you.
// ---------------------------------------------------------------------------------------------
const char* FRAGMENT_SHADER = R"(
#version 120
varying vec2 v_canvas;

uniform vec2  u_origin;
uniform float u_jump;
uniform vec2  u_squash;
uniform float u_spin;
uniform vec3  u_head;          // yaw, pitch, roll
uniform vec2  u_arms;          // left, right
uniform float u_sway;
uniform vec3  u_glow;
uniform float u_battery;
uniform vec3  u_batteryColor;
uniform sampler2D u_face;
uniform sampler2D u_decal;     // "POMPOM" printed on the back
uniform vec3  u_faceLight;     // light the glowing face throws onto the plastic around the screen
uniform vec3  u_antennaLight;  // light from the antenna bulb

const float GROUND = -70.0;
const vec3 CAMERA = vec3(0.0, 0.0, 520.0);

// ---------------- shapes ----------------
vec2 rot2(vec2 v, float a) { float c = cos(a), s = sin(a); return vec2(c * v.x - s * v.y, s * v.x + c * v.y); }

float superXY(vec2 p, vec2 ab, float n) { return pow(pow(abs(p.x) / ab.x, n) + pow(abs(p.y) / ab.y, n), 1.0 / n); }
float sdSuperEllipsoid(vec3 p, vec3 r, float n) {
    float xy = superXY(p.xy, r.xy, n);
    return (sqrt(xy * xy + (p.z / r.z) * (p.z / r.z)) - 1.0) * min(r.x, min(r.y, r.z));
}
float sdSuperPrism(vec2 p, vec2 ab, float n) { return (superXY(p, ab, n) - 1.0) * min(ab.x, ab.y); }
float sdEllipsoid(vec3 p, vec3 r) { float k0 = length(p / r); float k1 = length(p / (r * r)); return k0 * (k0 - 1.0) / k1; }
float sdCapsule(vec3 p, vec3 a, vec3 b, float r) {
    vec3 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
    return length(pa - ba * h) - r;
}
float sdRoundCylY(vec3 p, float ra, float hh, float rb) {
    vec2 d = vec2(length(p.xz) - ra + rb, abs(p.y) - hh + rb);
    return min(max(d.x, d.y), 0.0) + length(max(d, 0.0)) - rb;
}
vec2 opU(vec2 a, vec2 b) { return a.x < b.x ? a : b; }

// world -> robot space (jump, squash, spin)
vec3 toRobot(vec3 p) {
    p.y -= u_jump;
    p.y = (p.y - GROUND) / u_squash.y + GROUND;
    p.xz /= u_squash.x;
    p.xz = rot2(p.xz, u_spin);
    return p;
}
// robot space -> head space (origin = head center). The head pivots on the neck.
vec3 toHead(vec3 q) {
    vec3 h = q - vec3(0.0, -12.0, 0.0);
    h.xy = rot2(h.xy, u_head.z);
    h.xz = rot2(h.xz, u_head.x);
    h.yz = rot2(h.yz, u_head.y);
    return h - vec3(0.0, 38.0, 0.0);
}
vec3 armDir(float side, float a) { return vec3(side * sin(a), -cos(a), 0.0); }

// Materials: 1 white plastic, 2 dark metal, 3 screen glass, 4 battery glass, 5 antenna light
vec2 map(vec3 p) {
    vec3 q = toRobot(p);

    vec3 b = q - vec3(0.0, -36.0, 0.0);
    float shell = sdSuperEllipsoid(b, vec3(34.0, 27.0, 24.0), 2.3);
    float panelArea = max(sdSuperPrism(b.xy - vec2(0.0, -3.0), vec2(16.5, 10.0), 4.0), -b.z);
    float bodyShell = max(shell, -panelArea);
    bodyShell = max(bodyShell, -(length(vec2(shell, b.z + 4.0)) - 0.5));   // body seam
    vec2 res = vec2(bodyShell, 1.0);
    res = opU(res, vec2(max(shell + 1.5, panelArea), 4.0));

    res = opU(res, vec2(max(sdEllipsoid(q - vec3(-18.0, -62.0, 2.0), vec3(15.0, 9.5, 13.0)), -(q.y + 69.5)), 1.0));
    res = opU(res, vec2(max(sdEllipsoid(q - vec3( 18.0, -62.0, 2.0), vec3(15.0, 9.5, 13.0)), -(q.y + 69.5)), 1.0));
    res = opU(res, vec2(sdRoundCylY(q - vec3(0.0, -13.0, 0.0), 16.5, 6.0, 3.0), 2.0));

    vec3 sl = vec3(-31.0, -27.0, 0.0), sr = vec3(31.0, -27.0, 0.0);
    vec3 dl = armDir(-1.0, u_arms.x), dr = armDir(1.0, u_arms.y);
    res = opU(res, vec2(length(q - sl) - 8.0, 2.0));
    res = opU(res, vec2(length(q - sr) - 8.0, 2.0));
    res = opU(res, vec2(sdCapsule(q, sl, sl + dl * 28.0, 4.3), 2.0));
    res = opU(res, vec2(sdCapsule(q, sr, sr + dr * 28.0, 4.3), 2.0));
    res = opU(res, vec2(length(q - (sl + dl * 33.0)) - 9.5, 1.0));
    res = opU(res, vec2(length(q - (sr + dr * 33.0)) - 9.5, 1.0));

    vec3 h = toHead(q);
    float hs = sdSuperEllipsoid(h, vec3(58.0, 44.0, 34.0), 2.5);
    float scr = max(sdSuperPrism(h.xy - vec2(0.0, -2.0), vec2(46.0, 32.0), 2.7), -h.z);
    float headShell = max(hs, -scr);
    headShell = max(headShell, -(length(vec2(hs, h.z + 6.0)) - 0.55));    // seam where the front and back halves meet
    res = opU(res, vec2(headShell, 1.0));
    res = opU(res, vec2(max(hs + 1.3, scr), 3.0));
    // Two little screws on the back of the head (with a slot)
    for (int i = 0; i < 2; i++) {
        vec3 c = vec3(i == 0 ? -22.0 : 22.0, 12.0, -30.6);
        float screw = max(length(h - c) - 2.7, hs - 0.35);
        vec3 d = abs(h - c);
        screw = max(screw, -(max(d.x - 2.0, d.y - 0.35)));
        res = opU(res, vec2(screw, 2.0));
    }

    vec3 base = vec3(0.0, 38.0, 0.0);
    vec3 dir = vec3(sin(u_sway), cos(u_sway), 0.0);
    res = opU(res, vec2(sdCapsule(h, base, base + dir * 24.0, 1.9), 2.0));
    res = opU(res, vec2(length(h - (base + dir * 26.0)) - 6.0, 5.0));

    res.x *= 0.8 * min(u_squash.x, u_squash.y);   // shapes are approximate: step carefully
    return res;
}

vec3 calcNormal(vec3 p) {
    vec2 e = vec2(0.03, -0.03);
    return normalize(e.xyy * map(p + e.xyy).x + e.yyx * map(p + e.yyx).x +
                     e.yxy * map(p + e.yxy).x + e.xxx * map(p + e.xxx).x);
}

float softShadow(vec3 ro, vec3 rd) {
    float res = 1.0, t = 0.5;
    for (int i = 0; i < 40; i++) {
        float h = map(ro + rd * t).x;
        res = min(res, 9.0 * h / t);
        t += clamp(h, 0.3, 6.0);
        if (res < 0.002 || t > 220.0) break;
    }
    return clamp(res, 0.0, 1.0);
}

float ambientOcclusion(vec3 p, vec3 n) {
    float occ = 0.0, total = 0.0, w = 1.0;
    for (int i = 1; i <= 5; i++) {
        float h = 1.2 * float(i);
        occ += (h - map(p + n * h).x) * w;
        total += h * w;
        w *= 0.75;
    }
    return clamp(1.0 - 1.5 * occ / total, 0.0, 1.0);
}

// ---------------- the studio ----------------
const vec3 KEY_DIR  = vec3(-0.5395, 0.6081, 0.5494);   // normalize(-0.55, 0.62, 0.56)
const vec3 KEY_COL  = vec3(2.7, 2.6, 2.45);
const vec3 FILL_DIR = vec3(0.8554, 0.1006, 0.5032);
const vec3 FILL_COL = vec3(0.55, 0.62, 0.8);
const vec3 RIM_DIR  = vec3(0.3624, 0.5695, -0.7377);
const vec3 RIM_COL  = vec3(1.4, 1.45, 1.55);

vec3 environment(vec3 r, float rough) {
    float w = 0.02 + rough * 0.35;
    vec3 c = mix(vec3(0.16, 0.15, 0.15), vec3(0.70, 0.73, 0.80), smoothstep(-0.25 - w, 0.05 + w, r.y));
    c = mix(c, vec3(1.05, 1.06, 1.1), smoothstep(0.1, 0.85 + w, r.y));
    c += KEY_COL * smoothstep(0.93 - w, 0.955, dot(r, KEY_DIR)) * 1.6;
    c += vec3(2.0, 2.05, 2.2) * smoothstep(0.975 - w, 0.985, dot(r, FILL_DIR)) * 0.8;
    return c;
}
float ggx(float nh, float rough) {
    float a2 = rough * rough * rough * rough;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    return a2 / (3.14159 * d * d);
}
vec3 toneMap(vec3 x) {
    x *= 0.78;
    x = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    return pow(clamp(x, 0.0, 1.0), vec3(1.0 / 2.2));
}

vec3 shade(vec3 p, vec3 rd, float m) {
    vec3 albedo; float rough; vec3 f0; float diffAmt = 1.0;
    if (m < 1.5)      { albedo = vec3(0.80, 0.82, 0.86); rough = 0.30; f0 = vec3(0.045); }
    else if (m < 2.5) { albedo = vec3(0.035, 0.042, 0.065); rough = 0.26; f0 = vec3(0.06, 0.06, 0.07); }
    else if (m < 3.5) { albedo = vec3(0.002, 0.0025, 0.004); rough = 0.03; f0 = vec3(0.018, 0.018, 0.022); }
    else if (m < 4.5) { albedo = vec3(0.008, 0.01, 0.016); rough = 0.08; f0 = vec3(0.04); }
    else              { albedo = vec3(0.10); rough = 0.10; f0 = vec3(0.05); }     // dark glossy bulb, lit from inside

    vec3 n = calcNormal(p);
    vec3 v = -rd;
    float nv = max(dot(n, v), 0.001);
    vec3 fres = f0 + (1.0 - f0) * pow(1.0 - nv, 5.0) * (1.0 - rough * 0.7);
    float ao = ambientOcclusion(p, n);
    vec3 pos = p + n * 0.15;

    bool plastic = m < 1.5;
    vec3 q = toRobot(p);
    vec3 h = toHead(q);

    // "POMPOM" printed on the back of the body
    if (plastic) {
        vec3 b = q - vec3(0.0, -36.0, 0.0);
        if (b.z < -6.0 && abs(b.x) < 20.0 && abs(b.y - 4.0) < 5.0) {
            vec2 uv = vec2(0.5 - b.x / 36.0, 0.5 + (b.y - 4.0) / 7.0);
            float ink = texture2D(u_decal, uv).a * smoothstep(-6.0, -14.0, b.z);
            albedo = mix(albedo, vec3(0.10, 0.11, 0.14), ink);
        }
    }

    vec3 diffuse = mix(vec3(0.20, 0.18, 0.17), vec3(0.62, 0.66, 0.74), n.y * 0.5 + 0.5) * (0.9 * ao);
    float keyShadow = softShadow(pos, KEY_DIR);
    float ndl = dot(n, KEY_DIR);
    float wrap = plastic ? 0.35 : 0.2;   // light wraps further around soft plastic
    diffuse += KEY_COL * clamp((ndl + wrap) / (1.0 + wrap), 0.0, 1.0) * keyShadow;
    if (plastic) {
        // Subsurface scattering: light enters the plastic and comes out a little warmer near the shadow line
        float band = smoothstep(-0.45, 0.0, ndl) * (1.0 - smoothstep(0.0, 0.5, ndl));
        diffuse += vec3(1.0, 0.72, 0.62) * band * 0.55;

        // The glowing face lights up the white frame around the screen
        float scr = sdSuperPrism(h.xy - vec2(0.0, -2.0), vec2(46.0, 32.0), 2.7);
        float nearScreen = exp(-max(scr, 0.0) / 4.5) * smoothstep(-4.0, 14.0, h.z);
        diffuse += u_faceLight * nearScreen * 2.2;

        // The antenna bulb lights the top of the head
        vec3 bulb = vec3(0.0, 38.0, 0.0) + vec3(sin(u_sway), cos(u_sway), 0.0) * 26.0;
        float dist = length(bulb - h);
        diffuse += u_antennaLight * (120.0 / (dist * dist + 60.0)) * clamp(n.y * 0.7 + 0.3, 0.0, 1.0);
    }
    diffuse += FILL_COL * clamp(dot(n, FILL_DIR), 0.0, 1.0) * (0.5 + 0.5 * ao);
    diffuse += RIM_COL * clamp(dot(n, RIM_DIR), 0.0, 1.0) * 0.6;

    vec3 col = albedo * diffuse * diffAmt * (1.0 - fres);
    col += environment(reflect(rd, n), rough) * fres * (0.35 + 0.65 * ao);
    vec3 hv = normalize(KEY_DIR + v);
    col += KEY_COL * fres * ggx(max(dot(n, hv), 0.0), rough) * clamp(dot(n, KEY_DIR), 0.0, 1.0) * keyShadow * 0.25;
    return col;
}

// Light that the robot gives off by itself (added after tone mapping so colors stay exactly as designed)
vec3 emissive(vec3 p, float m) {
    vec3 q = toRobot(p);
    if (m > 2.5 && m < 3.5) {                       // the face, projected onto the screen glass
        vec3 h = toHead(q);
        vec2 uv = vec2(h.x / 46.0 * 0.5 + 0.5, 0.5 + (h.y + 2.0) / 32.0 * 0.5);
        return texture2D(u_face, uv).rgb;
    }
    if (m > 3.5 && m < 4.5) {                       // battery bars
        vec2 b = q.xy - vec2(0.0, -39.0);
        vec3 e = vec3(0.0);
        for (int i = 0; i < 4; i++) {
            if (float(i) < u_battery) {
                vec2 d = abs(b - vec2(-9.0 + 6.0 * float(i), 0.0)) - vec2(2.2, 4.5);
                float box = max(d.x, d.y);
                e += u_batteryColor * (smoothstep(0.5, -0.3, box) + 0.35 * exp(-max(box, 0.0) / 2.0));
            }
        }
        return e;
    }
    if (m > 4.5) return u_glow * 1.1;               // antenna light
    return vec3(0.0);
}

void main() {
    vec3 target = vec3(v_canvas.x - u_origin.x, -(v_canvas.y - u_origin.y), 0.0);
    vec3 ro = CAMERA;
    vec3 rd = normalize(target - CAMERA);

    // Only march where the ray passes through the robot's bounding sphere - most pixels are empty space
    vec3 oc = ro - vec3(0.0, 12.0 + u_jump, 0.0);
    float bq = dot(oc, rd);
    float disc = bq * bq - (dot(oc, oc) - 118.0 * 118.0);
    float mat = 0.0;
    float t = 0.0;
    if (disc > 0.0) {
        float sq = sqrt(disc);
        t = -bq - sq;
        float tMax = -bq + sq;
        for (int i = 0; i < 160; i++) {
            vec2 h = map(ro + rd * t);
            if (h.x < 0.02) { mat = h.y; break; }
            t += h.x;
            if (t > tMax) break;
        }
    }

    if (mat > 0.5) {
        vec3 p = ro + rd * t;
        vec3 col = toneMap(shade(p, rd, mat)) + emissive(p, mat);
        gl_FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
        return;
    }

    // No robot here: maybe a soft shadow on the floor
    if (rd.y < 0.0) {
        float tg = (GROUND - ro.y) / rd.y;
        vec3 g = ro + rd * tg;
        if (length(g.xz) < 95.0) {
            float sky = 1.0 - softShadow(g + vec3(0.0, 0.5, 0.0), normalize(vec3(-0.2, 1.0, 0.3)));
            float contact = exp(-max(map(g).x, 0.0) / 6.0);
            float a = clamp(sky * 0.30 + contact * 0.28, 0.0, 0.55);
            gl_FragColor = vec4(0.05, 0.06, 0.10, a);
            return;
        }
    }
    gl_FragColor = vec4(0.0);
}
)";

sf::Glsl::Vec3 toVec3(sf::Color c) { return {c.r / 255.f, c.g / 255.f, c.b / 255.f}; }

} // namespace

bool Robot3D::load() {
    if (!sf::Shader::isAvailable()) return false;
    if (!m_shader.loadFromMemory(VERTEX_SHADER, FRAGMENT_SHADER)) {
        std::cerr << "Pompom: 3D shader didn't compile - using the 2D robot instead\n";
        return false;
    }
    makeDecal();
    m_ready = true;
    return true;
}

void Robot3D::makeDecal() {
    // Six letters drawn with rounded strokes (no font file needed). Each letter lives in a 1 x 1 box.
    m_decal.create(720, 140);
    m_decal.setSmooth(true);
    m_decal.clear(sf::Color::Transparent);
    sf::RenderStates st;
    st.transform.translate(20.f, 15.f).scale(110.f, 110.f);
    const float w = 0.14f;   // stroke width
    const sf::Color ink = sf::Color::White;
    auto P = [&](float x) {
        draw::line(m_decal, st, {x, 1.f}, {x, 0.f}, w, ink);
        draw::line(m_decal, st, {x, 0.f}, {x + 0.35f, 0.f}, w, ink);
        draw::line(m_decal, st, {x, 0.52f}, {x + 0.35f, 0.52f}, w, ink);
        draw::arc(m_decal, st, {x + 0.35f, 0.26f}, 0.26f, -90.f, 90.f, w, ink);
    };
    auto O = [&](float x) { draw::arc(m_decal, st, {x + 0.42f, 0.5f}, 0.46f, 0.f, 360.f, w, ink, 48); };
    auto M = [&](float x) {
        draw::line(m_decal, st, {x, 1.f}, {x, 0.f}, w, ink);
        draw::line(m_decal, st, {x, 0.f}, {x + 0.42f, 0.62f}, w, ink);
        draw::line(m_decal, st, {x + 0.42f, 0.62f}, {x + 0.84f, 0.f}, w, ink);
        draw::line(m_decal, st, {x + 0.84f, 0.f}, {x + 0.84f, 1.f}, w, ink);
    };
    P(0.f); O(0.85f); M(2.0f); P(3.15f); O(4.0f); M(5.15f);
    m_decal.display();
}

void Robot3D::render(sf::RenderTarget& target, const State& s, float pxPerUnit, const sf::Texture& face) {
    if (!m_ready) return;
    if (pxPerUnit != m_canvasPx) {
        m_canvas.create(static_cast<unsigned>(REGION_W * pxPerUnit), static_cast<unsigned>(REGION_H * pxPerUnit));
        m_canvas.setSmooth(true);
        m_canvasPx = pxPerUnit;
    }

    m_shader.setUniform("u_origin", s.origin);
    m_shader.setUniform("u_jump", s.jump);
    m_shader.setUniform("u_squash", sf::Glsl::Vec2(s.squashX, s.squashY));
    m_shader.setUniform("u_spin", s.spin);
    m_shader.setUniform("u_head", sf::Glsl::Vec3(s.headYaw, s.headPitch, s.headRoll));
    m_shader.setUniform("u_arms", sf::Glsl::Vec2(s.armLeft, s.armRight));
    m_shader.setUniform("u_sway", s.antennaSway);
    m_shader.setUniform("u_glow", toVec3(s.glow));
    m_shader.setUniform("u_battery", s.battery);
    m_shader.setUniform("u_batteryColor", toVec3(s.batteryColor));
    m_shader.setUniform("u_face", face);
    m_shader.setUniform("u_decal", m_decal.getTexture());
    m_shader.setUniform("u_faceLight", toVec3(s.faceLight));
    m_shader.setUniform("u_antennaLight", toVec3(s.antennaLight));

    // One rectangle covering the robot's region; each corner carries its canvas coordinates for the shader
    float left = s.origin.x + REGION_LEFT, top = s.origin.y + REGION_TOP;
    float w = static_cast<float>(m_canvas.getSize().x), h = static_cast<float>(m_canvas.getSize().y);
    sf::VertexArray quad(sf::Quads, 4);
    quad[0] = sf::Vertex({0.f, 0.f}, sf::Color::White, {left, top});
    quad[1] = sf::Vertex({w, 0.f}, sf::Color::White, {left + REGION_W, top});
    quad[2] = sf::Vertex({w, h}, sf::Color::White, {left + REGION_W, top + REGION_H});
    quad[3] = sf::Vertex({0.f, h}, sf::Color::White, {left, top + REGION_H});

    m_canvas.clear(sf::Color::Transparent);
    m_canvas.draw(quad, &m_shader);
    m_canvas.display();
    m_canvas.generateMipmap();   // clean, smooth downscaling to the final size

    // The canvas holds premultiplied colors (drawn over transparent), so blend it as such
    sf::Sprite sprite(m_canvas.getTexture());
    sprite.setPosition(left, top);
    sprite.setScale(1.f / pxPerUnit, 1.f / pxPerUnit);
    sf::RenderStates states;
    states.blendMode = sf::BlendMode(sf::BlendMode::One, sf::BlendMode::OneMinusSrcAlpha);
    target.draw(sprite, states);
}
