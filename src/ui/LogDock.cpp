#include "ui/LogDock.h"

#include "ui/SnapshotLog.h"

#include <QPlainTextEdit>

using namespace romanian_whist;

LogDock::LogDock(QPlainTextEdit* text, QWidget* parent)
    : QDockWidget(tr("Log"), parent)
    , text(text)
{
    // No undo history: the log is read-only, and a full game appends over a thousand
    // lines, each recorded as an undo command nothing can replay. Not a block cap,
    // because a whole game has to stay scrollable.
    text->setUndoRedoEnabled(false);

    setObjectName(QStringLiteral("logDock"));
    // At the bottom only: docked at the top it sits right under the menu bar, and
    // the bar's shadow lies across the log's title bar.
    setAllowedAreas(Qt::BottomDockWidgetArea);

    // Moved out of the .ui's central layout, which the window replaces: the font and the
    // read-only and no-wrap settings are set there, not here.
    setWidget(text);
}

void LogDock::newGame()
{
    haveStarted = false;

    text->clear();
}

void LogDock::frame(const GameSnapshot& snapshot)
{
    const auto now = std::chrono::steady_clock::now();

    // From the first snapshot rather than from process start: what is being
    // read off this column is the gap between frames, and a constant offset
    // only makes them harder to subtract by eye.
    if(!haveStarted)
    {
        started = now;
        haveStarted = true;
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - started);

    appendLine(snapshotlog::format(snapshot, elapsed));
}

void LogDock::prompt(const BetPrompt& bet)
{
    appendLine(snapshotlog::format(bet));
}

void LogDock::prompt(const PlayPrompt& play)
{
    appendLine(snapshotlog::format(play));
}

void LogDock::stopped()
{
    appendLine(tr("-- stopped --"));
}

void LogDock::gameOver(const std::vector<Standing>& standings)
{
    appendLine(tr("-- game over --"));

    for(const Standing& row : standings)
    {
        // One arg() taking three, not three chained: a player who names
        // themselves "%3" would otherwise have their own name swallow the score
        // that follows it. Same reason as SnapshotLog.cpp's table entries.
        appendLine(tr("   %1. %2  %3")
                       .arg(QString::number(row.place),
                            QString::fromStdString(row.name),
                            QString::number(row.score)));
    }
}

void LogDock::failed(const QString& what)
{
    appendLine(tr("-- the game thread failed: %1 --").arg(what));
}

void LogDock::appendLine(const QString& line)
{
    // Appended, not set whole: the document grows to over a thousand lines.
    // appendPlainText() follows the tail itself while the log is showing, and only
    // for a reader who was at the bottom, so nothing here scrolls.
    text->appendPlainText(line);
}
