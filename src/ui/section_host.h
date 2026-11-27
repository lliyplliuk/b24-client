#pragma once

namespace bx::ui {

class Navigator;

// Workspace state a section may read from the shell that hosts it.
class SectionHost {
public:
    virtual bool portalOnline() const = 0;
    virtual bool sessionValid() const = 0;           // false while the portal sign-in must be renewed
    // Opens targets of other sections (a chat from an event card); null — the shell has none.
    virtual const Navigator *navigator() const { return nullptr; }

protected:
    virtual ~SectionHost() = default;
};

} // namespace bx::ui
