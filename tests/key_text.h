#pragma once

#include <QString>
#include <QTest>
#include <QWidget>

// Types text into a widget. QTest::keyClicks asserts on characters without a Latin-1 key mapping (Cyrillic
// on any platform), so every character goes in as a key event carrying its text.
inline void typeText(QWidget *widget, const QString &text)
{
    for (const QChar ch : text)
        QTest::sendKeyEvent(QTest::Click, widget, Qt::Key_unknown, QString(ch), Qt::NoModifier);
}
