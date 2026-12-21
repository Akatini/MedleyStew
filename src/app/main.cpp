#include "editor/notes_window.h"

#include <QApplication>
#include <QCoreApplication>
#include <QStyleHints>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName("MedleyStew");
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif

    NotesWindow window;
    window.show();
    return app.exec();
}
