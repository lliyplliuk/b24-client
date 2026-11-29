#pragma once

#include <QColor>
#include <QString>

class QApplication;

// The single source of the workspace's colors and corner radii. Widgets and painters take colors
// from palette(), the style sheet is generated from the same table (workspace_theme.cpp), so a
// second (dark) palette replaces values in one place. No color literals belong in widgets.
namespace bx::theme {

// X(member, light value)
#define BX_THEME_COLORS(X)                                                                         \
    X(background, "#f4f4ef")                                                                       \
    X(ink, "#182d3b")                                                                              \
    X(inkSoft, "#3e5663")                                                                          \
    X(muted, "#516674")                                                                            \
    X(accent, "#215c70")                                                                           \
    X(accentHover, "#194d5f")                                                                      \
    X(accentFocus, "#a8d9e5")                                                                      \
    X(onAccent, "#ffffff")                                                                         \
    X(danger, "#aa4c58")                                                                           \
    X(onDanger, "#ffffff")                                                                         \
    X(surface, "#fffefa")                                                                          \
    X(selected, "#dcecf0")                                                                         \
    X(border, "#dce4e4")                                                                           \
    X(inputBorder, "#7f949b")                                                                      \
    X(borderSoft, "#d9e5df")                                                                       \
    X(borderComposer, "#d2e2da")                                                                   \
    X(borderFocus, "#8fb6aa")                                                                      \
    X(splitterHover, "#83aba5")                                                                    \
    X(rail, "#193742")                                                                             \
    X(railBrand, "#31525e")                                                                        \
    X(railBrandInk, "#e8f6f0")                                                                     \
    X(railMuted, "#b2c8ce")                                                                        \
    X(railOnline, "#b8ded2")                                                                       \
    X(railItemInk, "#dce8ec")                                                                      \
    X(railActive, "#2b5660")                                                                       \
    X(railHover, "#244954")                                                                        \
    X(railActiveInk, "#dff6ed")                                                                    \
    X(railFocus, "#97cbbf")                                                                        \
    X(railLive, "#a6e3cb")                                                                         \
    X(railAction, "#254953")                                                                       \
    X(railActionBorder, "#496a70")                                                                 \
    X(railActionHover, "#315963")                                                                  \
    X(railActionPressed, "#3a646a")                                                                \
    X(railActionInk, "#e3f2ed")                                                                    \
    X(railActionFocus, "#a3d1c4")                                                                  \
    X(dialogFrame, "#294d59")                                                                      \
    X(dialogControlHover, "#345763")                                                               \
    X(dialogCloseHover, "#a23543")                                                                 \
    X(dangerSoft, "#fbecec")                                                                       \
    X(directory, "#f6f7f1")                                                                        \
    X(directoryBorder, "#dbe6e0")                                                                  \
    X(searchBar, "#f6f9f4")                                                                        \
    X(tabInk, "#42606a")                                                                           \
    X(tabHover, "#ebf1ee")                                                                         \
    X(tabSelected, "#e1efec")                                                                      \
    X(tabSelectedBorder, "#d3e4df")                                                                \
    X(kanbanColumn, "#e8edeb")                                                                     \
    X(badge, "#dce5e4")                                                                            \
    X(badgeInk, "#355568")                                                                         \
    X(button, "#f5f8f5")                                                                           \
    X(buttonInk, "#294b59")                                                                        \
    X(buttonBorder, "#c8d5d4")                                                                     \
    X(buttonHover, "#e7f0ef")                                                                      \
    X(disabled, "#e6edec")                                                                         \
    X(disabledInk, "#50626a")                                                                      \
    X(disabledBorder, "#d3dedc")                                                                   \
    X(scrollHandle, "#9fb3b8")                                                                     \
    X(iconHover, "#e2efe9")                                                                        \
    X(iconDisabledInk, "#687e84")                                                                  \
    X(iconPrimaryActive, "#174658")                                                                \
    X(iconPrimaryDisabled, "#e6efeb")                                                              \
    X(messageDayBadge, "#dce9e2")                                                                  \
    X(messageDayInk, "#486961")                                                                    \
    X(messageUnreadLine, "#9fbdb9")                                                                \
    X(messageUnreadBadge, "#d6e9e5")                                                               \
    X(messageSystemFill, "#e2ebe6")                                                                \
    X(messageSystemBorder, "#bfcec5")                                                              \
    X(messageOutFill, "#c8e7d8")                                                                   \
    X(messageOutBorder, "#9fc6b3")                                                                 \
    X(messageInBorder, "#c2d2c7")                                                                  \
    X(reactionFill, "#e2ebfb")                                                                     \
    X(reactionBorder, "#9cacc8")                                                                   \
    X(reactionInk, "#23375e")                                                                      \
    X(reactionOwnFill, "#b7bcff")                                                                  \
    X(reactionOwnBorder, "#5553a7")                                                                \
    X(reactionOwnInk, "#24225b")                                                                   \
    X(calendarBlue, "#2b6fd6")                                                                     \
    X(calendarSky, "#2fc6f6")                                                                      \
    X(calendarGreen, "#29ad49")                                                                    \
    X(calendarLime, "#9dcf00")                                                                     \
    X(calendarOrange, "#f7a700")                                                                   \
    X(calendarRed, "#ff5752")                                                                      \
    X(calendarPurple, "#a861ab")                                                                   \
    X(calendarGray, "#9aa5ad")

struct Palette {
#define BX_THEME_MEMBER(name, value) QColor name{value};
    BX_THEME_COLORS(BX_THEME_MEMBER)
#undef BX_THEME_MEMBER
};

const Palette &palette();

// "#rrggbb" of a token, for style-sheet text.
QString css(const QColor &color);

// Whether black text reads better on the color than white (relative luminance at the equal-contrast
// point, 0.179): the one test for text and ticks over a user-chosen color.
bool isLightColor(const QColor &color);

// Sets the application palette from the tokens (window, text, base, highlight, button, tooltip), so
// every widget the style sheet does not reach still takes its colors from the same table.
void installPalette(QApplication &app);

// Style-sheet text with @token@ placeholders (color member names above, radii as @rPanel@, @rBrand@,
// @rBadge@, @rControl@, @rSmall@, @rHandle@, spacing as @sXxs@ ... @sXl@) replaced by the values of
// the active palette and scales.
QString expand(QString sheet);

// Corner radii in pixels.
namespace radius {
constexpr int Handle = 3;
constexpr int Small = 6;
constexpr int Control = 7;
constexpr int Badge = 8;
constexpr int Brand = 9;
constexpr int Panel = 10;
} // namespace radius

// Spacing scale in pixels (4-unit base): margins, gaps and paddings are taken from here.
namespace space {
constexpr int Xxs = 2;
constexpr int Xs = 4;
constexpr int S = 8;
constexpr int M = 12;
constexpr int L = 16;
constexpr int Xl = 24;
} // namespace space

} // namespace bx::theme
