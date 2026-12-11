#include <catch2/catch_test_macros.hpp>

#include "RestingMouse.h"
#include "WindowDriving.h"
#include "paint/CardRenderer.h"
#include "paint/Theme.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/LastTrickSheet.h"
#include "ui/NewGameDialog.h"
#include "ui/Overlay.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QCursor>
#include <QFocusEvent>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QVariant>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

// What every sheet over the page shares: the pause menu, the round sheet, the game-over panel,
// Rules, Settings, the Round history and the Last trick.
namespace
{
// The smallest sheet: one button on the plaque.
class TestSheet : public Overlay
{
public:
    explicit TestSheet(QWidget* parent) : Overlay(parent)
    {
        button = new QPushButton(QStringLiteral("OK"), panel());
        panelLayout()->addWidget(button);
    }

    void focusDefault() override { button->setFocus(Qt::OtherFocusReason); }

    QWidget* plaque() const { return panel(); }

    QPushButton* button = nullptr;
};

// Every colour channel within `tolerance` of the other's.
bool near(const QColor& a, const QColor& b, int tolerance)
{
    return std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance
        && std::abs(a.blue() - b.blue()) <= tolerance
        && std::abs(a.alpha() - b.alpha()) <= tolerance;
}

// What a widget paints itself, and nothing behind it: without the empty flags,
// render() lays the window's background down first.
QImage ownPixels(QWidget& widget)
{
    QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    widget.render(&image, QPoint(), QRegion(), QWidget::RenderFlags());
    return image;
}

// Every sheet, filled as it is filled in a game, each on a page of its own of
// `size`: every one the window raises. Rules is the fourth.
struct EverySheet
{
    // The last trick's art comes first so that it outlives the sheet drawn from it: members are
    // destroyed in the reverse of their order here, and the pages delete the sheets.
    CardRenderer cards;

    std::vector<std::unique_ptr<QWidget>> pages;
    std::vector<Overlay*> sheets;

    explicit EverySheet(QSize size)
    {
        const auto page = [this, size]
        {
            pages.push_back(std::make_unique<QWidget>());
            pages.back()->resize(size);
            return pages.back().get();
        };

        sheets.push_back(new PauseOverlay(page()));

        RoundSheet* round = new RoundSheet(page());
        RoundResult result;
        result.roundNumber = 7;
        result.roundCount = 26;
        result.trickCount = 6;
        result.hasTrump = true;
        result.trump = romanian_whist::Card(romanian_whist::Rank::King,
                                            romanian_whist::Suit::Hearts);
        result.nextRoundCountsForStreaks = true;

        for(const char* name : { "Ana", "Bogdan", "Cristina", "Dan", "Elena", "Player" })
        {
            RoundSeatResult seat;
            seat.name = name;
            seat.hasBet = true;
            seat.bet = 2;
            seat.tricksWon = 1;
            seat.roundScore = -1;
            seat.totalScore = 30;
            seat.lossStreak = 4;
            result.seats.push_back(seat);
        }

        round->showResult(result);
        sheets.push_back(round);

        GameOverPanel* over = new GameOverPanel(page());
        std::vector<romanian_whist::Standing> standings;

        for(unsigned int i = 0; i < 6; i++)
            standings.push_back({ romanian_whist::Seat{ i }, "Seat " + std::to_string(i),
                                  40 - static_cast<int>(i), i + 1 });

        over->showResult(standings, { standings.front() });
        sheets.push_back(over);

        RulesSheet* rules = new RulesSheet(page());
        newgame::Config config = newgame::defaults();
        config.all1GamesAreForehead = true;
        config.endWithForeheadAndHidden = true;
        rules->showRules(config);
        sheets.push_back(rules);

        sheets.push_back(new SettingsSheet(page()));

        // Three rounds of a six-seat game of the longest names the New Game dialog takes: the
        // widest history there can be, short enough to fit unscrolled.
        HistorySheet* history = new HistorySheet(page());
        std::vector<RoundResult> rounds;
        std::vector<QString> names;

        for(unsigned int r = 1; r <= 3; r++)
        {
            RoundResult scored = result;
            scored.roundNumber = r;
            scored.trickCount = 1;

            for(RoundSeatResult& seat : scored.seats)
                seat.name = "Bartholomew Fairbank";

            rounds.push_back(scored);
        }

        for(std::size_t i = 0; i < 6; i++)
            names.push_back(QStringLiteral("Bartholomew Fairbank"));

        history->showHistory(rounds, names);
        sheets.push_back(history);

        LastTrickSheet* last = new LastTrickSheet(page());
        last->setCards(&cards);
        lasttrick::Trick trick;
        trick.roundNumber = 7;

        for(unsigned int i = 0; i < 6; i++)
            trick.cards.push_back({ romanian_whist::Card(romanian_whist::Rank::Ace,
                                                         romanian_whist::Suit::Spades),
                                    i, QStringLiteral("Bartholomew Fairbank"), i == 2 });

        last->showTrick(trick, 7);
        sheets.push_back(last);

        for(Overlay* sheet : sheets)
        {
            sheet->parentWidget()->show();
            sheet->show();
        }

        QCoreApplication::processEvents();
    }
};

}

