#pragma once

#include "ui/glyphs.h"
#include <QPushButton>

class QIcon;
class QLineEdit;

namespace bx::ui {

// The one way to clear a search field: the line edit's built-in clear button, drawn with
// Glyph::Close in the field's placeholder color (redrawn when the palette changes). Search fields never
// get a button of their own. False when Qt no longer keeps the clear button as the action it is looked
// up by: the stock icon stays, and a test notices.
bool enableClearButton(QLineEdit *edit);

// A glyph as an icon of the given color, for buttons that have their own style sheet.
QIcon glyphIcon(Glyph glyph, const QColor &color, int size);

class GlyphButton final : public QPushButton {
public:
    GlyphButton(Glyph glyph, const QString &name, QWidget *parent, bool primary = false);
    void setGlyph(Glyph glyph);
    // A quiet button shows its glyph muted and takes the accent only when hovered, pressed or focused.
    void setQuiet(bool quiet);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Glyph m_glyph;
    bool m_primary;
    bool m_quiet = false;
};

} // namespace bx::ui
