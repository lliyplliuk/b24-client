#pragma once

#include <QApplication>
#include <QFont>
#include <QString>

namespace bx::ui {

// Type ladder: 12 badge, 14 secondary (caption, meta), 16 body, 18 title, 22 page.
inline constexpr int badgeTextPixels = 12;
inline constexpr int bodyTextPixels = 16;
inline constexpr int secondaryTextPixels = 14;
inline constexpr int titleTextPixels = 18;
inline constexpr int pageTextPixels = 22;

inline QString plainTooltip(const QString &text)
{
    return QStringLiteral("<qt>%1</qt>").arg(text.toHtmlEscaped());
}

inline void installApplicationTypography(QApplication &app)
{
    auto font = app.font();
    font.setPixelSize(bodyTextPixels);
    app.setFont(font);
}

} // namespace bx::ui
