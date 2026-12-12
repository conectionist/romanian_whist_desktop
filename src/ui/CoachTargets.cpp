#include "CoachTargets.h"

#include "table/BidStripItem.h"
#include "table/HandItem.h"
#include "table/LeadMarkItem.h"
#include "table/OpenCardsItem.h"
#include "table/PanelTabItem.h"
#include "table/RoundPanelItem.h"
#include "table/ScoreboardItem.h"
#include "table/SeatItem.h"
#include "table/TableButtonItem.h"
#include "table/TableScene.h"
#include "table/TableSpace.h"
#include "table/TableView.h"
#include "table/TrickItem.h"
#include "table/TrickPanelItem.h"
#include "table/TrumpTrayItem.h"
#include "tutorial/Lesson.h"
#include "ui/GameOverPanel.h"
#include "ui/LastTrickSheet.h"
#include "ui/MenuBar.h"
#include "ui/Overlay.h"
#include "ui/RoundSheet.h"

#include <QGraphicsItem>
#include <QLabel>
#include <QPainterPath>
#include <QPolygonF>
#include <QPushButton>
#include <QWidget>

#include <cstddef>
#include <vector>

namespace
{

using Target = CoachLayer::Target;

// The one visible widget of type T with this name, under `window`.
template<typename T>
T* visibleNamed(const QWidget* window, const char* name)
{
    for(T* found : window->findChildren<T*>(QString::fromLatin1(name)))
    {
        if(found->isVisible())
            return found;
    }

    return nullptr;
}

QRect inWindow(const QWidget* widget, const QWidget* window, const QRect& inside)
{
    return QRect(widget->mapTo(window, inside.topLeft()), inside.size());
}

std::optional<Target> ofWidget(const QWidget* widget, const QWidget* window)
{
    if(!widget || !widget->isVisible())
        return std::nullopt;

    const QRect rect = inWindow(widget, window, widget->rect());
    return Target{ rect, QRegion(rect) };
}

// The table's scene seen through its view, in the window's pixels.
struct SceneMap
{
    const QWidget* window;
    const TableView* view;

    [[nodiscard]] QRect rect(const QRectF& sceneRect) const
    {
        const QRect inView = view->mapFromScene(sceneRect).boundingRect();
        return inWindow(view->viewport(), window, inView);
    }

    // A scene shape, polygon by polygon.
    [[nodiscard]] QRegion region(const QPainterPath& sceneShape) const
    {
        QRegion region;

        for(const QPolygonF& polygon : sceneShape.toFillPolygons())
        {
            const QPolygon inView = view->mapFromScene(polygon);
            region += QRegion(inView.translated(view->viewport()->mapTo(window, QPoint())));
        }

        return region;
    }

    [[nodiscard]] Target boxed(const QRectF& sceneRect) const
    {
        const QRect inWin = rect(sceneRect);
        return Target{ inWin, QRegion(inWin) };
    }

    // An item's own rect, if the item is showing.
    [[nodiscard]] std::optional<Target> item(const QGraphicsItem* shown, const QRectF& local) const
    {
        if(!shown || !shown->isVisible() || local.isEmpty())
            return std::nullopt;

        return boxed(shown->mapRectToScene(local));
    }

    [[nodiscard]] std::optional<Target> panel(const QGraphicsItem* shown) const
    {
        return shown ? item(shown, shown->shape().boundingRect()) : std::nullopt;
    }

