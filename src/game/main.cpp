#include "application.h"
#ifdef LUMOS_EDITOR
#include "editoroverlay.h"
#endif


int main()
{
    Application app;
    app.initEngine();
#ifdef LUMOS_EDITOR
    Lumos::Editor::EditorOverlay editor(app.engine());
    app.engine().setOverlay(&editor);
#endif
    app.run();
}
