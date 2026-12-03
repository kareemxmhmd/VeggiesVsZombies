#include "Config.h"
#include "Game.h"
#include "raylib.h"

namespace {

Image CreateGameIconImage() {
    if (FileExists("assets/icon.png")) {
        Image loaded = LoadImage("assets/icon.png");
        if (loaded.data != nullptr) {
            return loaded;
        }
    }

    constexpr int size = 64;
    Image img = GenImageColor(size, size, Color{18, 22, 24, 255});

    // Metallic dark-crimson border & inner badge
    ImageDrawRectangle(&img, 2, 2, 60, 60, Color{148, 56, 50, 255});
    ImageDrawRectangle(&img, 5, 5, 54, 54, Color{24, 26, 30, 255});

    // Stylized Eggplant defender emblem in the center
    ImageDrawCircle(&img, 32, 16, 7, Color{52, 128, 62, 255});
    ImageDrawCircle(&img, 26, 20, 6, Color{64, 152, 74, 255});
    ImageDrawCircle(&img, 38, 20, 6, Color{64, 152, 74, 255});

    ImageDrawCircle(&img, 32, 38, 17, Color{102, 48, 142, 255});
    ImageDrawCircle(&img, 32, 30, 12, Color{122, 62, 166, 255});
    ImageDrawCircle(&img, 25, 34, 4, Color{176, 122, 218, 200});

    // Fierce glowing eyes
    ImageDrawCircle(&img, 27, 35, 3, Color{246, 240, 224, 255});
    ImageDrawCircle(&img, 37, 35, 3, Color{246, 240, 224, 255});
    ImageDrawCircle(&img, 28, 35, 1, Color{20, 16, 24, 255});
    ImageDrawCircle(&img, 38, 35, 1, Color{20, 16, 24, 255});

    return img;
}

} // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(Config::ScreenWidth, Config::ScreenHeight, Config::WindowTitle);
    SetExitKey(KEY_NULL);
    SetTargetFPS(Config::TargetFPS);

    Image icon = CreateGameIconImage();
    SetWindowIcon(icon);
    UnloadImage(icon);

    // Launch in borderless fullscreen at native monitor resolution
    ToggleBorderlessWindowed();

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
