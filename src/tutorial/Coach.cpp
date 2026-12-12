#include "Coach.h"

#include "table/ScoreboardItem.h"
#include "tutorial/Lesson.h"

#include <QCoreApplication>
#include <QtGlobal>

#include <algorithm>
#include <utility>

using romanian_whist::Card;

namespace tutorial
{
namespace
{

Trigger after()
{
    return Trigger{ Trigger::Kind::After };
}

Trigger game(StepKind step, int seat, unsigned int trick)
{
    return Trigger{ Trigger::Kind::Game, step, seat, trick };
}

Trigger betPrompt()
{
    return Trigger{ Trigger::Kind::BetPrompt };
}

Trigger cardPrompt(unsigned int trick)
{
    return Trigger{ Trigger::Kind::CardPrompt, StepKind::GameStarted, -1, trick };
}

Trigger lastTrickOpen()
{
    return Trigger{ Trigger::Kind::LastTrickSheet };
}

Spot plain(Part part, int seat = -1, bool ring = false)
{
    Spot spot;
    spot.part = part;
    spot.seat = seat;
    spot.ring = ring;

    return spot;
}

Spot hand()
{
    return plain(Part::Hand);
}

// Your card in `trick`, ringed: the card is the lesson's, and its slot is found when the step is
// shown.
Spot handCard(unsigned int trick)
{
    Spot spot = plain(Part::HandCard, static_cast<int>(kHumanSeat), true);
    spot.trick = trick;

    return spot;
}

Spot bidStrip()
{
    return plain(Part::BidStrip);
}

Spot bidButton()
{
    return plain(Part::BidButton, -1, true);
}

Spot trump()
{
    return plain(Part::Trump);
}

Spot player(int seat)
{
    return plain(Part::PlayerCard, seat);
}

Spot open(int seat)
{
    return plain(Part::OpenCards, seat);
}

// The card `seat` plays in `trick`, among its open cards.
Spot openCard(int seat, unsigned int trick, bool ring = true)
{
    Spot spot = plain(Part::OpenCard, seat, ring);
    spot.trick = trick;

    return spot;
}

Spot table(int seat)
{
    return plain(Part::TableCard, seat);
}

Spot tableCards()
{
    return plain(Part::TableCards);
}

Spot leadMark()
{
    return plain(Part::LeadMark);
}

Spot roundPanel()
{
    return plain(Part::RoundPanel);
}

// The words that say how many cards are dealt, ringed: the one thing the step is about.
Spot cardsDealt()
{
    return plain(Part::CardsDealt, -1, true);
}

Spot scoreboard()
{
    return plain(Part::Scoreboard);
}

// The run column of the score table, ringed: the one thing the step is about.
Spot runColumn()
{
    return plain(Part::RunColumn, -1, true);
}

Spot trickPanel()
{
    return plain(Part::TrickPanel);
}

Spot lastTrickButton()
{
    return plain(Part::LastTrickButton);
}

Spot lastTrickSheet()
{
    return plain(Part::LastTrickSheet);
}

Spot lastTrickClose()
{
    return plain(Part::LastTrickClose, -1, true);
}

Spot roundResults()
{
    return plain(Part::RoundResults);
}

Spot roundRow(int seat)
{
    return plain(Part::RoundRow, seat);
}

Spot continueButton()
{
    return plain(Part::RoundContinue);
}

Spot standings()
{
    return plain(Part::Standings);
}

Spot finalHistory()
{
    return plain(Part::FinalHistory);
}

Spot finalNewGame()
{
    return plain(Part::FinalNewGame);
}

Spot finalMainMenu()
{
    return plain(Part::FinalMainMenu);
}

Spot menuBar()
{
    return plain(Part::MenuBar);
}

// A step that ends with Next and names no ring rings everything it lights; one that names a
// ring, and a step that asks for a click, rings only that.
std::vector<StepDef> ringedSteps(std::vector<StepDef> steps)
{
    for(StepDef& step : steps)
    {
        const bool named = std::ranges::any_of(step.lit, &Spot::ring);

        if(step.ending != Ending::Next || named)
            continue;

        for(Spot& spot : step.lit)
            spot.ring = true;
    }

    return steps;
}

} // namespace

// The words are the storyboard's, a bubble each. `%1` and the rest stand for the names of the
// seats and the scoreboard's column headings, in the order each step lists them.
const std::vector<StepDef>& definitions()
{
    static const std::vector<StepDef> steps = ringedSteps({
        // 1
        { game(StepKind::GameStarted, -1, 0),
          Ending::Next,
          {},
          QT_TRANSLATE_NOOP("tutorial", "Welcome!"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "In this tutorial you will learn, step by step, how to play Romanian Whist. "
              "The tutorial tells you what to click and goes at your pace. You can end it "
              "whenever you like with Leave tutorial."),
          {} },
        // 2
        { after(),
          Ending::Next,
          { player(0), player(1), player(2), player(3) },
          QT_TRANSLATE_NOOP("tutorial", "The players"),
          QT_TRANSLATE_NOOP(
              "tutorial", "Romanian Whist is played by 2 to 6 players. In this tutorial there are "
                          "four: %1 at the top, %2 on the right, %3 on the left, and you at the "
                          "bottom. Play goes round the table clockwise: %1, %2, you, %3."),
          { Word::Seat0, Word::Seat1, Word::Seat3 } },
        // 3
        { after(),
          Ending::Next,
          { roundPanel() },
          QT_TRANSLATE_NOOP("tutorial", "The rounds"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "A game has several rounds, and the number of cards each player gets is not "
              "the same in every round. With four players there are four rounds of 1 card, "
              "then one round each of 2, 3, 4, 5, 6 and 7 cards, four rounds of 8 cards, "
              "back down from 7 to 2, and four rounds of 1 again. As a rule, two special "
              "rounds follow: Forehead and Hidden. This panel shows where you are. This "
              "tutorial plays a single (demonstration) round, of 3 cards."),
          {} },
        // 4
        { after(),
          Ending::Next,
          {},
          QT_TRANSLATE_NOOP("tutorial", "Forehead and Hidden"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "When a Forehead or a Hidden round is played, each player gets one card. "
              "The difference from an ordinary round is in what each player sees.\n\n"
              "Forehead\n"
              "Normally, in a round of one card, you see your own card and not the other "
              "players'. In a Forehead round it is exactly the other way round: you see "
              "every other player's card, but not your own.\n\n"
              "Hidden\n"
              "In a Hidden round nobody sees any card. In effect, you play that round "
              "completely at random.\n\n"
              "The game tells you when a Forehead or a Hidden round is played."),
          {} },
        // 5
        { after(),
          Ending::Next,
          { roundPanel(), cardsDealt() },
          QT_TRANSLATE_NOOP("tutorial", "The deal"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "Each player is dealt, at random, a number of cards that depends on the "
              "round. This tutorial plays a round of 3, so each player will get 3 cards."),
          {} },
        // 6
        { game(StepKind::RoundStarted, -1, 0),
          Ending::Next,
          { open(0), open(1), open(3) },
          QT_TRANSLATE_NOOP("tutorial", "Open cards, only here"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "In a real game you see only your own cards. But in this tutorial the other "
              "players' cards are shown face up beside their names, so that you can "
              "follow what each of them does, and why."),
          {} },
        // 7
        { after(),
          Ending::Next,
          { hand() },
          QT_TRANSLATE_NOOP("tutorial", "Your cards"),
          QT_TRANSLATE_NOOP("tutorial",
                            "These are yours: the Queen, the Jack and the 10 of clubs."),
          {} },
        // 8
        { after(),
          Ending::Next,
          { trump() },
          QT_TRANSLATE_NOOP("tutorial", "The trump"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "After the cards are dealt, the top card of the pack is turned face up: in "
              "this tutorial it is the 10 of hearts. The card's suit becomes the trump "
              "for this round. So hearts are trump. A trump beats any card of another "
              "suit. The rounds of 8 have no trump, because the whole pack is dealt."),
          {} },
        // 9
        { after(),
          Ending::Next,
          { trickPanel() },
          QT_TRANSLATE_NOOP("tutorial", "The bids"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "Once the cards are dealt and the trump is set, each player says, in turn, "
              "how many tricks they expect to win. That is their bid. Our round of 3 has "
              "three tricks, so a bid is 0, 1, 2 or 3. The aim is to win exactly as many "
              "tricks as you bid. %1 bids first."),
          { Word::Seat0 } },
        // 10
        { game(StepKind::BetPlaced, 0, 0),
          Ending::Next,
          { player(0), open(0) },
          QT_TRANSLATE_NOOP("tutorial", "%1 bids 2"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "%1 holds two Aces and he plays first, so he feels confident: he bids 2. "
              "His bid shows under his name as 0/2: so far he has won 0 of the 2 tricks "
              "he bid."),
          { Word::Seat0 } },
        // 11
        { game(StepKind::BetPlaced, 1, 0),
          Ending::Next,
          { player(1), open(1) },
          QT_TRANSLATE_NOOP("tutorial", "%1 bids 0"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "%1 holds a King, but %2's bid of 2 has frightened her. So she bids 0 and "
              "hopes to win no trick at all."),
          { Word::Seat1, Word::Seat0 } },
        // 12
        { betPrompt(),
          Ending::Bid,
          { bidStrip(), hand(), trump(), bidButton() },
          QT_TRANSLATE_NOOP("tutorial", "Your bid"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "Now it is your turn. Your hand is a difficult one: three clubs, and hearts "
              "are trump. But you feel lucky, so you bid 0.\n\nClick the 0, or press the 0 "
              "key."),
          {} },
        // 13
        { game(StepKind::BetRequested, 3, 0),
          Ending::Next,
          { player(3), open(3), roundPanel() },
          QT_TRANSLATE_NOOP("tutorial", "The bids' total and the last bidder"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "The rules say that the bids may not add up to the number of tricks in the "
              "round. Because of this, the last bidder of a round usually has a "
              "restriction: they may not be allowed to bid what they want. Here %3 bids "
              "last. %1 bid 2. %2 bid 0, and you bid 0. So the bids add up to 2 + 0 + 0 = "
              "2. The round has 3 tricks, so %3 may not bid 1. One consequence of this "
              "rule is that in every round at least one player misses their bid (they are "
              "said to have got burnt)."),
          { Word::Seat0, Word::Seat1, Word::Seat3 } },
        // 14
        { game(StepKind::BetPlaced, 3, 0),
          Ending::Next,
          { player(3), open(3) },
          QT_TRANSLATE_NOOP("tutorial", "%1 bids 2"),
          QT_TRANSLATE_NOOP(
              "tutorial", "%1 holds the Jack of hearts (a high trump!) and wanted to bid 1. But he "
                          "may not say 1. So he takes a risk and bids 2. When you are the last to "
                          "bid, the bid you may not make will be struck out."),
          { Word::Seat3 } },
        // 15
        { game(StepKind::TrickStarted, 0, 1),
          Ending::Next,
          { trickPanel() },
          QT_TRANSLATE_NOOP("tutorial", "The tricks"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "Now the play. The round has three tricks. In each trick every player plays "
              "one card, in turn. The player who bid first (that is %1) leads the first "
              "trick, with any card they like. This panel follows the trick: who led, "
              "which suit, and who is winning."),
          { Word::Seat0 } },
        // 16
        { game(StepKind::CardPlayed, 0, 1),
          Ending::Next,
          { table(0) },
          QT_TRANSLATE_NOOP("tutorial", "The first trick"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "%1 leads the Ace of clubs. The first card sets the suit of the trick (here, "
              "clubs)."),
          { Word::Seat0 } },
        // 17
        { after(),
          Ending::Next,
          { leadMark() },
          QT_TRANSLATE_NOOP("tutorial", "The gold rhombus"),
          QT_TRANSLATE_NOOP("tutorial",
                            "The small gold rhombus on the table marks the player who led."),
          {} },
        // 18
        { game(StepKind::CardRequested, 1, 1),
          Ending::Next,
          { open(1), openCard(1, 1), table(0) },
          QT_TRANSLATE_NOOP("tutorial", "Rule 1: follow suit"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "If you hold a card of the suit that was led, you must play a card of that "
              "suit. %1 holds one club, the King, so she must play it."),
          { Word::Seat1 } },
        // 19
        { cardPrompt(1),
          Ending::Card,
          { hand(), handCard(1), tableCards() },
          QT_TRANSLATE_NOOP("tutorial", "Your turn"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "All three of your cards are clubs, so you may play any of them.\n\nPlay the "
              "Queen: click it, or press 1.\n\nThe keys 1 to 8 play your cards, counted from "
              "the left. In a real game, a card you may not play is dimmed, and the panel "
              "on the left says why."),
          {} },
        // 20
        { game(StepKind::CardRequested, 3, 1),
          Ending::Next,
          { player(3), openCard(3, 1, false), openCard(3, 2, false), table(0) },
          QT_TRANSLATE_NOOP("tutorial", "Suit before trump"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "The rules say that when you hold both the suit that was led and a trump, "
              "you must play the suit that was led. You have no choice.\n\n"
              "%1 holds a club and a trump. He must play the 9 of clubs."),
          { Word::Seat3 } },
        // 21
        { game(StepKind::TrickWon, 0, 1),
          Ending::Next,
          { tableCards(), player(0) },
          QT_TRANSLATE_NOOP("tutorial", "%1 wins the trick"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "All four cards are clubs and nobody played a trump, so the highest club "
              "wins: %1's Ace. The cards rank Ace, King, Queen, Jack, 10, 9, 8, 7. %1 now "
              "shows 1/2: one trick won of the two he bid."),
          { Word::Seat0 } },
        // 22
        { after(),
          Ending::Next,
          { scoreboard() },
          QT_TRANSLATE_NOOP("tutorial", "The score table"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "This table shows every player's bid (%1), tricks won (%2), points (%3) and "
              "run (%4). The small tab on its edge folds it away and opens it again."),
          { Word::BidHeading, Word::TakenHeading, Word::PointsHeading, Word::RunHeading } },
        // 23
        { game(StepKind::TrickStarted, 0, 2),
          Ending::LastTrick,
          { lastTrickButton() },
          QT_TRANSLATE_NOOP("tutorial", "Last trick"),
          QT_TRANSLATE_NOOP(
              "tutorial", "The cards of a finished trick are cleared away. If you missed what was "
                          "played, Last trick shows it again.\n\nClick it."),
          {} },
        // 24
        { lastTrickOpen(),
          Ending::Close,
          { lastTrickSheet(), lastTrickClose() },
          QT_TRANSLATE_NOOP("tutorial", "The last trick, again"),
          QT_TRANSLATE_NOOP("tutorial",
                            "Here you see who played each card and who won the trick.\n\n"
                            "Click Close to go on."),
          {} },
        // 25
        { game(StepKind::CardPlayed, 0, 2),
          Ending::Next,
          { table(0) },
          QT_TRANSLATE_NOOP("tutorial", "The winner leads"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "The player who wins a trick leads the next one. %1 leads again, this time "
              "with the Ace of spades. So the suit is now spades."),
          { Word::Seat0 } },
        // 26
        { game(StepKind::CardRequested, 1, 2),
          Ending::Next,
          { open(1), openCard(1, 2) },
          QT_TRANSLATE_NOOP("tutorial", "%1 follows suit"),
          QT_TRANSLATE_NOOP("tutorial", "%1 holds one spade, the 9. She must play it."),
          { Word::Seat1 } },
        // 27
        { cardPrompt(2),
          Ending::Card,
          { hand(), handCard(2), trump(), tableCards() },
          QT_TRANSLATE_NOOP("tutorial", "Rules 2 and 3"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "You have no spade. Rule 2: with no card of the suit that was led, you must "
              "play a trump. With no trump either (that is, no heart), rule 3 applies: "
              "you may play any card you like.\n\n"
              "Play the Jack of clubs: click it, or press 1."),
          {} },
        // 28
        { game(StepKind::CardRequested, 3, 2),
          Ending::Next,
          { open(3), openCard(3, 2) },
          QT_TRANSLATE_NOOP("tutorial", "%1 must play his trump"),
          QT_TRANSLATE_NOOP(
              "tutorial", "%1 has no spade either, but he does hold a trump. Rule 2 leaves him no "
                          "choice: he must play the Jack of hearts."),
          { Word::Seat3 } },
        // 29
        { game(StepKind::TrickWon, 3, 2),
          Ending::Next,
          { tableCards(), player(3) },
          QT_TRANSLATE_NOOP("tutorial", "%1 wins with a trump"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "A trump beats every card of another suit, even an Ace. %1 played the only "
              "trump, so the trick is his. When several trumps are played, the highest "
              "one wins."),
          { Word::Seat3 } },
        // 30
        { game(StepKind::TrickStarted, 3, 3),
          Ending::Next,
          { open(0), open(1), open(3), hand() },
          QT_TRANSLATE_NOOP("tutorial", "The last trick of the round"),
          QT_TRANSLATE_NOOP("tutorial",
                            "%1 won, so %1 leads. Everyone has a single card left, so nobody has a "
                            "choice."),
          { Word::Seat3 } },
        // 31
        { game(StepKind::CardPlayed, 3, 3),
          Ending::Next,
          { table(3) },
          QT_TRANSLATE_NOOP("tutorial", "%1 leads the 8 of diamonds"),
          QT_TRANSLATE_NOOP("tutorial", "The suit of this trick is diamonds. %2 is next."),
          { Word::Seat3, Word::Seat0 } },
        // 32
        { game(StepKind::CardPlayed, 0, 3),
          Ending::Next,
          { tableCards(), player(0) },
          QT_TRANSLATE_NOOP("tutorial", "%1 plays the 7 of diamonds"),
          QT_TRANSLATE_NOOP("tutorial",
                            "It is a diamond, so he follows suit, but it is lower than %2's 8. %1 "
                            "needed two tricks and has only one: he will miss his bid."),
          { Word::Seat0, Word::Seat3 } },
        // 33
        { game(StepKind::CardPlayed, 1, 3),
          Ending::Next,
          { tableCards(), player(1) },
          QT_TRANSLATE_NOOP("tutorial", "%1 plays the 9 of diamonds"),
          QT_TRANSLATE_NOOP(
              "tutorial", "Her 9 is the highest diamond so far. She bid 0, so this is a trick she "
                          "does not want."),
          { Word::Seat1 } },
        // 34
        { cardPrompt(3),
          Ending::Card,
          { hand(), handCard(3), tableCards() },
          QT_TRANSLATE_NOOP("tutorial", "Your last card"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "Diamonds were led. You have no diamond and no trump, so you may play any "
              "card. Here it makes no difference, because you have only one card left. "
              "But it is good to know for later.\n\n"
              "Play the 10 of clubs."),
          {} },
        // 35
        { game(StepKind::TrickWon, 1, 3),
          Ending::Next,
          { tableCards(), player(1) },
          QT_TRANSLATE_NOOP("tutorial", "%1 wins with the 9 of diamonds"),
          QT_TRANSLATE_NOOP("tutorial",
                            "Your 10 is higher than %1's 9, but it does not win: it is a club, and "
                            "diamonds were led. Only a card of the led suit, or a trump, can win a "
                            "trick. The 9 is the highest diamond on the table."),
          { Word::Seat1 } },
        // 36
        { game(StepKind::RoundScored, -1, 0),
          Ending::Next,
          { roundResults() },
          QT_TRANSLATE_NOOP("tutorial", "The round's results"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "The round is over. Each player's tricks are now compared with their bid."),
          {} },
        // 37
        { after(),
          Ending::Next,
          { roundRow(2) },
          QT_TRANSLATE_NOOP("tutorial", "An exact bid"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "You bid 0 and won 0 tricks: you made exactly what you said. An exact bid "
              "scores 5 points, plus the bid: 5 + 0 = 5."),
          {} },
        // 38
        { after(),
          Ending::Next,
          { roundRow(0), roundRow(3) },
          QT_TRANSLATE_NOOP("tutorial", "A missed bid"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "%1 and %2 each bid 2 and won 1. A missed bid loses the difference between "
              "the bid and the tricks won: each loses 1 point."),
          { Word::Seat0, Word::Seat3 } },
        // 39
        { after(),
          Ending::Next,
          { roundRow(1) },
          QT_TRANSLATE_NOOP("tutorial", "Too many is a miss too"),
          QT_TRANSLATE_NOOP(
              "tutorial", "%1 bid 0 but won a trick. Winning more than you bid is a miss just like "
                          "winning fewer: she loses 1 point as well."),
          { Word::Seat1 } },
        // 40
        { after(),
          Ending::Continue,
          { continueButton() },
          QT_TRANSLATE_NOOP("tutorial", "Continue"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "In a game, the results stay up until you click Continue.\n\nClick it now."),
          {} },
        // 41
        { after(),
          Ending::Next,
          { scoreboard(), runColumn() },
          QT_TRANSLATE_NOOP("tutorial", "Runs"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "The points add up from round to round. Five exact bids in a row earn 10 "
              "points (this is called a bonus), and five misses in a row cost 10 (this is "
              "called a penalty); the 1-card rounds do not count for this. Each new round "
              "is started by the next player round the table."),
          {} },
        // 42
        { game(StepKind::GameOver, -1, 0),
          Ending::Next,
          { standings() },
          QT_TRANSLATE_NOOP("tutorial", "The winner"),
          QT_TRANSLATE_NOOP(
              "tutorial", "When every round has been played, the player with the most points wins. "
                          "With 5 points against −1, that is you. Lady Luck was on your side."),
          {} },
        // 43
        { after(),
          Ending::Next,
          { finalHistory() },
          QT_TRANSLATE_NOOP("tutorial", "Round history"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "Round history lists every round of the game: each player's bid, tricks and "
              "score. It opens from here, and during a game from the button at the top "
              "left of the table."),
          {} },
        // 44
        { after(),
          Ending::Next,
          { menuBar() },
          QT_TRANSLATE_NOOP("tutorial", "The menus"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "Under Game you can pause (or press Esc), open Settings, where you choose "
              "how fast the others play, and open the Rules, where everything you have "
              "learned here is written in full."),
          {} },
        // 45
        { after(),
          Ending::Finish,
          { finalNewGame(), finalMainMenu() },
          QT_TRANSLATE_NOOP("tutorial", "You are ready"),
          QT_TRANSLATE_NOOP(
              "tutorial",
              "That is the whole game.\n\nNew Game sets up a real one; Main menu takes you "
              "back."),
          {} },
    });

    return steps;
}

namespace
{

QString wordText(Word word, const std::vector<QString>& names)
{
    switch(word)
    {
    case Word::Seat0:         return names.at(0);
    case Word::Seat1:         return names.at(1);
    case Word::Seat3:         return names.at(3);
    case Word::BidHeading:    return scoreboard::headingBid();
    case Word::TakenHeading:  return scoreboard::headingTaken();
    case Word::PointsHeading: return scoreboard::headingPoints();
    case Word::RunHeading:    return scoreboard::headingRun();
    }

    return {};
}

} // namespace

Coach::Coach(std::vector<QString> seatNames, QObject* parent)
    : QObject(parent), names(std::move(seatNames))
{
    names.resize(kSeatCount);
}

QString Coach::nextLabel()
{
    return QCoreApplication::translate("tutorial", "Next");
}

QString Coach::leaveLabel()
{
    return QCoreApplication::translate("tutorial", "Leave tutorial");
}

QString Coach::stepLabel(int number, int count)
{
    return QCoreApplication::translate("tutorial", "Step %1 of %2").arg(number).arg(count);
}

QString Coach::fill(const char* source, const std::vector<Word>& words) const
{
    QString text = QCoreApplication::translate("tutorial", source);

    // From the last, so that %1 is never the start of %10.
    for(std::size_t i = words.size(); i > 0; i--)
    {
        text.replace(QLatin1Char('%') + QString::number(i), wordText(words[i - 1], names));
    }

    return text;
}

Spot Coach::resolved(Spot spot) const
{
    switch(spot.part)
    {
    case Part::OpenCard:
    case Part::HandCard:
    {
        spot.card = lesson().playsOf(static_cast<unsigned int>(spot.seat)).at(spot.trick - 1);

        if(spot.part == Part::HandCard && hand)
        {
            const auto found = std::ranges::find(*hand, *spot.card);

            if(found != hand->end())
                spot.index = static_cast<int>(found - hand->begin());
        }

        break;
    }

    case Part::BidButton: spot.index = static_cast<int>(lesson().humanBid()); break;

    default: break;
    }

    return spot;
}

Step Coach::build(std::size_t index) const
{
    const StepDef& def = definitions()[index];

    Step step;
    step.number = static_cast<int>(index) + 1;
    step.count = static_cast<int>(definitions().size());
    step.title = fill(def.title, def.words);
    step.body = fill(def.body, def.words);
    step.ending = def.ending;

    for(const Spot& spot : def.lit)
        step.lit.push_back(resolved(spot));

    // The click is among what is lit, and the one thing a mouse goes through to.
    const auto litSpot = [&](Part part)
    {
        const auto found = std::ranges::find(step.lit, part, &Spot::part);
        return found != step.lit.end() ? *found : resolved(plain(part));
    };

    switch(def.ending)
    {
    case Ending::Next:      break;
    case Ending::Bid:       step.click = { litSpot(Part::BidButton) }; break;
    case Ending::Card:      step.click = { litSpot(Part::HandCard) }; break;
    case Ending::LastTrick: step.click = { litSpot(Part::LastTrickButton) }; break;
    case Ending::Close:     step.click = { litSpot(Part::LastTrickClose) }; break;
    case Ending::Continue:  step.click = { litSpot(Part::RoundContinue) }; break;
    case Ending::Finish:
        step.click = { litSpot(Part::FinalNewGame), litSpot(Part::FinalMainMenu) };
        break;
    }

    return step;
}

bool Coach::triggered(const Trigger& when) const
{
    switch(when.kind)
    {
    case Trigger::Kind::After:          return true;
    case Trigger::Kind::BetPrompt:      return betAsked;
    case Trigger::Kind::CardPrompt:     return hand && handTrick == when.trick;
    case Trigger::Kind::LastTrickSheet: return sheetShown;

    case Trigger::Kind::Game:
        return holding && lastStep.kind == when.step
            && (when.seat < 0 || lastStep.seat == when.seat)
            && (when.trick == 0 || lastStep.trick == when.trick);
    }

    return false;
}

void Coach::release()
{
    if(!holding)
        return;

    holding = false;
    emit releaseRequested();
}

void Coach::fire()
{
    due = true;

    if(!moving)
        present();
}

void Coach::present()
{
    due = false;

    // Each prompt and sheet starts one step and is spent by it.
    betAsked = false;
    sheetShown = false;

    onShow = build(at);
    emit stepShown(*onShow);
}

void Coach::advance()
{
    onShow.reset();
    hand.reset();
    handTrick = 0;
    at++;

    if(at >= definitions().size())
    {
        over = true;
        release();
        emit stepHidden();
        emit lessonFinished();
        return;
    }

    const Trigger::Kind kind = definitions()[at].when.kind;

    // The game goes on from the step it was held at, to the one the next step waits for. The
    // last trick sheet is opened by a click and needs the game to stay where it is.
    if(kind == Trigger::Kind::Game || kind == Trigger::Kind::BetPrompt
       || kind == Trigger::Kind::CardPrompt)
        release();

    if(kind == Trigger::Kind::After)
    {
        present();
        return;
    }

    emit stepHidden();

    if(triggered(definitions()[at].when))
        fire();
}

void Coach::gameStep(GameStep step)
{
    lastStep = step;
    holding = true;

    if(!over && !onShow && !due && at < definitions().size()
       && definitions()[at].when.kind == Trigger::Kind::Game && triggered(definitions()[at].when))
    {
        fire();
        return;
    }

    release();
}

void Coach::betPrompted()
{
    betAsked = true;

    if(!over && !onShow && !due && triggered(definitions()[at].when))
        fire();
}

void Coach::cardPrompted(const PlayPrompt& prompt)
{
    std::vector<Card> cards;

    for(const HandEntry& entry : prompt.entries)
        cards.push_back(entry.card);

    hand = cards;
    handTrick = lastStep.kind == StepKind::CardRequested ? lastStep.trick : 0;

    if(!over && !onShow && !due && at < definitions().size() && triggered(definitions()[at].when))
        fire();
}

void Coach::lastTrickShown()
{
    sheetShown = true;

    if(!over && !onShow && !due && at < definitions().size() && triggered(definitions()[at].when))
        fire();
}

void Coach::motion(bool isMoving)
{
    moving = isMoving;

    if(!moving && due)
        present();
}

void Coach::next()
{
    if(onShow && onShow->ending == Ending::Next)
        advance();
}

void Coach::leave()
{
    if(over)
        return;

    over = true;
    onShow.reset();
    due = false;
    emit leaveRequested();
}

bool Coach::takeBid(unsigned int bet)
{
    if(!onShow || onShow->ending != Ending::Bid || onShow->click.empty()
       || std::cmp_not_equal(onShow->click.front().index, bet))
        return false;

    advance();
    return true;
}

bool Coach::takeCard(Card card)
{
    if(!onShow || onShow->ending != Ending::Card || onShow->click.empty()
       || onShow->click.front().card != card)
        return false;

    advance();
    return true;
}

bool Coach::take(Ending click)
{
    if(!onShow || click == Ending::Next || click == Ending::Bid || click == Ending::Card
       || onShow->ending != click)
        return false;

    advance();
    return true;
}

} // namespace tutorial
