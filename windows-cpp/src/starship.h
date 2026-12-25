#pragma once
#include <QPainter>

inline constexpr int defaultShipBrightness = 35;

void drawStarship(QPainter &p, const QRect &bounds, double angle, const QColor &background,
                  int brightness = defaultShipBrightness);
