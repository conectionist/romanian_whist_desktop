#ifndef COACH_TARGETS_H
#define COACH_TARGETS_H

#include "ui/CoachLayer.h"

#include <optional>

class QRect;
class QWidget;
class TableScene;
class TableView;

// Where the tutorial's spots are in the real window: the table's items through the view, the
// sheets and the menu bar through the window's widgets by name. A spot that is not on the
// screen now has no target.
class CoachTargets
{
public:
    CoachTargets(QWidget* window, TableView* view, TableScene* scene);

    [[nodiscard]] std::optional<CoachLayer::Target> locate(const tutorial::Spot& spot) const;

    // The panels and the table a bubble would rather not cover.
    [[nodiscard]] CoachLayer::Surroundings surroundings() const;

private:
    QWidget* window;
    TableView* view;
    TableScene* scene;
};

#endif
