#pragma once
#include <QIcon>
#include <QString>

// The SVG artwork is drawn in the Uhlix colors.  For every other theme the
// colors are swapped by role when the icon is drawn.
QIcon themedIcon(const QString &resourcePath);
