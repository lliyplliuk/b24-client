#include "ui/glyph_button.h"

#include "ui/theme.h"
#include "ui/widget_role.h"
#include "ui/workspace_style.h"

#include <QAction>
#include <QEvent>
#include <QIcon>
#include <QLineEdit>
#include <QPalette>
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

namespace {

// Qt keeps the clear button as an action under this name; it only takes the icon.
QAction *clearAction(QLineEdit *edit)
{
    return edit->findChild<QAction *>(QStringLiteral("_q_qlineeditclearaction"));
}

// The icon is the glyph in the field's placeholder color, so it follows the palette and style sheet.
void paintClearIcon(QLineEdit *edit)
{
    if (auto *action = clearAction(edit))
        action->setIcon(glyphIcon(Glyph::Close, edit->palette().color(QPalette::PlaceholderText), 16));
}

class ClearIconFilter final : public QObject {
public:
    explicit ClearIconFilter(QLineEdit *edit) : QObject(edit), m_edit(edit) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_edit && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange))
            paintClearIcon(m_edit);
        return false;
    }

private:
    QLineEdit *m_edit;
};

} // namespace

bool enableClearButton(QLineEdit *edit)
{
    edit->setClearButtonEnabled(true);
    if (!clearAction(edit))
        return false;
    paintClearIcon(edit);
    edit->installEventFilter(new ClearIconFilter(edit));
    return true;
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
