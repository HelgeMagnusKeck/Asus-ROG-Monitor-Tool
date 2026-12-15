#pragma once

#include <algorithm>

// Points, sizes and rectangles: integer ones for screen and widget
// coordinates, float ones for painting.
namespace rog::ui {

struct Point {
    int x = 0;
    int y = 0;

    constexpr Point() = default;
    constexpr Point(int px, int py) : x(px), y(py) {}

    constexpr Point operator+(const Point& o) const { return { x + o.x, y + o.y }; }
    constexpr Point operator-(const Point& o) const { return { x - o.x, y - o.y }; }
    constexpr bool operator==(const Point& o) const { return x == o.x && y == o.y; }
};

struct PointF {
    float x = 0.0f;
    float y = 0.0f;

    constexpr PointF() = default;
    constexpr PointF(float px, float py) : x(px), y(py) {}

    constexpr PointF operator+(const PointF& o) const { return { x + o.x, y + o.y }; }
    constexpr PointF operator-(const PointF& o) const { return { x - o.x, y - o.y }; }
};

struct Size {
    int width = 0;
    int height = 0;

    constexpr Size() = default;
    constexpr Size(int w, int h) : width(w), height(h) {}

    constexpr bool operator==(const Size& o) const { return width == o.width && height == o.height; }
};

// right() and bottom() are the last column and row inside the rectangle.
struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    constexpr Rect() = default;
    constexpr Rect(int px, int py, int w, int h) : x(px), y(py), width(w), height(h) {}

    constexpr int left() const { return x; }
    constexpr int top() const { return y; }
    constexpr int right() const { return x + width - 1; }
    constexpr int bottom() const { return y + height - 1; }
    constexpr bool isEmpty() const { return width <= 0 || height <= 0; }
    constexpr Point center() const { return { x + width / 2, y + height / 2 }; }
    constexpr bool contains(const Point& p) const { return p.x >= x && p.x < x + width && p.y >= y && p.y < y + height; }
};

// right() and bottom() are the far edges.
struct RectF {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr RectF() = default;
    constexpr RectF(float px, float py, float w, float h) : x(px), y(py), width(w), height(h) {}

    constexpr float right() const { return x + width; }
    constexpr float bottom() const { return y + height; }
    constexpr RectF adjusted(float dl, float dt, float dr, float db) const
    {
        return { x + dl, y + dt, width - dl + dr, height - dt + db };
    }
};

} // namespace rog::ui
