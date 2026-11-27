#include "ui/theme.h"

namespace bx::theme {

const Palette &palette()
{
    static const Palette light;
    return light;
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
    for (const auto &[name, value] : radii)
        sheet.replace(QLatin1Char('@') + QLatin1String(name) + QLatin1Char('@'), QString::number(value));
    return sheet;
}

} // namespace bx::theme