    [[nodiscard]] std::optional<Target> boxedIf(const std::optional<QRectF>& sceneRect) const
    {
        return sceneRect ? std::optional<Target>(boxed(*sceneRect)) : std::nullopt;
    }
};

// What of a hand card shows: its panel next to your name sits over the cards' lower edge.
QPainterPath shownOf(const HandItem* hand, std::size_t slot, const QPainterPath& coveredByPanel)
{
    return hand->slotShape(slot).subtracted(coveredByPanel);
}

// All of the hand's cards, as far as they show.
std::optional<Target> handTarget(const SceneMap& map, const HandItem* hand,
                                 const QPainterPath& coveredByPanel)
{
    QRectF shown;

    for(std::size_t slot = 0; !hand->slotShape(slot).isEmpty(); slot++)
        shown |= shownOf(hand, slot, coveredByPanel).boundingRect();

    if(!hand->isVisible() || shown.isEmpty())
        return std::nullopt;

    return map.boxed(shown);
}

// One card of the hand, where it shows: only there does a click reach it.
std::optional<Target> handCardTarget(const SceneMap& map, const HandItem* hand, int index,
                                     const QPainterPath& coveredByPanel)
{
    if(index < 0 || !hand->isVisible())
        return std::nullopt;

    const QPainterPath shape = shownOf(hand, static_cast<std::size_t>(index), coveredByPanel);

    if(shape.isEmpty())
        return std::nullopt;

    const QRegion click = map.region(shape);
    return Target{ click.boundingRect(), click };
}

// Your player card, in the scene: empty when it is not showing.
QPainterPath humanPanelPath(const TableScene* scene)
{
    const SeatItem* item = scene->seatItem(static_cast<std::size_t>(tutorial::kHumanSeat));
    QPainterPath path;

    if(item && item->isVisible())
        path.addRect(item->mapRectToScene(item->layoutFor().panel));

    return path;
}

std::optional<Target> bidButtonTarget(const SceneMap& map, const BidStripItem* strip, int index)
{
    if(index < 0)
        return std::nullopt;

    return map.item(strip, strip->buttonRect(static_cast<unsigned int>(index)));
}

std::optional<Target> openCardTarget(const SceneMap& map, const OpenCardsItem* item,
                                     const std::optional<romanian_whist::Card>& card)
{
    if(!item || !card)
        return std::nullopt;

    const std::optional<QRectF> rect = item->rectOf(*card);
    return rect ? map.item(item, *rect) : std::nullopt;
}

// The words on the round panel that say how many cards are dealt.
std::optional<Target> cardsDealtTarget(const SceneMap& map, const RoundPanelItem* panel)
{
    return panel ? map.item(panel, panel->dealtRect()) : std::nullopt;
}

// The scoreboard and its tab, as one.
std::optional<Target> scoreboardTarget(const SceneMap& map, const TableScene* scene)
{
    const std::optional<Target> board = map.panel(scene->scoreboardItem());
    const std::optional<Target> tab = map.panel(scene->scoreTabItem());

    if(!board || !tab)
        return board ? board : tab;

    const QRect both = board->rect.united(tab->rect);
    return Target{ both, QRegion(both) };
}

// The scoreboard's run column, where it is drawn.
std::optional<Target> runColumnTarget(const SceneMap& map, const ScoreboardItem* board)
{
    return board ? map.item(board, board->runRect()) : std::nullopt;
}

template<typename Sheet>
std::optional<Target> sheetTarget(const QWidget* window)
{
    const auto* sheet = window->findChild<Sheet*>();

    if(!sheet || !sheet->isVisible())
        return std::nullopt;

    const QRect rect = inWindow(sheet, window, sheet->sheetRect());
    return Target{ rect, QRegion(rect) };
}

std::optional<Target> buttonTarget(const QWidget* window, const char* name)
{
    return ofWidget(visibleNamed<QPushButton>(window, name), window);
}

// One player's row of the round sheet.
std::optional<Target> roundRowTarget(const QWidget* window, int row)
{
    const auto* rows = visibleNamed<SheetTable>(window, "roundRows");

    if(!rows || row >= rows->rowCount())
        return std::nullopt;

    QRect cells;

    for(int column = 0; rows->cell(row, column); column++)
        cells |= rows->cell(row, column)->geometry();

    const QRect rect = inWindow(rows, window, cells);
    return Target{ rect, QRegion(rect) };
}

// The final standings from the title down: the title, the announcement of the winner and the
// table.
std::optional<Target> standingsTarget(const QWidget* window)
{
    const auto* rows = visibleNamed<SheetTable>(window, "standings");

    if(!rows)
        return std::nullopt;

    QRect rect = inWindow(rows, window, rows->rect());

    for(const char* name : { "announcement", "gameOverTitle" })
    {
        if(const auto* label = visibleNamed<QLabel>(window, name))
            rect |= inWindow(label, window, label->rect());
    }

    return Target{ rect, QRegion(rect) };
}

}

CoachTargets::CoachTargets(QWidget* _window, TableView* _view, TableScene* _scene)
    : window(_window), view(_view), scene(_scene)
{
}

