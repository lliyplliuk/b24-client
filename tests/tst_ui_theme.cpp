#include <cmath>

#include "ui/glyph_button.h"
#include "ui/glyphs.h"
#include "ui/task_dialog_controls.h"
#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/widget_role.h"
#include "ui/workspace_theme.h"

#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QToolButton>
#include <QPainter>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QTest>

namespace {

double luminance(const QColor &color)
{
    const auto channel = [](double value) {
        return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF()) + 0.0722 * channel(color.blueF());
}

double contrast(const QColor &a, const QColor &b)
{
    const auto la = luminance(a);
    const auto lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

QSet<QString> paletteValues()
{
    QSet<QString> values;
    const auto &colors = bx::theme::palette();
#define BX_TEST_VALUE(member, value) values.insert(colors.member.name());
    BX_THEME_COLORS(BX_TEST_VALUE)
#undef BX_TEST_VALUE
    return values;
}

} // namespace

using namespace bx;

class UiThemeTest : public QObject {
    Q_OBJECT

private slots:
    void expandReplacesEveryToken()
    {
        const auto sheet = workspace::styleSheet();
        QVERIFY(!sheet.contains(QRegularExpression(QStringLiteral("@[A-Za-z]+@"))));
        QVERIFY(sheet.contains(QStringLiteral("background: #f4f4ef")));
        QCOMPARE(theme::expand(QStringLiteral("a @accent@ @rPanel@px")), QStringLiteral("a #215c70 10px"));
    }

    void roleSelectorsStyleWidgets()
    {
        qApp->setStyleSheet(workspace::styleSheet());
        QLabel empty;
        theme::setRole(&empty, theme::Role::EmptyState);
        QLabel badge;
        theme::setRole(&badge, theme::Role::Badge);
        theme::setTone(&badge, theme::Tone::Alert);
        empty.ensurePolished();
        badge.ensurePolished();
        QCOMPARE(empty.palette().color(QPalette::WindowText), theme::palette().muted);
        QCOMPARE(badge.palette().color(QPalette::WindowText), theme::palette().onDanger);
        QCOMPARE(QString::fromLatin1(theme::roleName(theme::Role::KanbanColumn)), QStringLiteral("kanbanColumn"));
        qApp->setStyleSheet(QString());
    }

    void spacingScaleIsFourBased()
    {
        QCOMPARE(theme::space::Xxs, 2);
        QCOMPARE(theme::space::Xs, 4);
        QCOMPARE(theme::space::S, 8);
        QCOMPARE(theme::space::M, 12);
        QCOMPARE(theme::space::L, 16);
        QCOMPARE(theme::space::Xl, 24);
    }

    void inputBorderIsVisibleAgainstSurface()
    {
        QVERIFY(contrast(theme::palette().inputBorder, theme::palette().surface) >= 3.0);
        QVERIFY(contrast(theme::palette().accent, theme::palette().surface) >= 3.0);
    }

    void applicationPaletteComesFromTokens()
    {
        const auto saved = QApplication::palette();
        theme::installPalette(*qApp);
        const auto &tokens = theme::palette();
        const auto palette = QApplication::palette();
        QCOMPARE(palette.color(QPalette::Window), tokens.background);
        QCOMPARE(palette.color(QPalette::Base), tokens.surface);
        QCOMPARE(palette.color(QPalette::AlternateBase), tokens.directory);
        QCOMPARE(palette.color(QPalette::WindowText), tokens.ink);
        QCOMPARE(palette.color(QPalette::Text), tokens.ink);
        QCOMPARE(palette.color(QPalette::PlaceholderText), tokens.muted);
        QCOMPARE(palette.color(QPalette::Highlight), tokens.accent);
        QCOMPARE(palette.color(QPalette::HighlightedText), tokens.onAccent);
        QCOMPARE(palette.color(QPalette::Button), tokens.button);
        QCOMPARE(palette.color(QPalette::ButtonText), tokens.buttonInk);
        QCOMPARE(palette.color(QPalette::ToolTipBase), tokens.surface);
        QApplication::setPalette(saved);
    }

