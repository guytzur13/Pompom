#pragma once
#include <SFML/Graphics.hpp>
#include <string>

// Loads a character picture (PNG/JPG) and prepares it for the game:
//  - if the picture has a plain background (white, gray...) instead of transparency, it is removed automatically
//  - empty space around the character is cropped, so every picture is scaled the same way
//  - mipmaps are generated so a big 1024px image still looks smooth when drawn small
bool loadCharacterImage(const std::string& path, sf::Texture& out);
