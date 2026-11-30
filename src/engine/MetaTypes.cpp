#include "MetaTypes.h"

#include "GameBridge.h"
#include "Prompts.h"
#include "RoundResult.h"

#include "core/GameSnapshot.h"

#include <romanian_whist/Card.h>
#include <romanian_whist/GameEngine.h>

#include <memory>
#include <vector>

void registerMetaTypes()
{
    // The snapshot, which is what twelve of the thirteen callbacks publish.
    qRegisterMetaType<std::shared_ptr<const GameSnapshot>>();

    // No test fails without the two prompts' lines: Qt 6 registers them by
    // itself on this platform. They stay for a build where it does not, which
    // would hang, with one line on stderr, the moment it is the player's turn.
    qRegisterMetaType<BetPrompt>();
    qRegisterMetaType<PlayPrompt>();
    qRegisterMetaType<RoundResult>();

    qRegisterMetaType<romanian_whist::Card>();

    // Easy to miss, because it is the only payload that is not one of this
    // client's own types: gameOver() carries TWO of these across the boundary.
    qRegisterMetaType<std::vector<romanian_whist::Standing>>();
}
