// UniLiDAR Art GUI Monitor
// 基于 Dear ImGui + GLFW + OpenGL 的监控界面

#include "gui_window.h"
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
    // 隐藏控制台窗口（如果是从控制台启动的）
    // 注意：如果编译时使用 WIN32 子系统，则不需要这个
    // FreeConsole();
#endif

    GUIWindow gui;

    if (!gui.initialize(900, 700)) {
        fprintf(stderr, "Failed to initialize GUI\n");
        return 1;
    }

    gui.run();
    gui.shutdown();

    return 0;
}

#ifdef _WIN32
// Windows GUI 应用入口点
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow) {
    return main(__argc, __argv);
}
#endif
