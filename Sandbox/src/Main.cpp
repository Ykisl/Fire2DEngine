// Sandbox — пустая стартовая точка. Окно + очистка экрана (логика в Application).
// Примеры использования RHI смотрите в Demos/*.

#include <Fire2D/Fire2D.h>

class SandboxApp : public Fire2D::Application {
public:
    SandboxApp() : Fire2D::Application(Fire2D::WindowDesc{"Fire2D Sandbox", 1280, 720}) {}
};

int main(int, char**) {
    SandboxApp app;
    app.Run();
    return 0;
}