TEST_CASE("An overlay dims what is behind it in the theme's colour", "[overlay]")
{
    QWidget page;
    page.resize(400, 300);

    TestSheet sheet(&page);
    sheet.setGeometry(page.rect());
    sheet.setTheme(Theme::dark());

    const QImage image = ownPixels(sheet);

    // A corner, well away from the sheet in the middle: the scrim.
    REQUIRE(near(image.pixelColor(2, 2), Theme::dark().table.scrim, 1));
}

// The panel is the table's own, painted round the sheet and not as a widget's background: the
// plaque the words sit on is transparent, and the gold border and dark gradient are painted round
// it.
TEST_CASE("A sheet is drawn in the table's panel and its words in cream", "[overlay]")
{
    QWidget page;
    page.resize(900, 600);

    TestSheet sheet(&page);
    sheet.setTheme(Theme::dark());
    page.show();
    sheet.show();
    QCoreApplication::processEvents();

    REQUIRE_FALSE(sheet.plaque()->autoFillBackground());
    REQUIRE(sheet.plaque()->palette().color(QPalette::WindowText) == Theme::dark().table.cream);

    const QImage image = ownPixels(sheet);
    const QRect frame = sheet.sheetRect();

    // The border, gold, along the middle of the sheet's top edge; and just inside
    // the inset lines, the panel's gradient over the scrim, much darker than it.
    const QColor border = image.pixelColor(frame.center().x(), frame.top());
    const QColor inside = image.pixelColor(frame.center().x(), frame.top() + 8);

    REQUIRE(near(border, Theme::dark().table.panelBorder, 12));
    REQUIRE(inside.lightness() < 40);
    REQUIRE(inside != image.pixelColor(2, 2));
}

TEST_CASE("A sheet is as wide as what it holds, and centred on the page", "[overlay]")
{
    QWidget page;
    page.resize(1920, 1034);

    TestSheet sheet(&page);
    page.show();
    sheet.show();
    QCoreApplication::processEvents();

    const QRect frame = sheet.sheetRect();

    REQUIRE(frame.width()
            == sheet.button->sizeHint().width() + 2 * (sheet::border + sheet::paddingX));
    REQUIRE(std::abs(frame.center().x() - page.rect().center().x()) <= 1);
    REQUIRE(std::abs(frame.center().y() - page.rect().center().y()) <= 1);
}

TEST_CASE("A sheet with a long line is 720 wide, and the line wraps", "[overlay]")
{
    QWidget page;
    page.resize(1920, 1034);

    TestSheet sheet(&page);
    QLabel* line =
        new QLabel(QString(QStringLiteral("A line far longer than a sheet. ")).repeated(8),
                   sheet.plaque());
    line->setWordWrap(true);
    sheet.plaque()->layout()->addWidget(line);

    page.show();
    sheet.show();
    QCoreApplication::processEvents();

    // Wrapped is more than one line: how many depends on the platform's font, which is narrower on
    // Windows than on Linux.
    REQUIRE(sheet.sheetRect().width() == sheet::width);
    REQUIRE(line->height() > line->fontMetrics().height());
}

