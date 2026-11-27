#pragma once

#include "ui/section.h"

namespace bx {

class ChatPanel;

namespace ui {

class SectionRegistry;

// Section adapter over the existing chat panel.
class ChatSection final : public Section {
    Q_OBJECT
public:
    explicit ChatSection(const SectionContext &context);

    ChatPanel *panel() const { return m_panel; }
    QWidget *widget() const override;
    void activate() override;
    void deactivate() override;
    void refresh(SectionRefresh kind) override;
    void resetAccount(bool previousAccount) override;
    bool handleFailure(SectionFailure &failure) override;
    SectionRailState railState() const override;
    void connectionChanged(bool online, bool restored) override;

private:
    ChatPanel *m_panel = nullptr;
    qint64 m_unread = 0;
};

void registerChatSection(SectionRegistry &registry);

} // namespace ui
} // namespace bx
