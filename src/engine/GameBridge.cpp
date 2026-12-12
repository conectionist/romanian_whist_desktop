#include "GameBridge.h"

#include "core/Snapshot.h"

#include <utility>

using romanian_whist::Card;
using romanian_whist::GameEngine;
using romanian_whist::Seat;

GameBridge::GameBridge(std::optional<Seat> _humanSeat, Pacing _pacing)
    : humanSeat(_humanSeat), pacing(_pacing)
{
}

void GameBridge::setProfiles(std::vector<PlayerProfile> seatProfiles)
{
    profiles = std::move(seatProfiles);
}

void GameBridge::publish(const GameEngine& engine)
{
    GameSnapshot snapshot;

    // Before the refresh, which needs the viewer to fill any hand. -1 in a
    // spectator game.
    snapshot.humanSeat = humanSeat ? static_cast<int>(humanSeat->index) : -1;
    snapshot.openHands = openHands;

    // Asked of the engine, so no copy here can drift from it: getActiveSeat() is engaged
    // from just before a provider is asked through onBetPlaced() or onCardPlayed(), so
    // those frames still mark who moved. Empty between turns; safe in onGameStarted().
    const std::optional<Seat> active = engine.getActiveSeat();
    snapshot.activeSeat = active ? static_cast<int>(active->index) : -1;

    refreshFromEngine(snapshot, engine);

    // After the refresh, which builds the seats. Outside it, so refreshFromEngine()
    // stays a pure function of the engine.
    for(std::size_t seat = 0; seat < snapshot.seats.size() && seat < profiles.size(); seat++)
    {
        snapshot.seats[seat].gender = profiles[seat].gender;
        snapshot.seats[seat].avatar = profiles[seat].avatar;
    }

    emit stateChanged(std::make_shared<const GameSnapshot>(std::move(snapshot)));
}

void GameBridge::onGameStarted(const GameEngine& engine)
{
    publish(engine);
    step({ StepKind::GameStarted });
}

void GameBridge::onRoundStarted(const GameEngine& engine)
{
    roundType = engine.getCurrentRoundType();

    // Set before the frame goes, so the window cannot release it first, and waited out here:
    // the next beat is after the first bid, which a bot ahead of you would already have made.
    const bool held = holdsForehead && roundType == romanian_whist::RoundType::Forehead
                   && humanSeat;

    if(held)
    {
        std::scoped_lock lock(pacingMutex);
        foreheadHeld = true;
    }

    publish(engine);

    if(held)
    {
        emit foreheadRoundHeld();

        std::unique_lock lock(pacingMutex);
        pacingCv.wait(lock, [this] { return pacingCancelled || !foreheadHeld; });
    }

    step({ StepKind::RoundStarted });
}

void GameBridge::releaseForeheadRound()
{
    {
        std::scoped_lock lock(pacingMutex);
        foreheadHeld = false;
    }

    pacingCv.notify_all();
}

void GameBridge::onBetRequested(const GameEngine& engine, Seat seat)
{
    // The human's own prompt comes from QtMoveProvider, not from here.
    publish(engine);
    emit turnChanged(seat.index);

    // Before the provider is asked, so a stepped game has not raised the human's prompt yet.
    step({ StepKind::BetRequested, static_cast<int>(seat.index) });

    // No beat here, unlike onCardRequested(): a bid's beat is in onBetPlaced().
}

void GameBridge::onBetPlaced(const GameEngine& engine, Seat seat, unsigned int bet)
{
    publish(engine);
    emit betPlaced(seat.index, bet);
    step({ StepKind::BetPlaced, static_cast<int>(seat.index) });

    if(!isHuman(seat))
        pace(Beat::Bot);
}

void GameBridge::onBettingComplete(const GameEngine& engine)
{
    // A beat on the completed bids before the first card. Without it the last bid
    // is seen only when a bot made it.
    publish(engine);
    step({ StepKind::BettingComplete });
    pace(Beat::Bot);
}