// In a window too small for it, a sheet narrows to the page less its margins, and what does not fit
// scrolls, as the mock-up's .sheet does past its max-height. The smallest page is the table's
// minimum viewport, 709 x 495.
TEST_CASE("Every sheet stays on the page at the smallest window and a tall one scrolls there",
          "[overlay]")
{
    EverySheet every(QSize(709, 495));

    for(Overlay* sheet : every.sheets)
    {
        INFO(sheet->metaObject()->className());

        const QRect page = sheet->parentWidget()->rect().adjusted(sheet::pageMargin,
                                                                  sheet::pageMargin,
                                                                  -sheet::pageMargin,
                                                                  -sheet::pageMargin);

        REQUIRE(page.contains(sheet->sheetRect()));
    }

    // The tallest of them, a six-seat round's results, scrolls rather than leaving the page.
    QScrollArea* scroll = every.sheets[1]->findChild<QScrollArea*>();
    REQUIRE(scroll != nullptr);
    REQUIRE(scroll->verticalScrollBar()->maximum() > 0);

    // The rules of a game that deals both special rounds are longer still, but scroll inside
    // their views, under a switch and a Close that stay put.
    Overlay* rules = every.sheets[3];
    QScrollArea* body = rules->findChild<QScrollArea*>(QString(), Qt::FindDirectChildrenOnly);
    REQUIRE(body != nullptr);
    REQUIRE(body->verticalScrollBar()->maximum() == 0);

    QStackedWidget* views = rules->findChild<QStackedWidget*>(QStringLiteral("rulesPages"));
    REQUIRE(views != nullptr);

    QScrollArea* glance = qobject_cast<QScrollArea*>(views->currentWidget());
    REQUIRE(glance != nullptr);
    REQUIRE(glance->verticalScrollBar()->maximum() > 0);

    // And at the screenshot's size, none does.
    EverySheet roomy(QSize(1920, 1034));

    // Each as wide as what it holds and no wider than 720: the pause menu, a title and two
    // buttons, far narrower.
    for(Overlay* sheet : roomy.sheets)
    {
        INFO(sheet->metaObject()->className());

        QScrollArea* area = driving::requireChild<QScrollArea>(*sheet);
        REQUIRE(area->verticalScrollBar()->maximum() == 0);
        REQUIRE(sheet->sheetRect().width() <= sheet::width);

        if(qobject_cast<PauseOverlay*>(sheet))
            REQUIRE(sheet->sheetRect().width() < sheet::width / 2);
    }
}

TEST_CASE("A sheet whose body scrolls is widened by the bar, not clipped by it", "[overlay]")
{
    // Wide enough for every sheet, and too short for any: each one scrolls.
    EverySheet every(QSize(1920, 100));

    for(Overlay* sheet : every.sheets)
    {
        INFO(sheet->metaObject()->className());

        QScrollArea* area = driving::requireChild<QScrollArea>(*sheet);
        REQUIRE(area->verticalScrollBar()->maximum() > 0);

        // A body wider than the room beside the bar is cut off on the right: there is no
        // horizontal scroll bar to reach the rest.
        REQUIRE(area->widget()->width() <= area->viewport()->width());
    }
}

TEST_CASE("Every sheet centres its title and its buttons", "[overlay]")
{
    EverySheet every(QSize(1920, 1034));

    for(Overlay* sheet : every.sheets)
    {
        INFO(sheet->metaObject()->className());

        int titles = 0;

        for(const QLabel* label : sheet->findChildren<QLabel*>())
        {
            const QVariant role = label->property("sheet.role");

            if(role.isValid() && role.toInt() == static_cast<int>(sheet::Role::Title))
            {
                REQUIRE((label->alignment() & Qt::AlignHCenter) != 0);

                // Down the row too, as a label is unless told otherwise.
                REQUIRE((label->alignment() & Qt::AlignVCenter) != 0);
                titles++;
            }
        }

        REQUIRE(titles == 1);

        QRect buttons;
        const QWidget* holder = nullptr;

        for(const SheetButton* button : sheet->findChildren<SheetButton*>())
        {
            if(button->isVisible())
            {
                buttons |= button->geometry();
                holder = button->parentWidget();
            }
        }

        REQUIRE(holder != nullptr);
        REQUIRE(std::abs(buttons.center().x() - holder->rect().center().x()) <= 1);
    }
}

// placeSheet() runs on each of the body's layout requests and invalidates the body's layouts, which
// posts another request: left in the queue, that would lay an open sheet out again on every turn of
// the event loop and keep a core busy.
TEST_CASE("An open sheet stops laying itself out once it is laid out", "[overlay]")
{
    // A layout request counted as it reaches the body.
    class Requests : public QObject
    {
    public:
        int count = 0;

    protected:
        bool eventFilter(QObject*, QEvent* event) override
        {
            if(event->type() == QEvent::LayoutRequest)
                count++;

            return false;
        }
    };

    // Roomy, and at the smallest window, where Rules scrolls.
    for(const QSize size : { QSize(1920, 1034), QSize(709, 495) })
    {
        EverySheet every(size);
        driving::pump(100);

        std::vector<std::unique_ptr<Requests>> counted;

        for(Overlay* sheet : every.sheets)
        {
            counted.push_back(std::make_unique<Requests>());
            QWidget* body = driving::requireChild<QScrollArea>(*sheet)->widget();
            REQUIRE(body != nullptr);
            body->installEventFilter(counted.back().get());
        }

        driving::pump(300);

        for(std::size_t i = 0; i < every.sheets.size(); i++)
        {
            INFO(every.sheets[i]->metaObject()->className()
                 << " at " << size.width() << "x" << size.height());
            REQUIRE(counted[i]->count == 0);
        }
    }
}

