#ifndef LOG_DOCK_H
#define LOG_DOCK_H

#include "core/GameSnapshot.h"
#include "engine/Prompts.h"

#include <romanian_whist/GameEngine.h>

#include <QDockWidget>
#include <QString>

#include <chrono>
#include <vector>

QT_BEGIN_NAMESPACE
class QPlainTextEdit;
QT_END_NAMESPACE

// The log, for when something looks wrong on the table: its elapsed column is the
// only record of the gaps between frames. A QDockWidget, because
// toggleViewAction() is the View menu's Log entry and stays in sync with it.
class LogDock : public QDockWidget
{
    Q_OBJECT

public:
    // `text` is the .ui's widget, taken out of the central widget the window replaces. That
    // one is deleted at the next event loop turn, so build this before one runs.
    LogDock(QPlainTextEdit* text, QWidget* parent);

    // A new game starts: the elapsed column is measured from a game's first snapshot, so
    // the log is cleared and its clock re-armed.
    void newGame();

    // One snapshot, with the time since the game's first.
    void frame(const GameSnapshot& snapshot);

    // What a player was asked.
    void prompt(const BetPrompt& bet);
    void prompt(const PlayPrompt& play);

    // The three endings.
    void stopped();
    void gameOver(const std::vector<romanian_whist::Standing>& standings);
    void failed(const QString& what);

private:
    void appendLine(const QString& line);

    QPlainTextEdit* text = nullptr;

    // Zero until the first snapshot arrives, which is what the log's elapsed
    // column is measured from. Cleared by newGame().
    std::chrono::steady_clock::time_point started;
    bool haveStarted = false;
};

#endif // LOG_DOCK_H
