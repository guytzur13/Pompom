#include "ImageLoader.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <queue>
#include <vector>

namespace {

float colorDistance(sf::Color a, sf::Color b) {
    float dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
    return std::sqrt(dr * dr + dg * dg + db * db);
}

// Flood-fill from the picture's border: every pixel connected to the edge that looks like the
// background color becomes transparent. Pixels inside the character are never touched.
void removePlainBackground(sf::Image& img) {
    sf::Vector2u size = img.getSize();
    const int w = static_cast<int>(size.x), h = static_cast<int>(size.y);
    if (w < 2 || h < 2) return;                          // empty or tiny picture: nothing to do

    sf::Color corners[4] = {img.getPixel(0, 0), img.getPixel(w - 1, 0), img.getPixel(0, h - 1), img.getPixel(w - 1, h - 1)};
    for (auto& c : corners)
        if (c.a < 250) return;                           // already transparent - nothing to do
    for (auto& c : corners)
        if (colorDistance(c, corners[0]) > 40.f) return; // no plain background - leave it alone

    sf::Color bg = corners[0];
    const float tolerance = 38.f;
    std::vector<unsigned char> removed(static_cast<size_t>(w) * h, 0);
    std::queue<std::pair<int, int>> todo;
    auto tryAdd = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        size_t i = static_cast<size_t>(y) * w + x;
        if (removed[i]) return;
        if (colorDistance(img.getPixel(x, y), bg) > tolerance) return;
        removed[i] = 1;
        todo.push({x, y});
    };
    for (int x = 0; x < w; ++x) { tryAdd(x, 0); tryAdd(x, h - 1); }
    for (int y = 0; y < h; ++y) { tryAdd(0, y); tryAdd(w - 1, y); }
    while (!todo.empty()) {
        auto [x, y] = todo.front();
        todo.pop();
        tryAdd(x + 1, y); tryAdd(x - 1, y); tryAdd(x, y + 1); tryAdd(x, y - 1);
    }

    // Apply: removed pixels become transparent; pixels touching them fade a little (soft edge, no white halo)
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            size_t i = static_cast<size_t>(y) * w + x;
            sf::Color c = img.getPixel(x, y);
            if (removed[i]) { c.a = 0; img.setPixel(x, y, c); continue; }
            bool edge = false;
            for (int dy = -1; dy <= 1 && !edge; ++dy)
                for (int dx = -1; dx <= 1 && !edge; ++dx) {
                    int nx = x + dx, ny = y + dy;
                    if (nx >= 0 && ny >= 0 && nx < w && ny < h && removed[static_cast<size_t>(ny) * w + nx]) edge = true;
                }
            if (edge) {
                float closeness = 1.f - std::min(colorDistance(c, bg) / (tolerance * 3.f), 1.f);
                c.a = static_cast<sf::Uint8>(c.a * (1.f - 0.7f * closeness));
                img.setPixel(x, y, c);
            }
        }
}

// Cut away fully transparent margins
sf::Image cropToContent(const sf::Image& img) {
    sf::Vector2u size = img.getSize();
    int minX = size.x, minY = size.y, maxX = -1, maxY = -1;
    for (unsigned y = 0; y < size.y; ++y)
        for (unsigned x = 0; x < size.x; ++x)
            if (img.getPixel(x, y).a > 10) {
                minX = std::min<int>(minX, x); maxX = std::max<int>(maxX, x);
                minY = std::min<int>(minY, y); maxY = std::max<int>(maxY, y);
            }
    if (maxX < 0) return img;
    sf::Image out;
    out.create(maxX - minX + 1, maxY - minY + 1, sf::Color::Transparent);
    out.copy(img, 0, 0, sf::IntRect(minX, minY, maxX - minX + 1, maxY - minY + 1));
    return out;
}

} // namespace

bool loadCharacterImage(const std::string& path, sf::Texture& out) {
    if (!std::filesystem::exists(path)) return false;   // optional pictures may simply not exist
    sf::Image img;
    if (!img.loadFromFile(path)) return false;
    removePlainBackground(img);
    sf::Image cropped = cropToContent(img);
    if (!out.loadFromImage(cropped)) return false;
    out.setSmooth(true);
    out.generateMipmap();
    return true;
}