// The window's order: Rules is built at start-up and laid out with no rules in it, and its rules
// arrive when the bar's Rules is first pressed. Its list sits in a row that would keep the height
// it measured empty, one line, and open the sheet as a sliver with a scroll bar.
TEST_CASE("A sheet filled after it was laid out is sized to what it then holds", "[overlay]")
{
    QWidget page;
    page.resize(1280, 754);

    // Hidden from the first, as the window keeps it until Rules is pressed.
    RulesSheet sheet(&page);
    sheet.hide();
    page.show();
    QCoreApplication::processEvents();

    newgame::Config config = newgame::defaults();
    config.endWithForeheadAndHidden = true;
    sheet.showRules(config);

    sheet.show();
    QCoreApplication::processEvents();

    QScrollArea* scroll = sheet.findChild<QScrollArea*>();
    REQUIRE(scroll != nullptr);

    // The whole list fits a page this tall, so nothing scrolls, and the sheet is
    // far taller than a title, one line and a button.
    REQUIRE(scroll->verticalScrollBar()->maximum() == 0);
    REQUIRE(sheet.sheetRect().height() > 300);
}

TEST_CASE("A sheet button lights under the cursor and when Tab brings the keyboard", "[overlay]")
{
    QWidget page;
    page.resize(400, 200);

    // Away from the page's corner, where the offscreen platform keeps its cursor.
    SheetButton* button = new SheetButton(QStringLiteral("Resume"), SheetButton::Kind::Primary,
                                          &page);
    button->move(150, 60);

    QPushButton* other = new QPushButton(QStringLiteral("Other"), &page);
    other->move(150, 140);

    page.show();
    QCoreApplication::processEvents();

    REQUIRE_FALSE(button->underMouse());
    REQUIRE_FALSE(button->isLit());

    // The focus a sheet gives its default button is not a ring: a browser draws no :focus-visible
    // for focus the page moved there itself.
    button->setFocus(Qt::OtherFocusReason);
    REQUIRE(page.focusWidget() == button);
    REQUIRE_FALSE(button->isLit());

    // Brought there by Tab, it is.
    other->setFocus(Qt::OtherFocusReason);
    button->setFocus(Qt::TabFocusReason);
    REQUIRE(button->isLit());

    // And it goes out with the keyboard.
    other->setFocus(Qt::TabFocusReason);
    REQUIRE_FALSE(button->isLit());

    // Under the cursor: what Qt marks a widget the pointer is over, which a sent
    // enter event does not set.
    button->setAttribute(Qt::WA_UnderMouse, true);
    REQUIRE(button->isLit());

    button->setAttribute(Qt::WA_UnderMouse, false);
    REQUIRE_FALSE(button->isLit());
}

TEST_CASE("Tab lights a sheet's only button though the keyboard is already on it", "[overlay]")
{
    // The history has one button, Close, which the sheet puts the keyboard on as it
    // opens - unlit, as a page's own focus is. Tab finds nowhere else to go; it must
    // still show where the keyboard is.
    QWidget page;
    page.resize(1280, 754);

    HistorySheet sheet(&page);
    sheet.showHistory({}, {});
    page.show();
    sheet.show();
    QCoreApplication::processEvents();

    sheet.focusDefault();

    SheetButton* close = sheet.findChild<SheetButton*>(QStringLiteral("closeHistory"));
    REQUIRE(close != nullptr);
    REQUIRE(page.focusWidget() == close);
    REQUIRE_FALSE(close->isLit());

    REQUIRE(sheet.focusNextInside(true));
    REQUIRE(page.focusWidget() == close);
    REQUIRE(close->isLit());
}

