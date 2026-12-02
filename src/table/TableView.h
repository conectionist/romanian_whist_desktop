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

    // tablespace::minimumViewport(). A hint and not a minimum size, so the layouts
    // carry it up to the window while a bare view, as the tests use, can still be
    // squeezed.
    [[nodiscard]] QSize minimumSizeHint() const override;

    // Ends a resize's settling, which the settle timer does 150 ms after the last
    // resize event. Public so a test can settle the view at once.
    void finishResize();

    // Whether a resize is settling: the pixmaps on the table are being drawn
    // scaled from a scale the resize painted them at, and are rasterized afresh
    // once it ends. Not true of a resize's first step, which is drawn sharp.
    [[nodiscard]] bool isSettling() const { return frozenScale.has_value(); }

protected:
    void resizeEvent(QResizeEvent* event) override;

    // Notes the scale a resize painted at, which is the one it may freeze.
    void paintEvent(QPaintEvent* event) override;

    // The room, over the whole viewport.
    void drawBackground(QPainter* painter, const QRectF& rect) override;

private:
    // Scales the fit box to the viewport.
    void fitTable();

    // The scene, as the TableScene it is - or null when it has none. Asked of
    // QGraphicsView each time rather than kept: Qt drops a scene from its views
    // when it is destroyed, so this cannot dangle.
    [[nodiscard]] TableScene* tableScene() const;

    // The resize settling. `fittedScale` is the last fit's scale. The timer runs from
    // a resize until the size is still for 150 ms: a burst. `paintedInBurst` is a scale
    // painted unfrozen during it; `frozenScale` is the one the pixmaps are frozen at.
    qreal fittedScale = 0.0;
    QTimer settleTimer;
    std::optional<qreal> paintedInBurst;
    std::optional<qreal> frozenScale;
};

#endif
