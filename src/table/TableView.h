#ifndef TABLE_VIEW_H
#define TABLE_VIEW_H

#include <QGraphicsView>
#include <QTimer>

class TableScene;

// The window onto the table. The scene is laid out in table space (TableSpace.h), and
// this has it fit the table and its panels to the window (TableScene::fitTo()). While a
// resize settles it freezes the pictures on the table (devicepixels::setFrozen()).
class TableView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit TableView(TableScene* scene, QWidget* parent = nullptr);

    // tablelayout::leastViewport. A hint and not a minimum size, so the layouts
    // carry it up to the window while a bare view, as the tests use, can still be
    // squeezed.
    [[nodiscard]] QSize minimumSizeHint() const override;

    // Ends a resize's settling, which the settle timer does 150 ms after the last
    // resize event. Public so a test can settle the view at once.
    void finishResize();

    // Whether a resize is settling: the pixmaps on the table are being drawn
    // scaled from a scale the resize painted them at, and are rasterized afresh
    // once it ends. Not true of a resize's first step, which is drawn sharp.
    [[nodiscard]] bool isSettling() const { return frozen; }

signals:
    // The table was laid out again: where its items are on the screen has changed.
    void fitted();

protected:
    void resizeEvent(QResizeEvent* event) override;

    // Notes the scale a resize painted at, which is the one it may freeze.
    void paintEvent(QPaintEvent* event) override;

    // The room, over the whole viewport.
    void drawBackground(QPainter* painter, const QRectF& rect) override;

private:
    // Lays the table out for the viewport.
    void fitTable();

    // The scene, as the TableScene it is - or null when it has none. Asked of
    // QGraphicsView each time rather than kept: Qt drops a scene from its views
    // when it is destroyed, so this cannot dangle.
    [[nodiscard]] TableScene* tableScene() const;

    // The resize settling. The timer runs from a resize until the size is still for
    // 150 ms: a burst. `paintedInBurst` is whether a frame of it was drawn sharp.
    QTimer settleTimer;
    bool paintedInBurst = false;
    bool frozen = false;
};

#endif
