#pragma once

#include "core/nav_target.h"

#include <QHash>
#include <QString>
#include <QUrl>

#include <functional>

class QWidget;

namespace bx::ui {

class Section;

// Opens a NavTarget: a section that claims the target opens it itself and is brought to
// the front; otherwise a shell handler registered for the (section, entity type) pair runs.
class Navigator {
public:
    struct Context {
        QWidget *source = nullptr;   // the widget the request came from, for dialog parenting
        QUrl url;                    // the link the target was recognised from, when there was one
    };
    using SectionLookup = std::function<Section *(const QString &sectionId)>;
    using ShowSection = std::function<void(const QString &sectionId)>;
    // Returns whether the target was opened; false for a link deferred or sent to the browser instead.
    using Handler = std::function<bool(const NavTarget &, const Context &)>;

    Navigator(SectionLookup lookup, ShowSection show);

    void addHandler(const QString &sectionId, const QString &entityType, Handler handler);
    // False when neither a section nor a handler knows the target.
    bool open(const NavTarget &target, const Context &context) const;
    bool open(const NavTarget &target) const { return open(target, Context{}); }

private:
    SectionLookup m_lookup;
    ShowSection m_show;
    QHash<QString, Handler> m_handlers;
};

} // namespace bx::ui
