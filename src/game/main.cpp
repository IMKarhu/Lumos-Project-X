#include "engine/engine.h"
#include "application.h"
#ifdef LUMOS_EDITOR
#include "editoroverlay.h"
#endif

#include <stdexcept>
#include <string_view>
#include <span>

#ifdef NDEBUG
constexpr bool DEFAULTVALIDATION = false;
#else
constexpr bool DEFAULTVALIDATION = true;
#endif


int main(int argc, char** argv)
{
    bool validation = DEFAULTVALIDATION;
    for (std::string_view arg : std::span(argv + 1, argc - 1)) {
        if (arg == "--validation") {
            validation = true;
        }
        if (arg == "--no-validation") {
            validation = false;
        }
    }

    Lumos::LumosEngine engine;
    if (!engine.initEngine(1280, 720, "LumosEngine test", validation)) {
        throw std::runtime_error("Failed to initialize engine");
    }
    Application app(engine);
    app.init();
#ifdef LUMOS_EDITOR
    Lumos::Editor::EditorOverlay editor(engine);
    engine.setOverlay(&editor);
#endif
    engine.run(app);
}