    void editorStylesUseOnlyPaletteColors()
    {
        const auto allowed = paletteValues();
        const QRegularExpression hex(QStringLiteral("#[0-9a-fA-F]{3,8}\\b"));
        for (const auto &sheet : {ui::editorStyles(), workspace::styleSheet()}) {
            auto matches = hex.globalMatch(sheet);
            while (matches.hasNext()) {
                const auto value = matches.next().captured().toLower();
                QVERIFY2(allowed.contains(value), qPrintable(QStringLiteral("hex outside the palette: ") + value));
            }
        }
        QVERIFY(!ui::editorStyles().contains(QStringLiteral("#cad7d7")));
    }

    void genericControlsAreStyledWithoutObjectName()
    {
        qApp->setStyleSheet(workspace::styleSheet());
        QLineEdit edit;
        edit.ensurePolished();
        QVERIFY(edit.styleSheet().isEmpty());
        QVERIFY(workspace::styleSheet().contains(QStringLiteral("QLineEdit, QAbstractSpinBox, QComboBox {")));
        QVERIFY(workspace::styleSheet().contains(QStringLiteral("QComboBox::down-arrow")));
        QVERIFY(workspace::styleSheet().contains(QStringLiteral("QCheckBox::indicator")));
        QVERIFY(workspace::styleSheet().contains(QStringLiteral("QPushButton::menu-indicator")));
        QVERIFY(workspace::styleSheet().contains(theme::css(theme::palette().inputBorder)));
        qApp->setStyleSheet(QString());
    }

