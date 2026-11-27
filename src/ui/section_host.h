#pragma once

class QPixmap;
class QUrl;

namespace bx::ui {

class Navigator;

// Workspace state a section may read from the shell that hosts it.
class SectionHost {
public:
    virtual bool portalOnline() const = 0;
    virtual bool sessionValid() const = 0;           // false while the portal sign-in must be renewed
    // Opens targets of other sections (a chat from an event card); null — the shell has none.
    virtual const Navigator *navigator() const { return nullptr; }
    // The shell's cache of people's photos (one for every surface): the photo at url, or null while
    // it is not loaded. requestAvatarPhoto asks the shell to load it; Section::avatarsLoaded follows.
    virtual const QPixmap *avatarPhoto(const QUrl &url) const
    {
        (void)url;
        return nullptr;
    }
    virtual void requestAvatarPhoto(const QUrl &url) { (void)url; }

protected:
    virtual ~SectionHost() = default;
};

} // namespace bx::ui