TEST_CASE("A quiet sheet button has no fill and a primary one is green", "[overlay]")
{
    SheetButton quiet(QStringLiteral("Main menu"), SheetButton::Kind::Quiet);
    SheetButton primary(QStringLiteral("Main menu"), SheetButton::Kind::Primary);

    quiet.resize(quiet.sizeHint());
    primary.resize(primary.sizeHint());

    REQUIRE(quiet.sizeHint() == primary.sizeHint());

    const QImage quietPixels = ownPixels(quiet);
    const QImage primaryPixels = ownPixels(primary);

    // Inside the border, clear of the label: under the top border, a little in.
    const QPoint at(6, 3);

    REQUIRE(quietPixels.pixelColor(at).alpha() == 0);

    const QColor green = primaryPixels.pixelColor(at);
    REQUIRE(green.alpha() == 255);
    REQUIRE(green.green() > green.red());
    REQUIRE(green.green() > green.blue());
}

TEST_CASE("A sheet table rules its headings and every row", "[overlay]")
{
    SheetTable table;
    table.setColumns({ { QStringLiteral("Player"), Qt::AlignLeft }, { QStringLiteral("Total") } });
    table.addRow({ { QStringLiteral("Ana") }, { QStringLiteral("41") } });
    table.addRow({ { QStringLiteral("Bogdan") }, { QStringLiteral("33") } });

    table.resize(400, table.sizeHint().height());
    table.show();
    QCoreApplication::processEvents();

    REQUIRE(table.rowCount() == 2);

    // A block, because clearRows() below deletes the labels.
    {
        QLabel* bogdan = driving::requireCell(table, 1, 0);
        REQUIRE(bogdan->text() == QStringLiteral("Bogdan"));
    }

    REQUIRE(table.cell(2, 0) == nullptr);

    const QImage image = ownPixels(table);
    const Theme::TablePalette palette = Theme::dark().table;

    // Down the table's right-hand edge, clear of every word: one rule under the
    // headings and one under each row, the headings' the brighter.
    std::vector<int> ruled;

    for(int y = 0; y < image.height(); y++)
    {
        if(image.pixelColor(image.width() - 1, y).alpha() > 0)
            ruled.push_back(y);
    }

    REQUIRE(ruled.size() == 3);

    // Read back from a premultiplied image, a colour at a tenth of full alpha is
    // only good to a few levels in each channel; the alpha says which rule it is.
    const QColor head = image.pixelColor(image.width() - 1, ruled[0]);
    const QColor row = image.pixelColor(image.width() - 1, ruled[1]);

    INFO("head " << head.name(QColor::HexArgb).toStdString() << ", row "
                 << row.name(QColor::HexArgb).toStdString());
    REQUIRE(std::abs(head.alpha() - palette.sheetHeadRule.alpha()) <= 1);
    REQUIRE(std::abs(row.alpha() - palette.sheetRowRule.alpha()) <= 1);
    REQUIRE(near(head, palette.sheetHeadRule, 4));
    REQUIRE(near(row, palette.sheetRowRule, 12));
    REQUIRE(ruled.back() == image.height() - 1);

    // Cleared, the headings stay and the rows go.
    table.clearRows();
    REQUIRE(table.rowCount() == 0);
    REQUIRE(table.cell(0, 0) == nullptr);
}

TEST_CASE("The keyboard scrolls a sheet whose body does not fit", "[overlay]")
{
    // The scroll area is never a Tab stop, so the keyboard is on a button, which takes neither Page
    // Up nor Home and passes them to the scroll area it sits in. A footer outside the scroll area
    // would leave the top out of reach once a Tab to Continue had scrolled to the bottom.
    EverySheet every(QSize(709, 495));
    Overlay* round = every.sheets[1];

    QScrollArea* scroll = round->findChild<QScrollArea*>();
    REQUIRE(scroll != nullptr);

    QScrollBar* bar = scroll->verticalScrollBar();
    REQUIRE(bar->maximum() > 0);

    // As a Tab to it leaves things (Overlay::focusNextInside()).
    QPushButton* close = round->findChild<QPushButton*>("continueRound");
    REQUIRE(close != nullptr);

    close->setFocus(Qt::TabFocusReason);
    scroll->ensureWidgetVisible(close);
    REQUIRE(bar->value() == bar->maximum());

    // To the button, which passes on what it does not take.
    const auto press = [close](int key)
    {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
        QCoreApplication::sendEvent(close, &event);
    };

    press(Qt::Key_PageUp);
    REQUIRE(bar->value() < bar->maximum());

    press(Qt::Key_Home);
    REQUIRE(bar->value() == bar->minimum());

    press(Qt::Key_PageDown);
    REQUIRE(bar->value() > bar->minimum());

    press(Qt::Key_End);
    REQUIRE(bar->value() == bar->maximum());
}

