#pragma once

#include "core/universal/saved_filter.h"

#include <QStringList>

#include <utility>

namespace bx {

// The saved filter sets of one list, kept locally under one settings key (the view builds it from
// the account and the entity, as for the saved columns). Names are unique ignoring case and never
// blank; the order is the order of saving. Every call reads and writes the settings, so two stores
// on the same key see each other.
class SavedFilterStore {
public:
    explicit SavedFilterStore(QString key) : m_key(std::move(key)) {}

    QVector<SavedFilter> all() const;
    QStringList names() const;
    // The set under the name, ignoring case; empty name when there is none.
    SavedFilter find(const QString &name) const;
    // Saves the conditions under the name, replacing a set of that name. False for a blank name or
    // no conditions.
    bool save(const QString &name, const QVector<FilterCondition> &conditions);
    // False when there is no such set, the new name is blank, or another set already has it.
    bool rename(const QString &name, const QString &newName);
    bool remove(const QString &name);

private:
    void write(const QVector<SavedFilter> &sets) const;

    QString m_key;
};

} // namespace bx
