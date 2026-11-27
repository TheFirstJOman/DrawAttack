#ifndef DRAWATTACK_UI_THEME_HPP
#define DRAWATTACK_UI_THEME_HPP
// DRAWATTACK_UI_POLISH_V025
// All drawables are cached for the process lifetime. cpp3ds submits vertex
// pointers to Citro3D, so stack-local Shape/Text objects must not be drawn.
#include <cpp3ds/Graphics/RectangleShape.hpp>
#include <cpp3ds/Graphics/Text.hpp>
#include <cpp3ds/Graphics/RenderTarget.hpp>
#include <map>
#include <string>
#include <tuple>

namespace DrawAttack { namespace ui {
inline cpp3ds::Color paper() { return cpp3ds::Color(247,243,233); }
inline cpp3ds::Color ink() { return cpp3ds::Color(31,38,54); }
inline cpp3ds::Color coral() { return cpp3ds::Color(238,105,84); }
inline cpp3ds::Color teal() { return cpp3ds::Color(57,142,136); }
inline cpp3ds::Color gold() { return cpp3ds::Color(226,174,67); }
inline cpp3ds::Color muted() { return cpp3ds::Color(103,113,127); }

inline unsigned int colorKey(const cpp3ds::Color& color) {
    return (static_cast<unsigned int>(color.r) << 24) |
           (static_cast<unsigned int>(color.g) << 16) |
           (static_cast<unsigned int>(color.b) << 8) |
            static_cast<unsigned int>(color.a);
}

// cpp3ds/Citro3D consumes vertex-array memory after draw() has returned.
// Keep each unique rectangle alive and unchanged for the life of the app.
typedef std::tuple<float, float, float, float, unsigned int> RectKey;
inline std::map<RectKey, cpp3ds::RectangleShape*>& rectangleCache() {
    static std::map<RectKey, cpp3ds::RectangleShape*>* cache =
        new std::map<RectKey, cpp3ds::RectangleShape*>();
    return *cache;
}

inline void rect(cpp3ds::RenderTarget& target, float x, float y, float w, float h,
                 const cpp3ds::Color& color) {
    const RectKey key(x, y, w, h, colorKey(color));
    std::map<RectKey, cpp3ds::RectangleShape*>& cache = rectangleCache();
    std::map<RectKey, cpp3ds::RectangleShape*>::iterator found = cache.find(key);
    if (found == cache.end()) {
        cpp3ds::RectangleShape* shape =
            new cpp3ds::RectangleShape(cpp3ds::Vector2f(w, h));
        shape->setPosition(x, y);
        shape->setFillColor(color);
        found = cache.insert(std::make_pair(key, shape)).first;
    }
    target.draw(*found->second);
}

inline void panel(cpp3ds::RenderTarget& target, float x, float y, float w, float h,
                  const cpp3ds::Color& fill, const cpp3ds::Color& accent) {
    rect(target,x+3.f,y+4.f,w,h,cpp3ds::Color(30,36,51,35));
    rect(target,x,y,w,h,ink());
    rect(target,x+2.f,y+2.f,w-4.f,h-4.f,fill);
    rect(target,x+2.f,y+2.f,5.f,h-4.f,accent);
}

// Text is keyed by its full content and visual properties. Dynamic labels
// (such as the room count) therefore get a fresh vertex buffer when changed,
// while repeated frames reuse a persistent Text object.
typedef std::tuple<std::string, float, float, unsigned int, unsigned int, bool> TextKey;
inline std::map<TextKey, cpp3ds::Text*>& textCache() {
    static std::map<TextKey, cpp3ds::Text*>* cache =
        new std::map<TextKey, cpp3ds::Text*>();
    return *cache;
}

inline void label(cpp3ds::RenderTarget& target, const std::string& value,
                  float x, float y, unsigned int size,
                  const cpp3ds::Color& color, bool bold=false) {
    const TextKey key(value, x, y, size, colorKey(color), bold);
    std::map<TextKey, cpp3ds::Text*>& cache = textCache();
    std::map<TextKey, cpp3ds::Text*>::iterator found = cache.find(key);
    if (found == cache.end()) {
        cpp3ds::Text* text = new cpp3ds::Text();
        text->setString(value);
        text->setCharacterSize(size);
        text->setFillColor(color);
        if (bold) text->setStyle(cpp3ds::Text::Bold);
        text->setPosition(x, y);
        found = cache.insert(std::make_pair(key, text)).first;
    }
    target.draw(*found->second);
}

// Draw the shared segmented frame. The top display uses coral/teal/gold;
// the lower display reverses the first two accents to match the menu palette.
inline void gameFrame(cpp3ds::RenderTarget& target, float x, float y,
                      float width, float height, bool bottomPalette=false) {
    const cpp3ds::Color sideRule(225, 217, 201);
    const cpp3ds::Color footerRule(235, 229, 216);
    const float innerWidth = width - 4.f;
    const float railX = x + 2.f;

    rect(target, x, y, width, 4.f, ink());
    rect(target, x, y + height - 4.f, width, 4.f, ink());
    rect(target, x, y, 4.f, height, ink());
    rect(target, x + width - 4.f, y, 4.f, height, ink());

    rect(target, x + 1.f, y + 4.f, 2.f, height - 8.f, sideRule);
    rect(target, x + width - 3.f, y + 4.f, 2.f, height - 8.f, sideRule);
    rect(target, railX, y + height - 3.f, innerWidth, 2.f, footerRule);

    const float first = bottomPalette ? innerWidth * (76.f / 320.f)
                                      : innerWidth * (92.f / 400.f);
    const float second = bottomPalette ? innerWidth * (28.f / 320.f)
                                       : innerWidth * (34.f / 400.f);
    const float third = bottomPalette ? innerWidth * (18.f / 320.f)
                                      : innerWidth * (22.f / 400.f);
    const cpp3ds::Color primary = bottomPalette ? teal() : coral();
    const cpp3ds::Color secondary = bottomPalette ? coral() : teal();

    rect(target, railX, y + 1.f, first, 2.f, primary);
    rect(target, railX + first, y + 1.f, second, 2.f, secondary);
    rect(target, railX + first + second, y + 1.f, third, 2.f, gold());
}

inline void topBase(cpp3ds::RenderTarget& target) {
    rect(target,0,0,400,240,paper());
    gameFrame(target,0.f,0.f,400.f,240.f,false);
    rect(target,18,22,2,194,cpp3ds::Color(225,217,201));
    rect(target,380,22,2,194,cpp3ds::Color(225,217,201));
}

inline void bottomBase(cpp3ds::RenderTarget& target) {
    rect(target,0,0,320,240,cpp3ds::Color(239,234,222));
    rect(target,0,0,320,5,ink());
    rect(target,0,0,76,5,teal());
    rect(target,76,0,28,5,coral());
    rect(target,104,0,18,5,gold());
    rect(target,0,231,320,9,cpp3ds::Color(229,222,207));
}
} }
#endif
