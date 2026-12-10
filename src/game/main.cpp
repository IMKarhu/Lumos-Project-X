#include "engine/engine.h"
#include "application.h"
#ifdef LUMOS_EDITOR
#include "editoroverlay.h"
#endif

#include <stdexcept>


int main()
{
    Lumos::LumosEngine engine;
    if (!engine.initEngine(1280, 720, "LumosEngine test")) {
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