    void dialogButtonsShowTextWithoutPlatformIcons()
    {
        // GNOME and KDE platform themes put colored stock icons on OK/Cancel; the workspace buttons are text only.
        class IconButtonsStyle final : public QProxyStyle {
        public:
            IconButtonsStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}
            int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                          QStyleHintReturn *data) const override
            {
                return hint == SH_DialogButtonBox_ButtonsHaveIcons
                    ? 1 : QProxyStyle::styleHint(hint, option, widget, data);
            }
        };
        const auto original = QApplication::style()->name();
        const auto restore = qScopeGuard([&original] {
            qApp->setStyleSheet(QString());
            QApplication::setStyle(original);
        });
        QApplication::setStyle(new IconButtonsStyle);
        qApp->setStyleSheet(workspace::styleSheet());
        QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        box.ensurePolished();
        QCOMPARE(box.style()->styleHint(QStyle::SH_DialogButtonBox_ButtonsHaveIcons, nullptr, &box), 0);
    }

    void textRolesFollowTheTypeLadder()
    {
        qApp->setStyleSheet(workspace::styleSheet());
        const struct { theme::TextRole role; int pixels; } ladder[] = {
            {theme::TextRole::Caption, ui::secondaryTextPixels},
            {theme::TextRole::Meta, ui::secondaryTextPixels},
            {theme::TextRole::Title, ui::titleTextPixels},
            {theme::TextRole::Page, ui::pageTextPixels},
            {theme::TextRole::Error, ui::secondaryTextPixels},
        };
        for (const auto &step : ladder) {
            QLabel label(QStringLiteral("x"));
            theme::setTextRole(&label, step.role);
            label.ensurePolished();
            QCOMPARE(label.font().pixelSize(), step.pixels);
        }
        QLabel error;
        theme::setTextRole(&error, theme::TextRole::Error);
        error.ensurePolished();
        QCOMPARE(error.palette().color(QPalette::WindowText), theme::palette().danger);
        QLabel caption;
        theme::setTextRole(&caption, theme::TextRole::Caption);
        caption.ensurePolished();
        QCOMPARE(caption.palette().color(QPalette::WindowText), theme::palette().inkSoft);
        qApp->setStyleSheet(QString());
    }

    void instantPopupToolButtonReservesRoomForTheIndicator()
    {
        QToolButton plain;
        plain.setText(QStringLiteral("Ещё"));
        QToolButton popup;
        popup.setText(QStringLiteral("Ещё"));
        QMenu menu;
        popup.setMenu(&menu);
        popup.setPopupMode(QToolButton::InstantPopup);
        QToolButton unstyled;
        unstyled.setText(QStringLiteral("Ещё"));
        unstyled.setPopupMode(QToolButton::InstantPopup);
        unstyled.setMenu(&menu);
        theme::setRole(&plain, theme::Role::ToolButton);
        theme::setRole(&popup, theme::Role::ToolButton);
        qApp->setStyleSheet(workspace::styleSheet());
        plain.ensurePolished();
        popup.ensurePolished();
        unstyled.ensurePolished();
        QVERIFY2(popup.sizeHint().width() >= plain.sizeHint().width() + theme::space::L,
                 qPrintable(QStringLiteral("%1 vs %2").arg(popup.sizeHint().width()).arg(plain.sizeHint().width())));
        // A tool button that is not opted in keeps its own style: no border or padding from the common rule.
        QVERIFY(unstyled.sizeHint().width() < popup.sizeHint().width());
        qApp->setStyleSheet(QString());
    }

    // Qt keeps the clear button as a private action; when a Qt update renames it, the stock icon would
    // stay without a sign, so the helper says whether it found the action, and the icon follows the palette.
    void clearButtonTakesTheCloseGlyphAndFollowsThePalette()
    {
        QLineEdit edit;
        QVERIFY(ui::enableClearButton(&edit));
        QVERIFY(edit.isClearButtonEnabled());
        auto *action = edit.findChild<QAction *>(QStringLiteral("_q_qlineeditclearaction"));
        QVERIFY(action);
        const auto drawnWith = [](const QColor &color) {
            return ui::glyphIcon(ui::Glyph::Close, color, 16).pixmap(16).toImage();
        };
        const auto shown = [&] { return action->icon().pixmap(16).toImage(); };
        QCOMPARE(shown(), drawnWith(edit.palette().color(QPalette::PlaceholderText)));
        auto palette = edit.palette();
        palette.setColor(QPalette::PlaceholderText, QColor("#ff0000"));
        edit.setPalette(palette);
        QCOMPARE(shown(), drawnWith(QColor("#ff0000")));
    }

    // An application style sheet set later recolors the placeholder; the icon follows it too.
    void clearButtonFollowsAStyleSheetChange()
    {
        QWidget host;
        auto *edit = new QLineEdit(&host);
        QVERIFY(ui::enableClearButton(edit));
        auto *action = edit->findChild<QAction *>(QStringLiteral("_q_qlineeditclearaction"));
        QVERIFY(action);
        host.show();
        const auto before = edit->palette().color(QPalette::PlaceholderText);
        const auto reset = qScopeGuard([] { qApp->setStyleSheet(QString()); });
        qApp->setStyleSheet(QStringLiteral("QLineEdit { color: #00aa00; }"));
        QCoreApplication::processEvents();
        const auto placeholder = edit->palette().color(QPalette::PlaceholderText);
        QVERIFY(placeholder != before);
        QCOMPARE(action->icon().pixmap(16).toImage(),
                 ui::glyphIcon(ui::Glyph::Close, placeholder, 16).pixmap(16).toImage());
    }

    void dangerSoftCarriesDangerTextReadably()
    {
        QVERIFY(contrast(theme::palette().danger, theme::palette().dangerSoft) >= 4.5);
    }

    void windowControlGlyphsDraw()
    {
        for (const auto glyph : {ui::Glyph::Close, ui::Glyph::Minimize, ui::Glyph::Maximize}) {
            QImage image(24, 24, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            ui::paintGlyph(painter, glyph, QRectF(0, 0, 24, 24), Qt::black);
            painter.end();
            bool drawn = false;
            for (int y = 0; y < 24 && !drawn; ++y)
                for (int x = 0; x < 24; ++x)
                    drawn = drawn || qAlpha(image.pixel(x, y)) > 0;
            QVERIFY(drawn);
        }
    }

    void chevronDownGlyphDraws()
    {
        QImage image(24, 24, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        ui::paintGlyph(painter, ui::Glyph::ChevronDown, QRectF(0, 0, 24, 24), Qt::black);
        painter.end();
        bool drawn = false;
        for (int y = 0; y < 24 && !drawn; ++y)
            for (int x = 0; x < 24; ++x)
                drawn = drawn || qAlpha(image.pixel(x, y)) > 0;
        QVERIFY(drawn);
    }
};

QTEST_MAIN(UiThemeTest)
#include "tst_ui_theme.moc"
