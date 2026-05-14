#include "P2PChatWidget.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    P2PChatWidget w;
    w.show();
    return a.exec();
}
