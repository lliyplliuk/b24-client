#pragma once

#include "ui/glyphs.h"

#include <QColor>
#include <QIcon>
#include <QPixmap>

class QPainter;

namespace bx::workspace {

enum class AvatarKind { Person, Chat, Project };

void paintOnlineDot(QPainter &painter, const QRect &avatar);
// A status mark on the avatar's top-right corner (the online dot keeps the bottom-right one): a disc
// of `fill` ringed with the surface, the glyph inside in the ink that reads on it.
void paintAvatarMark(QPainter &painter, const QRect &avatar, ui::Glyph glyph, const QColor &fill);

bool paintProjectAvatarIcon(QPainter &painter, const QRectF &box, const QString &type, const QColor &color);

// A person's avatar as a list item icon of `side` pixels (initials when there is no photo).
QIcon personAvatarIcon(const QString &title, const QPixmap &photo, int side, qreal devicePixelRatio = 1.0);

void paintAvatar(QPainter &painter, const QRect &box, const QString &title,
                 AvatarKind kind = AvatarKind::Person, const QPixmap &photo = {},
                 const QColor &projectColor = {}, const QString &projectVariant = {}, const QString &projectType = {});

} // namespace bx::workspace