std::optional<CoachLayer::Target> CoachTargets::locate(const tutorial::Spot& spot) const
{
    using tutorial::Part;

    const SceneMap map{ window, view };
    const auto seat = static_cast<std::size_t>(spot.seat < 0 ? 0 : spot.seat);

    switch(spot.part)
    {
    case Part::Hand: return handTarget(map, scene->handItem(), humanPanelPath(scene));
    case Part::HandCard:
        return handCardTarget(map, scene->handItem(), spot.index, humanPanelPath(scene));
    case Part::BidStrip:  return map.panel(scene->bidStripItem());
    case Part::BidButton: return bidButtonTarget(map, scene->bidStripItem(), spot.index);

    case Part::Trump:
    {
        const TrumpTrayItem* tray = scene->trumpTrayItem();
        return map.item(tray, tray->frameRect());
    }

    case Part::PlayerCard:
    {
        const SeatItem* item = scene->seatItem(seat);
        return item ? map.item(item, item->layoutFor().panel) : std::nullopt;
    }

    case Part::OpenCards:
    {
        const OpenCardsItem* item = scene->openCardsItem(seat);
        return item ? map.item(item, item->rowRect()) : std::nullopt;
    }

    case Part::OpenCard: return openCardTarget(map, scene->openCardsItem(seat), spot.card);
    case Part::TableCard:
        return map.boxedIf(scene->trickItem()->cardRect(static_cast<unsigned>(seat)));
    case Part::TableCards: return map.boxedIf(scene->trickItem()->cardsRect());

    case Part::LeadMark:
    {
        const LeadMarkItem* mark = scene->leadMarkItem();
        return mark ? map.item(mark, mark->boundingRect()) : std::nullopt;
    }

    case Part::RoundPanel:      return map.panel(scene->roundPanelItem());
    case Part::CardsDealt:      return cardsDealtTarget(map, scene->roundPanelItem());
    case Part::Scoreboard:      return scoreboardTarget(map, scene);
    case Part::RunColumn:       return runColumnTarget(map, scene->scoreboardItem());
    case Part::TrickPanel:      return map.panel(scene->trickPanelItem());
    case Part::LastTrickButton: return map.panel(scene->lastTrickButton());

    case Part::LastTrickSheet: return sheetTarget<LastTrickSheet>(window);
    case Part::LastTrickClose: return buttonTarget(window, "closeLastTrick");
    case Part::RoundResults:   return sheetTarget<RoundSheet>(window);
    case Part::RoundRow:       return roundRowTarget(window, static_cast<int>(seat));
    case Part::RoundContinue:  return buttonTarget(window, "continueRound");
    case Part::Standings:      return standingsTarget(window);
    case Part::FinalHistory:   return buttonTarget(window, "gameOverHistory");
    case Part::FinalNewGame:   return buttonTarget(window, "playAgain");
    case Part::FinalMainMenu:  return buttonTarget(window, "gameOverMainMenu");
    case Part::MenuBar:        return ofWidget(window->findChild<MenuBar*>(), window);
    }

    return std::nullopt;
}

CoachLayer::Surroundings CoachTargets::surroundings() const
{
    using tutorial::Part;

    CoachLayer::Surroundings around;

    const auto add = [&](const tutorial::Spot& spot)
    {
        const std::optional<Target> target = locate(spot);

        if(target)
            around.panels.push_back(target->rect);
    };

    for(int seat = 0; seat < 6; seat++)
    {
        tutorial::Spot spot;
        spot.seat = seat;

        spot.part = Part::PlayerCard;
        add(spot);

        spot.part = Part::OpenCards;
        add(spot);
    }

    for(const Part part :
        { Part::TrickPanel, Part::RoundPanel, Part::Scoreboard, Part::LastTrickButton, Part::Hand,
          Part::BidStrip, Part::Trump, Part::TableCards, Part::MenuBar })
    {
        tutorial::Spot spot;
        spot.part = part;
        add(spot);
    }

    for(const Overlay* sheet : window->findChildren<Overlay*>())
    {
        if(sheet->isVisible())
            around.sheets.push_back(inWindow(sheet, window, sheet->sheetRect()));
    }

    const QRectF board = tablespace::squareAround(tablespace::woodRadius);
    const QRect inView = view->mapFromScene(board).boundingRect();
    around.table = QRect(view->viewport()->mapTo(window, inView.topLeft()), inView.size());

    return around;
}
