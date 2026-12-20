#include "gui/main_window.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    application.setApplicationName("Parallel Image Processor");

    g9::MainWindow window;
    window.show();

    return application.exec();
}
