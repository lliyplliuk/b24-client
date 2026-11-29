#pragma once

#include "ui/glyphs.h"
#include <QPushButton>

namespace bx::ui {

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
