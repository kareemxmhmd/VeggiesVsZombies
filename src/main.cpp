#include "Config.h"
#include "Game.h"
#include "raylib.h"

int main() {
    InitWindow(Config::ScreenWidth, Config::ScreenHeight, Config::WindowTitle);
    SetExitKey(KEY_NULL);
    SetTargetFPS(Config::TargetFPS);

    Game game;
    game.Init();

    while (!WindowShouldClose()) {
        const float dt = GetFrameTime();
        game.Update(dt);

        BeginDrawing();
        game.Draw();
        EndDrawing();
    }

    game.Shutdown();
    CloseWindow();

    return 0;
}