TEST_CASE("A sheet's words are plain text unless the line asks for rich", "[overlay]")
{
    // A QLabel's default AutoText reads anything with a tag on its first line as markup, and the
    // announcement, the streak warning and a crash's message all carry what a player typed or an
    // exception said. Only the rules, which build their own markup, escaped, are rich.
    EverySheet every(QSize(1920, 1034));

    for(Overlay* sheet : every.sheets)
    {
        for(const QLabel* label : sheet->findChildren<QLabel*>())
        {
            INFO(sheet->metaObject()->className() << ", " << label->objectName().toStdString()
                                                  << ": " << label->text().left(40).toStdString());

            const bool rich = label->objectName() == QStringLiteral("rulesText");

            REQUIRE(label->textFormat() == (rich ? Qt::RichText : Qt::PlainText));
        }
    }
}

TEST_CASE("A sheet table shows a name as typed, markup and all", "[overlay]")
{
    // A QLabel's default AutoText reads a string that looks like markup as rich text, so a player
    // named <b>Dan</b> in the New Game dialog would show in bold, or <img src=x> as a broken
    // picture.
    SheetTable table;
    table.setColumns({ { QStringLiteral("Player"), Qt::AlignLeft }, { QStringLiteral("Total") } });
    table.addRow({ { QStringLiteral("<b>Dan</b>") }, { QStringLiteral("41") } });

    QLabel* name = driving::requireCell(table, 0, 0);
    REQUIRE(name->textFormat() == Qt::PlainText);
    REQUIRE(name->text() == QStringLiteral("<b>Dan</b>"));
}

TEST_CASE("A cell's marks keep to its left edge and its text to the right", "[overlay]")
{
    // The history writes "2 1  40": the bid and taken against the cell's left edge, each in its
    // own tone, and the score at the right, so every row's figures line up.
    SheetTable table;
    table.setColumns({ { QStringLiteral("Round"), Qt::AlignLeft }, { QStringLiteral("Ana") } });

    SheetTable::Cell marked{ QStringLiteral("40") };
    marked.marks = { { QStringLiteral("2"), SheetTable::Tone::Good },
                     { QStringLiteral("2"), SheetTable::Tone::Good } };

    table.addRow({ { QStringLiteral("1") }, marked });
    table.addRow({ { QStringLiteral("2") }, { QStringLiteral("40") } });

    QLabel* withMarks = driving::requireCell(table, 0, 1);

    // The text is the score alone, and the marks are apart from it.
    REQUIRE(withMarks->text() == QStringLiteral("40"));
    REQUIRE(table.marks(0, 1).size() == 2);
    REQUIRE(table.marks(1, 1).empty());
    REQUIRE(table.words(0, 1) == QStringLiteral("2 2 40"));
    REQUIRE(withMarks->textFormat() == Qt::PlainText);

    // The marks take room of their own.
    QLabel* plain = driving::requireCell(table, 1, 1);
    REQUIRE(withMarks->sizeHint().width() > plain->sizeHint().width());

    table.resize(300, table.sizeHint().height());
    table.show();
    QCoreApplication::processEvents();

    // Painted: the marks' green at the left, then the score's cream right of it.
    const QImage image = ownPixels(*withMarks);
    const Theme::TablePalette palette = Theme::dark().table;

    int lastGood = -1;
    int firstCream = image.width();

    for(int y = 0; y < image.height(); y++)
    {
        for(int x = 0; x < image.width(); x++)
        {
            // A glyph's strokes are thin at these sizes: the mostly opaque pixels,
            // by their colour alone.
            QColor pixel = image.pixelColor(x, y);

            if(pixel.alpha() < 200)
                continue;

            pixel.setAlpha(255);

            if(near(pixel, palette.good, 6))
                lastGood = std::max(lastGood, x);
            else if(near(pixel, palette.cream, 6))
                firstCream = std::min(firstCream, x);
        }
    }

    REQUIRE(lastGood >= 0);
    REQUIRE(firstCream < image.width());
    REQUIRE(lastGood < firstCream);

    // And the score keeps to the cell's right edge, as a score without marks does.
    REQUIRE(image.width() - firstCream < image.width() / 2);
}

