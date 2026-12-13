#include "Editor.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QFileInfo>

// MinGW's GUI startup can call main directly using the application's UCRT.
#ifdef main
#undef main
#endif
int main(int argc,char **argv) {
    qputenv("QT_QUICK_CONTROLS_STYLE","Basic");
    QGuiApplication app(argc,argv);
    app.setApplicationName("Logixel");
    const auto base=app.applicationDirPath();
    qputenv("MLT_DATA",(base+"/share/mlt-7").toUtf8());
    if (!mlt_factory_init((base+"/plugins/mlt").toUtf8().constData())) return 2;
    qmlRegisterType<Editor>("Logixel",1,0,"Preview");
    int result=1;
    {
        QQmlApplicationEngine engine;
        engine.load(QUrl("qrc:/ui/Main.qml"));
        if (engine.rootObjects().isEmpty()) return 3;
        const auto args=app.arguments();
        if (args.size()==4 && args[1]=="--test-segment") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            if (!editor || !editor->open(QUrl::fromLocalFile(args[2])) || editor->count()<150) return 4;
            editor->seek(60); editor->mark(true);
            if (!editor->currentFrame().save(args[3]+".first.png")) return 7;
            editor->seek(149); editor->mark(false);
            if (!editor->currentFrame().save(args[3]+".last.png")) return 7;
            QObject::connect(editor,&Editor::rendered,&app,[&app](bool ok){app.exit(ok?0:5);});
            if(!editor->render(QUrl::fromLocalFile(args[3]))) return 6;
        }
        result=app.exec();
    }
    mlt_factory_close(); return result;
}