void GameBridge::onTrickStarted(const GameEngine& engine, unsigned int trickNumber, Seat leader)
{
    // Nobody is on turn in this frame: the leader is asked in onCardRequested().
    publish(engine);
    emit trickStarted(trickNumber, leader.index);
    step({ StepKind::TrickStarted, static_cast<int>(leader.index), trickNumber });
}

void GameBridge::onCardRequested(const GameEngine& engine, Seat seat)
{
    publish(engine);
    emit turnChanged(seat.index);
    step({ StepKind::CardRequested, static_cast<int>(seat.index), engine.getCurrentTrickNumber() });

    // A beat before a bot's card, so this frame is seen: without it onCardPlayed()
    // publishes under a millisecond later. Not for the human, whose own thinking is
    // the pause.
    if(!isHuman(seat))
        pace(Beat::Bot);
}

void GameBridge::onCardPlayed(const GameEngine& engine, Seat seat, const Card& card)
{
    publish(engine);
    emit cardPlayed(seat.index, card);
    step({ StepKind::CardPlayed, static_cast<int>(seat.index), engine.getCurrentTrickNumber() });

    // Not paced: the next seat's onCardRequested() holds this card on screen for its
    // beat, and onTrickWon()'s dwell holds a trick's last card.
}

void GameBridge::onTrickWon(const GameEngine& engine, Seat seat, unsigned int trickNumber)
{
    // The finished trick is still the engine's current one in this callback, so the
    // snapshot carries the completed table for the dwell.
    publish(engine);
    emit trickWon(seat.index, trickNumber);
    step({ StepKind::TrickWon, static_cast<int>(seat.index), trickNumber });
    pace(Beat::TrickDwell);
}

RoundResult GameBridge::buildRoundResult(const GameEngine& engine) const
{
    RoundResult result;

    const unsigned int index = engine.getCurrentRoundIndex();

    result.roundNumber = index + 1; // getCurrentRoundIndex() is 0-based
    result.roundCount = engine.getRoundCount();
    result.trickCount = engine.getCurrentRoundTrickCount();
    result.roundType = engine.getCurrentRoundType();

    const std::optional<Card> trump = engine.getCurrentTrumpCard();
    result.hasTrump = trump.has_value();
    if(trump)
        result.trump = *trump;

    // The schedule is laid out at start(), so the next round can be asked for, but
    // only on the game thread. The final round has no next one.
    if(index + 1 < result.roundCount)
        result.nextRoundCountsForStreaks = engine.getRound(index + 1).getTrickCount() != 1;

    const auto& players = engine.getPlayers();
    const unsigned int playerCount = engine.getPlayerCount();

    result.seats.resize(playerCount);

    for(unsigned int i = 0; i < playerCount; i++)
    {
        const romanian_whist::Player& player = players.at(i);
        RoundSeatResult& seat = result.seats[i];
        const Seat at{ i };

        seat.name = player.getName();
        seat.seatIndex = i;
        seat.isHuman = isHuman(at);

        const std::optional<unsigned int> bet = engine.getBet(at);
        seat.hasBet = bet.has_value();
        if(bet)
            seat.bet = *bet;

        seat.tricksWon = engine.getTricksWon(at);

        seat.roundScore = engine.getRoundScore(at);
        seat.totalScore = engine.getTotalScore(at);

        seat.winStreak = player.getConsecutiveWins();
        seat.lossStreak = player.getConsecutiveLosses();
    }

    return result;
}

void GameBridge::onRoundScored(const GameEngine& engine)
{
    // Not onRoundComplete(): this is the last callback at which the engine still
    // names the round just scored.
    publish(engine);

    // Read once for both the result and the hold below: Settings can change it at
    // any moment, and the window learns from the result whether its sheet holds.
    const bool held = waitsAfterEachRound();

    RoundResult result = buildRoundResult(engine);
    result.held = held;

    emit roundScored(result);

    // Held here and not by the window: the emit above is queued, so with a zero
    // dwell the game thread would be past the wait before the window set the hold.
    // The window releases it, on Continue.
    if(held)
        setPaused(true);

    // After the pause is set: a Continue during this hold clears it, and a pause set later
    // would then outlast the Continue.
    step({ StepKind::RoundScored });

    // The dwell is on this frame, which carries the result. When the game is held
    // the hold is the beat, and pace() takes no timed wait.
    pace(Beat::TrickDwell);
}

