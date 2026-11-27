#pragma once

namespace bx::ui {

// Workspace state a section may read from the shell that hosts it.
class SectionHost {
public:
    virtual bool portalOnline() const = 0;
    virtual bool sessionValid() const = 0;           // false while the portal sign-in must be renewed

protected:
    virtual ~SectionHost() = default;
};

} // namespace bx::ui
