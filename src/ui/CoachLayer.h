#ifndef COACH_LAYER_H
#define COACH_LAYER_H

#include "paint/Panel.h"
#include "paint/Theme.h"
#include "tutorial/Coach.h"

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QRegion>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <optional>
#include <vector>

class QPushButton;
class SheetButton;

// The tutorial's picture of one step: the window dimmed, light through holes where the step
// points, a gold ring on what to click, and the coach's bubble. It takes the mouse and keys
// everywhere but over that one thing. Where things are is the locator's to say.
class CoachLayer : public QWidget
{
    Q_OBJECT

public:
    // Where a spot is in the window's pixels, and the part of it a click goes through on: the
    // rect for a spot that is a rectangle, a fan card's visible face for one that is not.
    struct Target
    {
        QRect rect;
        QRegion click;
    };

    using Locator = std::function<std::optional<Target>(const tutorial::Spot&)>;

    // What the bubble keeps off when it can, by cost and not by rule: the panels and buttons
    // that are not lit, the sheets that are open, and the table itself. A sheet has a scrim of
    // its own, so the dim over it is lighter.
    struct Surroundings
    {
        std::vector<QRect> panels;
        std::vector<QRect> sheets;
        QRect table;
    };

    using Surround = std::function<Surroundings()>;

    // The edge of the bubble its pointer is on, or none for a bubble that stands apart.
    enum class Side
    {
        None,
        Left,
        Right,
        Top,
        Bottom
    };

    // Covers `window` from now on, over its pages, sheets and menu bar.
    explicit CoachLayer(QWidget* window);

    void setTheme(const Theme::TablePalette& colours);
    void setLocator(Locator locator, Surround surroundings = {});

    // Shows `step`: dimmed, lit where it says, and the bubble beside what it lights if there is
    // room, else in the nearest free place.
    void showStep(const tutorial::Step& shown);

    // Between steps: nothing shown, and the mouse and keys still taken.
    void clear();

    // Where everything is, asked again: after the window or the table changed size.
    void relocate();

    // Tab stays among the bubble's buttons. True always while the layer is up, so that no
    // Tab leaves it.
    bool focusNextInside(bool forward);

    [[nodiscard]] bool hasStep() const { return step.has_value(); }
    [[nodiscard]] const tutorial::Step* shownStep() const { return step ? &*step : nullptr; }

    // What the tests read: the bubble, where the step count and each paragraph are in it, where
    // its pointer is, the spots as located, those with a ring, the clickable part, the dim, the
    // buttons and the size of the body's type.
    [[nodiscard]] QRect bubbleRect() const;
    [[nodiscard]] QRectF countRect() const;
    [[nodiscard]] QRectF paragraphBox(int index) const;
    [[nodiscard]] Side pointerSide() const { return placed.side; }
    [[nodiscard]] const std::vector<QRect>& litRects() const { return lit; }
    [[nodiscard]] const std::vector<QRect>& ringedRects() const { return ringed; }
    [[nodiscard]] QRegion clickRegion() const { return clickable; }
    [[nodiscard]] QColor dimColour() const;
    [[nodiscard]] QPushButton* nextButton() const;
    [[nodiscard]] QPushButton* leaveButton() const;
    [[nodiscard]] int bodyPixels() const { return frame.bodyFont.pixelSize(); }
    [[nodiscard]] int paragraphCount() const { return static_cast<int>(frame.paragraphs.size()); }

signals:
    void nextClicked();
    void leaveClicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // How a bubble of one width and type size is set out, in its own pixels.
    struct Frame
    {
        QSizeF size;
        qreal pad = 0.0;
        QFont titleFont;
        QFont bodyFont;
        QFont smallFont;
        QRectF titleBox;
        QStringList paragraphs;
        std::vector<QRectF> paragraphBoxes;
        qreal ruleAt = 0.0;
        QRectF foot;
        QRectF counted;
        QSize nextSize;
        qreal scale = 1.0;
    };

    struct Placement
    {
        QRectF box;
        Side side = Side::None;

        // The pointer's tip, along the side it is on, from that side's start.
        qreal along = 0.0;

        // The area of panels it covers.
        qreal covered = 0.0;
    };

    [[nodiscard]] std::optional<Frame> measure(int width, qreal scale) const;
    [[nodiscard]] std::optional<Placement> choose(const Frame& sized, const QRectF& anchor,
                                                  const std::vector<QRectF>& avoid,
                                                  const Surroundings& around) const;
    [[nodiscard]] std::optional<Placement>
    fit(const QRectF& anchor, const std::vector<QRectF>& avoid, const Surroundings& around);
    [[nodiscard]] std::optional<Placement> fitAnywhere(const QRectF& anchor,
                                                       const Surroundings& around);
    void place();
    void raiseSoon();
    void relocateSoon();
    void paintBubble(QPainter& painter) const;

    Theme::TablePalette palette = Theme::dark().table;
    mutable panel::Cache chrome;

    Locator locate;
    Surround surround;

    std::optional<tutorial::Step> step;
    std::vector<QRect> lit;
    std::vector<QRect> ringed;
    QRegion clickable;
    QPainterPath dim;
    bool sheetUp = false;

    Frame frame;
    Placement placed;

    SheetButton* next = nullptr;
    QPushButton* leave = nullptr;

    bool relocating = false;
};

#endif
