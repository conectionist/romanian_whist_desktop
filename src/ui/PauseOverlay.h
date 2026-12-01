#ifndef PAUSE_OVERLAY_H
#define PAUSE_OVERLAY_H

#include "ui/Overlay.h"

// What the menu bar's Pause raises, and Esc: Resume, or abandon the game and go back to the
// main menu. It does not hold the game: OverlayStack does, as it shows and hides this, so that
// the menu being up and the game being held cannot come apart.
class PauseOverlay : public Overlay
{
    Q_OBJECT

public:
    explicit PauseOverlay(QWidget* parent = nullptr);

    // Resume, so Enter resumes.
    void focusDefault() override;

signals:
    void resumeRequested();
    void mainMenuRequested();

private:
    SheetButton* resume = nullptr;
    SheetButton* mainMenu = nullptr;
};

#endif
