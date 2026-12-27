#include "icontheme.h"
#include "colors.h"

#include <QBuffer>
#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>

namespace {

struct Ramp { QString light, base, dark; };
struct IconScheme { Ramp mint, coral, blue, accent, gold, silver; QString shade; };

// A ramp built from one terminal palette color.
Ramp ramp(const char *hex) {
    const QColor c(hex);
    return { c.lighter(115).name(), c.name(), c.darker(120).name() };
}

const Ramp SILVER       = {"#d4dee8", "#c0cedd", "#9fabb7"};
const Ramp GOLD         = {"#ffd88a", "#ffc553", "#d4a445"};
const Ramp BLUE         = {"#b1d8ff", "#8dc5ff", "#75a4d4"};
const Ramp CORAL        = {"#ffafab", "#ff8984", "#d4726e"};

// Light, Dark, Nord, Dracula and Solarized Light are taken from the approved
// icon review sheet; the others follow each theme's terminal palette.
const QHash<QString, IconScheme> &schemes() {
    static const QHash<QString, IconScheme> all = [] {
        const IconScheme light = {
            {"#76d8b8", "#36c596", "#2da47c"}, {"#ef8189", "#e74652", "#c03a44"},
            {"#87c0f1", "#4fa3eb", "#4287c3"}, {"#f4b87b", "#ef973d", "#c67d33"},
            {"#efba67", "#e79a20", "#c0801b"}, {"#a3b1c0", "#778ca3", "#637487"}, "#6c553b"};
        QHash<QString, IconScheme> h;
        h["Light"] = light;
        h["Solarized Light"] = light;
        h["Dark"] = {{"#a0e9cb", "#73dfb3", "#5fb995"}, CORAL, BLUE,
                     {"#bad3ff", "#99bfff", "#7f9fd4"}, GOLD, SILVER, "#966035"};
        h["Nord"] = {{"#c0e4cd", "#a3d8b6", "#87b397"}, {"#f8b8bf", "#f597a1", "#cb7d86"},
                     {"#bedaff", "#9fc8ff", "#84a6d4"}, {"#aed4df", "#88c0d0", "#719fad"},
                     GOLD, SILVER, "#966035"};
        h["Dracula"] = {{"#88fca5", "#50fa7b", "#42d066"}, {"#ffa9a9", "#ff8181", "#d46b6b"},
                        {"#b0f0fe", "#8be9fd", "#73c1d2"}, {"#d2b6fb", "#bd93f9", "#9d7acf"},
                        GOLD, SILVER, "#966035"};
        //                      mint            coral           blue            accent          gold
        h["Solarized Dark"] = {ramp("#9fb300"), ramp("#e5534b"), ramp("#268bd2"), ramp("#2aa198"), ramp("#c99a06"), SILVER, "#7a5c00"};
        h["Monokai"]        = {ramp("#a6e22e"), ramp("#f92672"), ramp("#66d9e8"), ramp("#fd971f"), ramp("#e6db74"), SILVER, "#8a6a2f"};
        h["One Dark"]       = {ramp("#98c379"), ramp("#e06c75"), ramp("#61afef"), ramp("#c678dd"), ramp("#e5c07b"), SILVER, "#8a6d3b"};
        h["Gruvbox Dark"]   = {ramp("#b8bb26"), ramp("#fb4934"), ramp("#83a598"), ramp("#fe8019"), ramp("#fabd2f"), SILVER, "#8f5a12"};
        h["Campbell"]       = {ramp("#16c60c"), ramp("#e74856"), ramp("#3b78ff"), ramp("#61d6d6"), ramp("#d9b100"), SILVER, "#7d6600"};
        h["PowerShell"]     = {ramp("#3ddc84"), ramp("#ff6b78"), ramp("#5aa9ff"), ramp("#b4a0ff"), ramp("#f2d35b"), SILVER, "#8a7424"};
        return h;
    }();
    return all;
}

// Replace each Uhlix color in the artwork with the theme's color for its role.
QByteArray recolor(const QByteArray &svg, const IconScheme &s) {
    QHash<QString, QString> map;
    auto role = [&map](const Ramp &to, const char *light, const char *base, const char *dark) {
        map[light] = to.light;
        map[base]  = to.base;
        map[dark]  = to.dark;
    };
    role(s.mint,   "#9de7d0", "#6fdbba", "#5cb69a");
    role(s.coral,  "#f7b087", "#f38b4f", "#ca7342");
    role(s.blue,   "#a0b8cd", "#7397b5", "#5f7d96");
    role(s.accent, "#ffcaa0", "#ffb173", "#d4935f");
    role(s.accent, "#efb085", "#e88b4c", "#c1733f");   // folders
    role(s.gold,   "#ffc694", "#ffab62", "#d48e51");
    role(s.silver, "#d0d8e1", "#bac6d3", "#9aa4af");
    map["#966035"] = s.shade;

    static const QRegularExpression hex("#[0-9a-fA-F]{6}(?![0-9a-fA-F])");
    const QString text = QString::fromUtf8(svg);
    QString out;
    qsizetype done = 0;
    for (auto it = hex.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        out += text.mid(done, m.capturedStart() - done);
        out += map.value(m.captured().toLower(), m.captured());
        done = m.capturedEnd();
    }
    out += text.mid(done);
    return out.toUtf8();
}

class ThemedIconEngine : public QIconEngine {
public:
    explicit ThemedIconEngine(const QString &path) : m_path(path) {}

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
        // QIcon derives the disabled and selected looks from the normal one.
        return QIcon(render(size)).pixmap(size, 1.0, mode, state);
    }

    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state,
                         qreal scale) override {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        const QSize device = size * scale;    // size is in logical pixels
#else
        const QSize device = size;            // size is already in device pixels
#endif
        QPixmap pm = pixmap(device, mode, state);
        pm.setDevicePixelRatio(scale);
        return pm;
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode,
               QIcon::State state) override {
        const qreal dpr = painter->device()->devicePixelRatioF();
        painter->drawPixmap(rect, pixmap(rect.size() * dpr, mode, state));
    }

    QIconEngine *clone() const override { return new ThemedIconEngine(m_path); }

private:
    QPixmap render(const QSize &size) const {
        QFile file(m_path);
        if (!file.open(QIODevice::ReadOnly)) return QPixmap();
        QByteArray svg = file.readAll();
        const auto scheme = schemes().constFind(activeTerminalTheme);
        if (scheme != schemes().constEnd()) svg = recolor(svg, *scheme);   // Uhlix: as drawn

        QBuffer buffer(&svg);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, "svg");
        reader.setScaledSize(size);
        return QPixmap::fromImage(reader.read());
    }

    QString m_path;
};

} // namespace

QIcon themedIcon(const QString &resourcePath) {
    return QIcon(new ThemedIconEngine(resourcePath));
}
