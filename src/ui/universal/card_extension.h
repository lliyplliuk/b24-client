#pragma once

#include <QString>

class QWidget;

namespace bx {
class Record;
struct EntitySchema;
} // namespace bx

namespace bx::ui {

// A block a record card shows besides its fields: product rows of a deal, the timeline (У3), the
// checklist of a task, status actions. The part that is not a field stays out of the field model
// and stands next to it. The card owns the extension and the widget it creates.
class CardExtension {
public:
    enum class Placement {
        AfterSection, // a block on the fields page, after the section anchorSection() names
        Tab,          // a tab of its own next to the fields page
    };

    virtual ~CardExtension() = default;

    // The block's caption, or the tab's text.
    virtual QString title() const = 0;
    virtual Placement placement() const = 0;
    // AfterSection: the CardSection id; empty or not in the layout puts the block after the last one.
    virtual QString anchorSection() const { return QString(); }
    // Called once, when the card first shows the extension; parent is the card's.
    virtual QWidget *createWidget(QWidget *parent) = 0;
    // The card loaded or reloaded its record (also after a save or a change on the portal).
    virtual void setRecord(const EntitySchema &schema, const Record &record)
    {
        (void)schema;
        (void)record;
    }
    // The card was reset (account switch) or opened another record: forget the previous one.
    virtual void clear() {}
};

} // namespace bx::ui
