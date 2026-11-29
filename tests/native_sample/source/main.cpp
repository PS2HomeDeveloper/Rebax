#include <rebax.hpp>
#include <rebax_scenes.h>

int main() {
    if (!rebax::init()) return 1;
    scene_main_load();
    while (rebax::begin_frame()) {
        float dt = rebax::delta_time();
        main_Player.position_x += 10.0f * dt;
        scene_main_update(dt);
        scene_main_draw();
        rebax::end_frame();
    }
    scene_main_unload();
    rebax::shutdown();
    return 0;
}