TEST_CASE("A note row runs across the whole table", "[overlay]")
{
    // The mock-up's empty history: a line spanning every column.
    SheetTable table;
    table.setColumns({ { QStringLiteral("Round"), Qt::AlignLeft },
                       { QStringLiteral("Cards") },
                       { QStringLiteral("Ana") },
                       { QStringLiteral("Bogdan") } });
    table.addNote(QStringLiteral("No rounds finished yet."));
    table.addRow({ { QStringLiteral("Total"), SheetTable::Tone::Plain, true } });

    table.resize(500, table.sizeHint().height());
    table.show();
    QCoreApplication::processEvents();

    REQUIRE(table.rowCount() == 2);

    QLabel* notice = driving::requireCell(table, 0, 0);
    REQUIRE(notice->text() == QStringLiteral("No rounds finished yet."));
    REQUIRE(table.cell(0, 1) == nullptr);
    REQUIRE(notice->width() == table.width());
    REQUIRE(notice->palette().color(QPalette::WindowText) == Theme::dark().table.muted);

    // And sizes no column by itself: the first is no wider than its heading and
    // the Total under it need.
    QLabel* total = driving::requireCell(table, 1, 0);
    REQUIRE(total->width() < notice->sizeHint().width());
}

TEST_CASE("Names give way in their headings for the table to fit its width", "[overlay]")
{
    // A six-seat history of names as long as the New Game dialog takes: the sheet never scrolls
    // across, so the names shorten, and keep their whole selves for the tooltip.
    const QString longest = QStringLiteral("Bartholomew Fairbank");
    REQUIRE(longest.size() == newgame::MaximumNameLength);

    std::vector<SheetTable::Column> columns = { { QStringLiteral("Round"), Qt::AlignLeft },
                                                { QStringLiteral("Cards") } };

    for(int i = 0; i < 5; i++)
        columns.push_back({ longest, Qt::AlignRight, true });

    columns.push_back({ QStringLiteral("Ana"), Qt::AlignRight, true });

    SheetTable table;
    table.setColumns(columns);
    table.addRow({ { QStringLiteral("30") },
                   { QStringLiteral("1") },
                   { QStringLiteral("\u221218"), SheetTable::Tone::Bad, false,
                     QStringLiteral("0/8") } });

    REQUIRE(table.sizeHint().width() > sheet::contentWidth);

    table.fitHeadingsTo(sheet::contentWidth);

    REQUIRE(table.sizeHint().width() <= sheet::contentWidth);

    // A block, because clearRows() below deletes the labels.
    {
        QLabel* shortened = driving::requireHeading(table, 2);
        REQUIRE(shortened->text() != longest);
        REQUIRE(shortened->text().endsWith(QChar(0x2026)));
        REQUIRE(shortened->toolTip() == longest);

        // A short name needs no shortening, and no tooltip to say what it was.
        QLabel* ana = driving::requireHeading(table, 7);
        REQUIRE(ana->text() == QStringLiteral("Ana"));
        REQUIRE(ana->toolTip().isEmpty());

        // The columns that may not give way do not.
        QLabel* round = driving::requireHeading(table, 0);
        REQUIRE(round->text() == QStringLiteral("Round"));
    }

    // Filled again, the headings come back whole.
    table.clearRows();

    QLabel* restored = driving::requireHeading(table, 2);
    REQUIRE(restored->text() == longest);
}

TEST_CASE("A column wider than its share keeps its cells and the other names give way more",
          "[overlay]")
{
    // Six long names over one column whose cell is far wider than an even share. That column keeps
    // its cell's width and the other five share what is left, so the table still fits; an even
    // share for each of them would push it past its width.
    const QString longest = QStringLiteral("Bartholomew Fairbank");

    std::vector<SheetTable::Column> columns = { { QStringLiteral("Round"), Qt::AlignLeft },
                                                { QStringLiteral("Cards") } };

    for(int i = 0; i < 6; i++)
        columns.push_back({ longest, Qt::AlignRight, true });

    SheetTable table;
    table.setColumns(columns);
    table.addRow({ { QStringLiteral("1") },
                   { QStringLiteral("1") },
                   { QStringLiteral("+5"), SheetTable::Tone::Good, false,
                     QStringLiteral("0/0 0/0 0/0 0/0 0/0 0/0") } });

    QLabel* wideCell = driving::requireCell(table, 0, 2);
    const int wide = wideCell->sizeHint().width();
    REQUIRE(wide > sheet::contentWidth / 8);

    table.fitHeadingsTo(sheet::contentWidth);

    REQUIRE(table.sizeHint().width() <= sheet::contentWidth);

    // The wide column's heading gives way only as far as its cell, the others
    // further.
    QLabel* wideHeading = driving::requireHeading(table, 2);
    QLabel* otherHeading = driving::requireHeading(table, 3);

    REQUIRE(wideHeading->sizeHint().width() <= wide);
    REQUIRE(otherHeading->sizeHint().width() < wide);
    REQUIRE(otherHeading->toolTip() == longest);
}

