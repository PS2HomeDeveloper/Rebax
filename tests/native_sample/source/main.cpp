#include <rebax.hpp>

static int player;

void rebax_game_start() {
    player = rebax::node("main/Player");
    rebax::log("native sample started");
}
void rebax_game_update(float dt) { rebax::move(player, 10.0f * dt, 0.0f); }
void rebax_game_stop() { }
