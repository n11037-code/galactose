#include <QApplication>
#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setOrganizationName("galactose");
    app.setApplicationName("galactose-wrapper");

    MainWindow w;
    w.show();
    return app.exec();
}
