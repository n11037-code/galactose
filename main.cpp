#include <QApplication>
#include <QIcon>
#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setOrganizationName("galactose");
    app.setApplicationName("galactose-wrapper");
    app.setWindowIcon(QIcon(":/galactose.ico"));

    MainWindow w;
    w.show();
    return app.exec();
}
