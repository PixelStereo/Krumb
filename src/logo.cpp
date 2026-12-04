#include "logo.hpp"

#include <QLinearGradient>
#include <QPainter>
#include <QPolygonF>

namespace app
{
namespace
{
struct Block { int x, y, s; const char* color; };
// The pixels of the logo, in its own 512 x 512 coordinates (x 44..468, y 128..384 once the badge is counted)
constexpr Block left[] = {
    {44, 216, 22, "#0284C7"}, {44, 274, 22, "#0369A1"},
    {82, 176, 24, "#22D3EE"}, {82, 244, 24, "#0EA5E9"}, {82, 312, 24, "#2563EB"},
    {122, 144, 26, "#38BDF8"}, {122, 208, 26, "#22D3EE"}, {122, 278, 26, "#3B82F6"}, {122, 342, 26, "#0284C7"}};
constexpr Block right[] = {
    {364, 144, 26, "#FBBF24"}, {364, 208, 26, "#F97316"}, {364, 278, 26, "#EA580C"}, {364, 342, 26, "#DC2626"},
    {406, 176, 24, "#F59E0B"}, {406, 244, 24, "#F97316"}, {406, 312, 24, "#DC2626"},
    {446, 216, 22, "#FBBF24"}, {446, 274, 22, "#EA580C"}};
constexpr Block bars[] = {
    {196, 168, 24, "#22D3EE"}, {230, 196, 24, "#3B82F6"}, {264, 168, 24, "#F59E0B"}, {298, 196, 24, "#F97316"}};
}

void paintLogo(QPainter& p, const QRectF& target)
{
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  const double s = std::min(target.width() / 424., target.height() / 256.);
  p.translate(target.center());
  p.scale(s, s);
  p.translate(-256, -256); // the logo's own centre
  p.setPen(Qt::NoPen);
  const auto draw = [&](const Block& b) {
    p.setBrush(QColor(b.color));
    p.drawRoundedRect(QRectF(b.x, b.y, b.s, b.s), 4, 4);
  };
  for(const auto& b : left)
    draw(b);
  for(const auto& b : right)
    draw(b);

  const QPolygonF badge{{196, 128}, {316, 128}, {344, 156}, {344, 356}, {316, 384}, {196, 384}, {168, 356}, {168, 156}};
  QLinearGradient frame(168, 128, 344, 384);
  frame.setColorAt(0., "#22D3EE");
  frame.setColorAt(.5, "#2563EB");
  frame.setColorAt(1., "#F97316");
  p.setBrush(QColor("#0F172A"));
  p.setPen(QPen(QBrush(frame), 12, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
  p.drawPolygon(badge);
  p.setPen(Qt::NoPen);
  for(const auto& b : bars)
  {
    p.setBrush(QColor(b.color));
    p.drawRoundedRect(QRectF(b.x, b.y, b.s, b.y == 168 ? 176 : 120), 3, 3);
  }
  p.restore();
}

QPixmap appIconPixmap(int size)
{
  QPixmap px(size, size);
  px.fill(Qt::transparent);
  QPainter p(&px);
  p.setRenderHint(QPainter::Antialiasing);
  const double m = size * 0.098, body = size - 2 * m; // the grid macOS gives an icon
  const QRectF tile(m, m, body, body);
  QLinearGradient bg(tile.topLeft(), tile.bottomRight());
  bg.setColorAt(0., "#16213B");
  bg.setColorAt(1., "#0B1120");
  p.setPen(QPen(QColor("#22304F"), std::max(1., size / 256.)));
  p.setBrush(bg);
  p.drawRoundedRect(tile, body * 0.225, body * 0.225);
  const double w = body * 0.84;
  paintLogo(p, QRectF(tile.center().x() - w / 2, tile.center().y() - w * 256. / 424. / 2, w, w * 256. / 424.));
  return px;
}

QIcon appIcon()
{
  QIcon i;
  for(int s : {16, 32, 48, 64, 128, 256, 512})
    i.addPixmap(appIconPixmap(s));
  return i;
}
}
