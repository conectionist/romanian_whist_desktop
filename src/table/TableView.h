#ifndef TABLE_VIEW_H
#define TABLE_VIEW_H

#include <QGraphicsView>
#include <QTimer>

#include <optional>

class TableScene;

// The window onto the table. The scene is laid out once in table space
// (TableSpace.h) and this fits it to the window with a uniform scale, centred.
// While a resize settles it freezes devicepixels::effectiveRatio()'s answer.
class TableView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit TableView(TableScene* scene, QWidget* parent = nullptr);

    // tablespace::minimumViewport(): the size that draws the table at its
    // minimum scale. A HINT rather than a minimum size, so the layouts carry it up
    // to the window - which then refuses a size that would draw the table too
    // small to read - while a bare view, as the tests use, can still be squeezed.
    QSize minimumSizeHint() const override;

    // ENDS A RESIZE'S SETTLING, which the settle timer does on its own 150 ms after
    // the last resize event - see resizeEvent(). Public so a test can settle the
    // view at once rather than wait for it.
    void finishResize();

    // Whether a resize is settling: the pixmaps on the table are being drawn
    // scaled from a scale the resize painted them at, and are rasterized afresh
    // once it ends. Not true of a resize's first step, which is drawn sharp.
    bool isSettling() const { return frozenScale.has_value(); }

protected:
    void resizeEvent(QResizeEvent* event) override;

    // Notes the scale a resize painted at, which is the one it may freeze - see
    // resizeEvent().
    void paintEvent(QPaintEvent* event) override;

    // The room, over the whole viewport - see the definition.
    void drawBackground(QPainter* painter, const QRectF& rect) override;

private:
    // Scales the fit box to the viewport. See the definition.
    void fitTable();

    // The scene, as the TableScene it is - or null when it has none. ASKED OF
    // QGraphicsView each time rather than kept: Qt drops a scene from its views
    // when it is destroyed, so this cannot dangle.
    TableScene* tableScene() const;

    // THE RESIZE SETTLING. See resizeEvent().
    //
    // `fittedScale` is the scale of the last fit, zero before the first. The timer
    // runs from a resize until the window has stopped changing size for 150 ms -
    // a burst. `paintedInBurst` is a scale the viewport was painted at, unfrozen,
    // during the burst; `frozenScale`, the one the pixmaps are frozen at, once the
    // burst has gone on long enough to be a drag.
    qreal fittedScale = 0.0;
    QTimer settleTimer;
    std::optional<qreal> paintedInBurst;
    std::optional<qreal> frozenScale;
};

#endif
