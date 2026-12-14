#include "Editor.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QDir>
#include <QEventLoop>
#include <QQuickWindow>

static bool openTestClip(Editor *editor, const QString &path) {
    if (!editor) return false;
    QEventLoop wait;
    QObject::connect(editor,&Editor::prepared,&wait,[&wait](bool ok){wait.exit(ok?0:1);});
    if (!editor->open(QUrl::fromLocalFile(path))) return false;
    return !editor->preparing() || wait.exec()==0;
}

int main(int argc,char **argv) {
    qputenv("QT_QUICK_CONTROLS_STYLE","Basic");
    if (qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND")) qputenv("QT_QUICK_BACKEND","software");
    QGuiApplication app(argc,argv);
    app.setApplicationName("Logixel");
    // Load the bundled plugins even when the parent directory contains non-ASCII characters.
    if (!QDir::setCurrent(app.applicationDirPath())) return 2;
    // MLT uses UCRT, while the Qt 6.8 MinGW kit uses MSVCRT. Set the plugin
    // data path in both environments before MLT reads its initialization files.
    qputenv("MLT_DATA","share/mlt-7");
    using PutEnv=int (__cdecl *)(const char *,const char *);
    if (auto setUcrt=reinterpret_cast<PutEnv>(GetProcAddress(GetModuleHandleW(L"ucrtbase.dll"),"_putenv_s")))
        setUcrt("MLT_DATA","share/mlt-7");
    if (!mlt_factory_init("plugins/mlt")) return 2;
    mlt_environment_set("MLT_DATA","share/mlt-7");
    qmlRegisterType<Editor>("Logixel",1,0,"Preview");
    int result=1;
    {
        QQmlApplicationEngine engine;
        engine.load(QUrl("qrc:/ui/Main.qml"));
        if (engine.rootObjects().isEmpty()) return 3;
        const auto args=app.arguments();
        if ((args.size()==3 || args.size()==4) && args[1]=="--test-window") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            if (args.size()==4) {
                if (!openTestClip(editor,args[3])) return 4;
                editor->toggle();
            }
            QTimer::singleShot(900,&app,[&app,window,editor,args]{
                if (args.size()==4 && editor->property("cursor").toInt()<2) {app.exit(9); return;}
                app.exit(window && window->grabWindow().save(args[2]) ? 0 : 8);
            });
        } else if (args.size()==4 && args[1]=="--test-segment") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            if (!openTestClip(editor,args[2]) || editor->count()<150) {
                if(editor) qWarning() << editor->property("status") << editor->count();
                return 4;
            }
            editor->seek(60); editor->mark(true);
            if (!editor->currentFrame().save(args[3]+".first.png")) return 7;
            editor->seek(149); editor->mark(false);
            if (!editor->currentFrame().save(args[3]+".last.png")) return 7;
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){
                if (!ok) qWarning() << editor->property("status");
                app.exit(ok?0:5);
            });
            if(!editor->render(QUrl::fromLocalFile(args[3]))) return 6;
        }
        result=app.exec();
    }
    mlt_factory_close(); return result;
}
