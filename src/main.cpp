#include "notes_window.h"

#include <QApplication>
#include <QCoreApplication>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName("MedleyStew");

    NotesWindow window;
    window.show();
    return app.exec();
}
