#include "starship.h"

#include <QPainter>
#include <QVector3D>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
// Star Term's chevron model, adapted from the Uhlix product page's
// starship-bg.js. Keep the mesh immutable and share it across terminals.
using Point = QVector3D;
struct Face {
    std::vector<Point> vertices;
    QColor color;
    Point center;
};

std::vector<Face> buildShip() {
    std::vector<Face> mesh;
    auto face = [&](std::vector<Point> points, QColor color) {
        Point sum;
        for (auto point : points) sum += point;
        const Point center = sum / float(points.size());
        mesh.push_back({std::move(points), color, center});
    };
    const QColor hull("#324564"), edge("#233451"), trim("#00d9ff"), light("#7c5cff");
    // Each strip has a top deck and darker vertical sides.
    auto deck = [&](std::vector<Point> top, float height, QColor paint) {
        for (size_t i = 0; i < top.size(); ++i) {
            Point a = top[i], b = top[(i+1) % top.size()], down(0,height,0);
            face({a,b,b-down,a-down}, edge);
        }
        face(top, paint);
    };
    for (float side : {-1.f, 1.f}) {
        // Divide the swept wings into panels for depth sorting during the orbit.
        for (int i = 0; i < 10; ++i) {
            auto wing = [side](float t, float u) {
                Point outer(7.2f*t, .8f, 5-10*t);
                Point inner(4.6f*t, .8f, 1.6f-6.6f*t);
                Point p = outer*(1-u) + inner*u;
                p.setX(side*p.x());
                return p;
            };
            float a = i*.1f, b = (i+1)*.1f;
            Point p = wing(a,0), q = wing(b,0), r = wing(b,1), s = wing(a,1);
            Point down(0,1.5f,0);
            const auto panel = i%2 ? hull : hull.lighter(108);
            face({p,q,wing(b,.18f),wing(a,.18f)}, panel);
            face({wing(a,.62f),wing(b,.62f),r,s}, panel);
            face({p,q,q-down,p-down},edge);
            face({s,r,r-down,s-down},edge);
            if (i == 9) face({q,r,r-down,q-down},edge);
            face({wing(a,.18f),wing(b,.18f),
                  wing(b,.62f),wing(a,.62f)},trim);
        }
        deck({{5.6f*side,0,3.6f},{8.3f*side,0,3.6f},{8.3f*side,0,4.7f},{5.6f*side,0,4.7f}},.35f,hull);
        // Cylindrical engine pods with luminous intake and exhaust caps.
        auto ring = [side](int i, float z, float radius) {
            float angle = i*6.2831853f/16;
            return Point(side*8.3f + radius*std::cos(angle), -.65f + radius*std::sin(angle),z);
        };
        for (int i = 0; i < 16; ++i) {
            for (int j = 0; j < 8; ++j) {
                float z = .85f + j*.94f;
                QColor paint = i == (side > 0 ? 1 : 6) ? light :
                    hull.lighter(80 + int(50*std::sin(i*6.2831853f/16)));
                face({ring(i,z,.62f),ring(i+1,z,.62f),
                      ring(i+1,z+.94f,.62f),ring(i,z+.94f,.62f)},paint);
            }
            face({ring(i,.85f,.62f),ring(i+1,.85f,.62f),ring(0,.42f,0)},trim);
            face({ring(i,8.37f,.62f),ring(i+1,8.37f,.62f),
                  ring(i+1,9,.37f),ring(i,9,.37f)},edge);
            face({ring(i,9,.37f),ring(i+1,9,.37f),ring(0,9,0)},QColor("#d2f4ff"));
        }
    }
    for (int i = 0; i < 10; ++i) {
        float z = i*.95f - 2.55f;
        deck({{-1.1f,.6f,z},{1.1f,.6f,z},{1.1f,.6f,z+.95f},{-1.1f,.6f,z+.95f}},
             1.5f,hull.lighter(120));
    }
    for (int layer = 0; layer < 2; ++layer) {
        std::vector<Point> rim;
        for (int i = 0; i < 8; ++i) {
            float a = i*.78539816f, radius = layer ? .65f : 1.5f;
            rim.emplace_back(radius*std::cos(a),layer ? 1.7f : 1.3f,1.2f+radius*std::sin(a));
        }
        deck(rim,layer ? .4f : .65f,layer ? light : hull.lighter(150));
    }
    return mesh;
}
} // namespace

void drawStarship(QPainter &p, const QRect &bounds, double angle, const QColor &background,
                  int brightness) {
    static const auto mesh = buildShip();
    const Point right(-std::sin(angle),0,std::cos(angle));
    const Point camera(.6*std::cos(angle),.8,.6*std::sin(angle));
    const Point up = Point::crossProduct(right,camera);
    struct Projected { float depth; const Face *face; };
    std::vector<Projected> order;
    order.reserve(mesh.size());
    for (auto &f : mesh) order.push_back({Point::dotProduct(f.center,camera),&f});
    std::sort(order.begin(),order.end(),[](auto a, auto b) { return a.depth < b.depth; });

    auto project = [&](Point v) {
        return QPointF(Point::dotProduct(v,right), -Point::dotProduct(v,up));
    };
    // Center the projected hull, excluding the fading exhaust. Leave room
    // for the full trail sweep without changing scale as the ship turns.
    QPolygonF silhouette;
    for (const auto &f : mesh)
        for (auto v : f.vertices) silhouette << project(v);
    const double scale = qMin(bounds.width()/34., bounds.height()/26.);
    if (scale <= 0) return;
    p.save();
    p.translate(QRectF(bounds).center());
    p.scale(scale,scale);
    p.translate(-silhouette.boundingRect().center());
    p.setRenderHint(QPainter::Antialiasing);
    // Overlapping wisps taper from each nacelle. Paint behind the solid
    // geometry so the far engine cannot shine through the hull.
    p.setPen(Qt::NoPen);
    for (float side : {-1.f, 1.f}) {
        for (int i = 0; i < 32; ++i) {
            double t = i / 32.;
            QPointF center = project({side*8.3f,-.65f, float(9 + t*6.5)});
            double radius = 1.02 - .65*t;
            QRadialGradient plume(center, radius);
            int alpha = qRound(brightness * (1-t) * (1-t) * 1.55);
            plume.setColorAt(0, QColor(195,242,255,alpha));
            plume.setColorAt(.37, QColor(0,217,255,alpha/2));
            plume.setColorAt(1, QColor(0,150,255,0));
            p.setBrush(plume);
            p.drawEllipse(center,radius,radius);
        }
    }
    // Preblend opaque faces so hidden surfaces cannot shine through the hull.
    auto blend = [brightness](int bg, int fg) {
        return (bg*(100-brightness) + fg*brightness)/100;
    };
    QPolygonF poly;
    for (auto item : order) {
        poly.clear();
        for (auto point : item.face->vertices) poly << project(point);
        const auto &c = item.face->color;
        QColor paint(blend(background.red(),c.red()), blend(background.green(),c.green()),
                     blend(background.blue(),c.blue()));
        p.setPen(QPen(paint,.025));
        p.setBrush(paint);
        p.drawPolygon(poly);
    }
    p.restore();
}
