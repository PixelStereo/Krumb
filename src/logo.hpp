#pragma once
#include <QIcon>
#include <QPixmap>
#include <QRectF>

class QPainter;

namespace app
{
//! The Krumb mark (resources/krumb.svg), painted into `target` keeping its 424:256 shape.
//! Cyan grains on the left going in, the framed window of the grain in the middle, orange grains on the right going out.
void paintLogo(QPainter& p, const QRectF& target);
//! The application icon: the mark on a rounded slate tile, `size` pixels square.
QPixmap appIconPixmap(int size);
QIcon appIcon();
}
