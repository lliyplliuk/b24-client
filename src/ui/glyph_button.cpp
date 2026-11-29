#include "ui/glyph_button.h"

#include "ui/theme.h"
#include "ui/widget_role.h"
#include "ui/workspace_style.h"

#include <QAction>
#include <QIcon>
#include <QLineEdit>
#include <QPixmap>

namespace bx::ui {

QIcon glyphIcon(Glyph glyph, const QColor &color, int size)
{
    QPixmap pixmap(size * 2, size * 2);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    paintGlyph(painter, glyph, QRectF(0, 0, size, size), color);
    painter.end();
    return QIcon(pixmap);
}

void enableClearButton(QLineEdit *edit)
{
    edit->setClearButtonEnabled(true);
    // Qt keeps the clear button as an action under this name; it only takes the icon.
    auto *action = edit->findChild<QAction *>(QStringLiteral("_q_qlineeditclearaction"));
    if (!action)
        return;
    action->setIcon(glyphIcon(Glyph::Close, theme::palette().muted, 16));
}

GlyphButton::GlyphButton(Glyph glyph, const QString &name, QWidget *parent, bool primary)
    : QPushButton(parent), m_glyph(glyph), m_primary(primary)
{
    setAccessibleName(name);
    theme::setRole(this, theme::Role::IconButton);
    setToolTip(name);
    setAutoDefault(false);
    setFixedSize(primary ? 40 : 36, 36);
}

void GlyphButton::setGlyph(Glyph glyph)
{
    m_glyph = glyph;
    update();
}

void GlyphButton::setQuiet(bool quiet)
{
    m_quiet = quiet;
    update();
}

void GlyphButton::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const bool active = isEnabled() && (isChecked() || isDown() || underMouse());
    const auto surface = m_primary
        ? (isEnabled() ? (active ? theme::palette().iconPrimaryActive : workspace::Accent) : theme::palette().iconPrimaryDisabled)
        : (active ? theme::palette().iconHover : QColor(Qt::transparent));
    painter.setPen(hasFocus() ? QPen(workspace::Accent, 1.4) : Qt::NoPen);
    painter.setBrush(surface);
    painter.drawRoundedRect(rect().adjusted(2, 2, -2, -2), theme::radius::Badge, theme::radius::Badge);
    const auto color = isEnabled()
        ? (m_primary ? theme::palette().onAccent
                     : (m_quiet && !active && !hasFocus() ? theme::palette().muted : workspace::Accent))
        : theme::palette().iconDisabledInk;
    paintGlyph(painter, m_glyph, QRectF((width() - 19) / 2.0, (height() - 19) / 2.0, 19, 19), color);
}

} // namespace bx::ui
