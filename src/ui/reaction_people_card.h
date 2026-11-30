#pragma once

#include <QPixmap>
#include <QRect>
#include <QString>
#include <QVector>

class QWidget;

namespace bx::workspace {

struct ReactionPerson {
    QString name;
    QPixmap photo{};
};

struct ReactionPeople {
    QString emoji;                // drawn in the reaction font, as on the chip
    QString caption;              // the reaction's name
    QVector<ReactionPerson> people; // "Вы" first when the reaction is the user's own
    int unlisted = 0;             // reacted, but the portal did not name them
    QString hint;                 // what a click on the chip does
};

// The hover card of one reaction chip: a white rounded card above the chip (below it when there is no
// room) with an avatar and a name per person, scrolling past tunables::kReactionPeopleVisibleRows. One
// card per view: a new chip replaces its content. The card closes when the pointer leaves the chip
// and the card, on a click, a wheel or when the view hides. `chip` is in viewport coordinates.
QWidget *showReactionPeople(QWidget *viewport, const QRect &chip, const ReactionPeople &content);

} // namespace bx::workspace
