#include "ui/theme.h"

#include <QApplication>
#include <QPalette>

namespace bx::theme {

const Palette &palette()
{
    static const Palette light;
    return light;
}

void installPalette(QApplication &app)
{
    const auto &c = palette();
    QPalette p = app.palette();
    p.setColor(QPalette::Window, c.background);
    p.setColor(QPalette::Base, c.surface);
    p.setColor(QPalette::AlternateBase, c.directory);
    p.setColor(QPalette::WindowText, c.ink);
    p.setColor(QPalette::Text, c.ink);
    p.setColor(QPalette::PlaceholderText, c.muted);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, c.onAccent);
    p.setColor(QPalette::Button, c.button);
    p.setColor(QPalette::ButtonText, c.buttonInk);
    p.setColor(QPalette::ToolTipBase, c.surface);
    p.setColor(QPalette::ToolTipText, c.ink);
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, c.disabledInk);
    app.setPalette(p);
}

QString css(const QColor &color)
{
    return color.name();
}

QString expand(QString sheet)
{
    const auto &colors = palette();
#define BX_THEME_SUBSTITUTE(name, value) sheet.replace(QStringLiteral("@" #name "@"), css(colors.name));
    BX_THEME_COLORS(BX_THEME_SUBSTITUTE)
#undef BX_THEME_SUBSTITUTE
    const std::pair<const char *, int> radii[] = {
        {"rPanel", radius::Panel},     {"rBrand", radius::Brand}, {"rBadge", radius::Badge},
        {"rControl", radius::Control}, {"rSmall", radius::Small}, {"rHandle", radius::Handle},
    };
    const std::pair<const char *, int> spaces[] = {
        {"sXxs", space::Xxs}, {"sXs", space::Xs}, {"sS", space::S},
        {"sM", space::M},     {"sL", space::L},   {"sXl", space::Xl},
    };
    for (const auto &[name, value] : spaces)
        sheet.replace(QLatin1Char('@') + QLatin1String(name) + QLatin1Char('@'), QString::number(value));
    for (const auto &[name, value] : radii)
        sheet.replace(QLatin1Char('@') + QLatin1String(name) + QLatin1Char('@'), QString::number(value));
    return sheet;
}

} // namespace bx::theme