TEST_CASE("A press on an overlay goes no further", "[overlay]")
{
    QWidget page;
    page.resize(400, 300);

    TestSheet sheet(&page);
    sheet.setGeometry(page.rect());

    QMouseEvent press(QEvent::MouseButtonPress, QPointF(5.0, 5.0), QPointF(5.0, 5.0),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    press.ignore();

    QCoreApplication::sendEvent(&sheet, &press);

    REQUIRE(press.isAccepted());
}

TEST_CASE("An overlay covers its parent at every size", "[overlay]")
{
    // The parent is the window's page stack, which resizes with the window and when the log dock
    // comes and goes. A sheet sized only on the window's resizes would keep its old size: too tall
    // and off-centre, or short of the bottom, which uncovers a hand that can still be clicked.
    QWidget window;
    window.resize(800, 600);
    window.show();

    // A child rather than the window itself, so its resizes arrive at once.
    QWidget* page = new QWidget(&window);
    page->setGeometry(0, 0, 400, 300);
    page->show();

    TestSheet sheet(page);
    sheet.show();
    REQUIRE(sheet.geometry() == page->rect());

    page->resize(640, 480);
    REQUIRE(sheet.geometry() == page->rect());

    page->resize(500, 260);
    REQUIRE(sheet.geometry() == page->rect());

    // And while hidden, so that it opens at the page's size.
    sheet.hide();
    page->resize(720, 540);
    sheet.show();
    REQUIRE(sheet.geometry() == page->rect());
}

TEST_CASE("Tab inside an overlay wraps round and skips what it cannot stop on", "[overlay]")
{
    // Tab must not leave a sheet for what is under its dim. The window hands Tab to
    // focusNextInside() for the sheet on top.
    QWidget window;
    window.resize(400, 300);

    // Something outside the sheet, where the keyboard starts.
    QPushButton* outside = new QPushButton(QStringLiteral("Outside"), &window);

    TestSheet sheet(&window);
    QPushButton* second = new QPushButton(QStringLiteral("Second"), sheet.plaque());
    QPushButton* off = new QPushButton(QStringLiteral("Disabled"), sheet.plaque());
    QPushButton* gone = new QPushButton(QStringLiteral("Hidden"), sheet.plaque());
    QPushButton* third = new QPushButton(QStringLiteral("Third"), sheet.plaque());

    for(QPushButton* button : { second, off, gone, third })
        sheet.plaque()->layout()->addWidget(button);

    off->setEnabled(false);

    window.show();
    gone->hide();

    outside->setFocus();
    REQUIRE(window.focusWidget() == outside);

    // From outside, forward lands on the first stop.
    REQUIRE(sheet.focusNextInside(true));
    REQUIRE(window.focusWidget() == sheet.button);

    REQUIRE(sheet.focusNextInside(true));
    REQUIRE(window.focusWidget() == second);

    // The disabled and the hidden button are passed over.
    REQUIRE(sheet.focusNextInside(true));
    REQUIRE(window.focusWidget() == third);

    // And round again, both ways.
    REQUIRE(sheet.focusNextInside(true));
    REQUIRE(window.focusWidget() == sheet.button);

    REQUIRE(sheet.focusNextInside(false));
    REQUIRE(window.focusWidget() == third);

    // From outside, backward lands on the last.
    outside->setFocus();
    REQUIRE(sheet.focusNextInside(false));
    REQUIRE(window.focusWidget() == third);
}

// The mock-up's .sheet .actions button has `cursor: pointer`, and a greyed one shows the plain
// arrow, which is Qt's: a disabled widget shows its parent's cursor, so the button sets its
// pointing hand once. Read off the window, under a mouse resting on the button.
TEST_CASE("A sheet button points only while it can be pressed", "[overlay]")
{
    QWidget page;
    page.resize(320, 120);

    SheetButton& button = *new SheetButton(QStringLiteral("Continue"), SheetButton::Kind::Primary,
                                           &page);
    button.resize(button.sizeHint());

    page.show();
    QCoreApplication::processEvents();

    const CursorReturn resting = restOn(button);
    REQUIRE(shownOver(button) == Qt::PointingHandCursor);

    button.setEnabled(false);
    REQUIRE(shownOver(button) == Qt::ArrowCursor);

    button.setEnabled(true);
    REQUIRE(shownOver(button) == Qt::PointingHandCursor);
}
