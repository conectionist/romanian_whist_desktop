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

}

CoachTargets::CoachTargets(QWidget* _window, TableView* _view, TableScene* _scene)
    : window(_window), view(_view), scene(_scene)
{
}

std::optional<CoachLayer::Target> CoachTargets::locate(const tutorial::Spot& spot) const
{
    using tutorial::Part;

    // A scene rect in the window's pixels.
    const auto fromScene = [&](const QRectF& sceneRect)
    {
        const QRect inView = view->mapFromScene(sceneRect).boundingRect();
        return inWindow(view->viewport(), window, inView);
    };

    // A scene shape in the window's pixels, polygon by polygon.
    const auto regionOf = [&](const QPainterPath& sceneShape)
    {
        QRegion region;

        for(const QPolygonF& polygon : sceneShape.toFillPolygons())
        {
            const QPolygon inView = view->mapFromScene(polygon);
            region += QRegion(inView.translated(view->viewport()->mapTo(window, QPoint())));
        }

        return region;
    };

    // An item's own rect, if the item is showing.
    const auto ofItem = [&](const QGraphicsItem* item, const QRectF& local) -> std::optional<Target>
    {
        if(!item || !item->isVisible() || local.isEmpty())
            return std::nullopt;

        const QRect rect = fromScene(item->mapRectToScene(local));
        return Target{ rect, QRegion(rect) };
    };

    const auto ofPanel = [&](const QGraphicsItem* item)
    {
        return item ? ofItem(item, item->shape().boundingRect()) : std::nullopt;
    };

    HandItem* hand = scene->handItem();
    const auto seat = static_cast<std::size_t>(spot.seat < 0 ? 0 : spot.seat);

    switch(spot.part)
    {
    case Part::Hand:
    {
        QRectF covered;

        for(std::size_t slot = 0;; slot++)
        {
            const QPainterPath shape = hand->slotShape(slot);

            if(shape.isEmpty())
                break;

            covered |= shape.boundingRect();
        }

        if(!hand->isVisible() || covered.isEmpty())
            return std::nullopt;

        const QRect rect = fromScene(covered);
        return Target{ rect, QRegion(rect) };
    }

    case Part::HandCard:
    {
        if(spot.index < 0 || !hand->isVisible())
            return std::nullopt;

        const QPainterPath shape = hand->slotShape(static_cast<std::size_t>(spot.index));

        if(shape.isEmpty())
            return std::nullopt;

        const QRegion click = regionOf(shape);
        return Target{ click.boundingRect(), click };
    }

    case Part::BidStrip: return ofPanel(scene->bidStripItem());

    case Part::BidButton:
    {
        const BidStripItem* strip = scene->bidStripItem();
        return spot.index < 0
                 ? std::nullopt
                 : ofItem(strip, strip->buttonRect(static_cast<unsigned int>(spot.index)));
    }

    case Part::Trump:
    {
        const TrumpTrayItem* tray = scene->trumpTrayItem();
        return ofItem(tray, tray->frameRect());
    }

    case Part::PlayerCard:
    {
        const SeatItem* item = scene->seatItem(seat);
        return item ? ofItem(item, item->layoutFor().panel) : std::nullopt;
    }

    case Part::OpenCards:
    {
        const OpenCardsItem* item = scene->openCardsItem(seat);
        return item ? ofItem(item, item->rowRect()) : std::nullopt;
    }

    case Part::OpenCard:
    {
        const OpenCardsItem* item = scene->openCardsItem(seat);

        if(!item || !spot.card)
            return std::nullopt;

        const std::optional<QRectF> rect = item->rectOf(*spot.card);
        return rect ? ofItem(item, *rect) : std::nullopt;
    }

    case Part::TableCard:
    {
        const std::optional<QRectF> rect =
            scene->trickItem()->cardRect(static_cast<unsigned>(seat));

        if(!rect)
            return std::nullopt;

        const QRect inView = fromScene(*rect);
        return Target{ inView, QRegion(inView) };
    }

    case Part::TableCards:
    {
        const std::optional<QRectF> rect = scene->trickItem()->cardsRect();

        if(!rect)
            return std::nullopt;

        const QRect inView = fromScene(*rect);
        return Target{ inView, QRegion(inView) };
    }

    case Part::LeadMark:
    {
        const LeadMarkItem* mark = scene->leadMarkItem();
        return mark ? ofItem(mark, mark->boundingRect()) : std::nullopt;
    }

    case Part::RoundPanel: return ofPanel(scene->roundPanelItem());

    case Part::Scoreboard:
    {
        const std::optional<Target> board = ofPanel(scene->scoreboardItem());
        const std::optional<Target> tab = ofPanel(scene->scoreTabItem());

        if(!board || !tab)
            return board ? board : tab;

        const QRect both = board->rect.united(tab->rect);
        return Target{ both, QRegion(both) };
    }

    case Part::TrickPanel: return ofPanel(scene->trickPanelItem());

    case Part::LastTrickButton: return ofPanel(scene->lastTrickButton());

    case Part::LastTrickSheet:
    {
        const auto* sheet = window->findChild<LastTrickSheet*>();

        if(!sheet || !sheet->isVisible())
            return std::nullopt;

        const QRect rect = inWindow(sheet, window, sheet->sheetRect());
        return Target{ rect, QRegion(rect) };
    }

    case Part::LastTrickClose:
        return ofWidget(visibleNamed<QPushButton>(window, "closeLastTrick"), window);

    case Part::RoundResults:
    {
        const auto* sheet = window->findChild<RoundSheet*>();

        if(!sheet || !sheet->isVisible())
            return std::nullopt;

        const QRect rect = inWindow(sheet, window, sheet->sheetRect());
        return Target{ rect, QRegion(rect) };
    }

    case Part::RoundRow:
    {
        const auto* rows = visibleNamed<SheetTable>(window, "roundRows");

        if(!rows || static_cast<int>(seat) >= rows->rowCount())
            return std::nullopt;

        QRect row;

        for(int column = 0; rows->cell(static_cast<int>(seat), column); column++)
            row |= rows->cell(static_cast<int>(seat), column)->geometry();

        const QRect rect = inWindow(rows, window, row);
        return Target{ rect, QRegion(rect) };
    }

    case Part::RoundContinue:
        return ofWidget(visibleNamed<QPushButton>(window, "continueRound"), window);

    case Part::Standings:
    {
        const auto* rows = visibleNamed<SheetTable>(window, "standings");
        const auto* winner = visibleNamed<QLabel>(window, "announcement");

        if(!rows)
            return std::nullopt;

        QRect rect = inWindow(rows, window, rows->rect());

        if(winner)
            rect |= inWindow(winner, window, winner->rect());

        return Target{ rect, QRegion(rect) };
    }

    case Part::FinalHistory:
        return ofWidget(visibleNamed<QPushButton>(window, "gameOverHistory"), window);
    case Part::FinalNewGame:
        return ofWidget(visibleNamed<QPushButton>(window, "playAgain"), window);
    case Part::FinalMainMenu:
        return ofWidget(visibleNamed<QPushButton>(window, "gameOverMainMenu"), window);

    case Part::MenuBar: return ofWidget(window->findChild<MenuBar*>(), window);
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

    const QRectF board = tablespace::squareAround(tablespace::woodRadius);
    const QRect inView = view->mapFromScene(board).boundingRect();
    around.table = QRect(view->viewport()->mapTo(window, inView.topLeft()), inView.size());

    return around;
}