void GameBridge::onRoundComplete(const GameEngine& engine)
{
    // Not paced: this frame is the next round before it is dealt.
    publish(engine);
    step({ StepKind::RoundComplete });
}

void GameBridge::onGameOver(const GameEngine& engine)
{
    // The final state first: the game-over panel is drawn over it.
    publish(engine);

    // getWinners(), not standings.front(): a drawn game has more than one winner.
    emit gameOver(engine.getStandings(), engine.getWinners());
    step({ StepKind::GameOver });
}

void GameBridge::onGameStopped(const GameEngine&)
{
    // requestStop() was honoured. The round it landed in is left unscored, so there
    // is nothing to publish.
    emit gameStopped();
    step({ StepKind::GameStopped });
}

std::chrono::milliseconds GameBridge::delayOf(Beat beat) const
{
    if(beat == Beat::TrickDwell)
        return pacing.trickDwell;

    // humanSeat is set once, by the constructor, so it needs no lock.
    return humanSeat ? pacing.beat : pacing.spectatorBeat;
}

bool GameBridge::waitsAfterEachRound()
{
    std::scoped_lock lock(pacingMutex);
    return pacing.waitAfterEachRound;
}

void GameBridge::setPacing(Pacing _pacing)
{
    {
        std::scoped_lock lock(pacingMutex);
        pacing = _pacing;
    }

    // Wakes a beat under way, which works its deadline out again.
    pacingCv.notify_all();
}

void GameBridge::step(GameStep reached)
{
    if(!stepped)
        return;

    {
        std::scoped_lock lock(pacingMutex);

        // After a stop nobody is left to release it.
        if(pacingCancelled)
            return;

        // Before the signal, so a handler that releases at once finds the hold.
        stepHeld = true;
    }

    emit stepReached(reached);

    std::unique_lock lock(pacingMutex);
    pacingCv.wait(lock, [this] { return pacingCancelled || !stepHeld; });
    stepHeld = false;
}

bool GameBridge::releaseStep()
{
    {
        std::scoped_lock lock(pacingMutex);

        if(!stepHeld)
            return false;

        stepHeld = false;
    }

    pacingCv.notify_all();
    return true;
}

void GameBridge::pace(Beat beat)
{
    std::unique_lock lock(pacingMutex);

    // No timed dwell on a frame that is already held, or in a stepped game: the hold is
    // the beat, and a release would otherwise wait the dwell out before anything moved.
    if(!pacingPaused && !stepped)
    {
        const auto started = std::chrono::steady_clock::now();

        while(!pacingCancelled)
        {
            // Worked out again on every wake: setPacing() notifies, so a speed
            // changed in Settings lands on the beat already under way.
            const auto deadline = started + delayOf(beat);

            if(std::chrono::steady_clock::now() >= deadline)
                break;

            pacingCv.wait_until(lock, deadline);
        }
    }

    // Then holds while the game is paused. A second wait, so a pause that lands
    // mid-beat waits the beat out first. cancelPacing() ends both waits, which is
    // how a close on a paused game gets out.
    pacingCv.wait(lock, [this] { return pacingCancelled || !pacingPaused; });
}

void GameBridge::cancelPacing()
{
    {
        std::scoped_lock lock(pacingMutex);
        pacingCancelled = true;
    }

    pacingCv.notify_all();
}

void GameBridge::setPaused(bool paused)
{
    {
        std::scoped_lock lock(pacingMutex);
        pacingPaused = paused;
    }

    pacingCv.notify_all();
}
