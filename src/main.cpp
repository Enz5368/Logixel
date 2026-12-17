#include "Editor.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QDir>
#include <QEventLoop>
#include <QQuickWindow>
#ifdef LOGIXEL_UI_TESTS
#include <QtTest/qtestmouse.h>

static void clickItem(QQuickWindow *window, QQuickItem *item, double fraction, bool doubleClick) {
    const auto point = item->mapToScene({item->width() * fraction, item->height() / 2}).toPoint();
    if (doubleClick) QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, point);
    else QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
}
#endif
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
    const auto dataPath = qgetenv("LOGIXEL_MLT_DATA").isEmpty() ? QByteArray("share/mlt-7") : qgetenv("LOGIXEL_MLT_DATA");
    const auto plugins = qgetenv("LOGIXEL_MLT_PLUGINS").isEmpty() ? QByteArray("plugins/mlt") : qgetenv("LOGIXEL_MLT_PLUGINS");
    qputenv("MLT_DATA",dataPath);
    using PutEnv=int (__cdecl *)(const char *,const char *);
    if (auto setUcrt=reinterpret_cast<PutEnv>(GetProcAddress(GetModuleHandleW(L"ucrtbase.dll"),"_putenv_s")))
        setUcrt("MLT_DATA",dataPath.constData());
    if (!mlt_factory_init(plugins.constData())) return 2;
    mlt_environment_set("MLT_DATA",dataPath.constData());
    qmlRegisterType<Editor>("Logixel",1,0,"Preview");
    int result=1;
    {
        QQmlApplicationEngine engine;
        engine.load(QUrl("qrc:/ui/Main.qml"));
        if (engine.rootObjects().isEmpty()) return 3;
        const auto args=app.arguments();
#ifdef LOGIXEL_UI_TESTS
        int submittedPeak=-1;
#endif
        if (args.size()==3 && args[1]=="--project") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            QTimer::singleShot(0,editor,[editor,args]{editor->loadProject(args[2]);});
        }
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
#ifdef LOGIXEL_UI_TESTS
        } else if (args.size()==4 && args[1]=="--test-linked-audio") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            auto url=QUrl::fromLocalFile(args[2]);
            if (!editor->importSource(url) || !editor->insertSource(url,0,0)) return 46;
            editor->splitVisual(0,30);
            editor->seek(33);
            QObject::connect(editor,&Editor::audioSubmitted,&app,[&submittedPeak](int value){
                submittedPeak=std::max(submittedPeak,value);
            });
            editor->toggle();
            QTimer::singleShot(900,&app,[&,window,editor,args]{
                if (editor->playing()) editor->toggle();
                auto clips=editor->visualTracks();
                if (clips.size()!=2 || !window->grabWindow().save(args[3]+".png")) {app.exit(47);return;}
                for (auto v:clips) {
                    auto clip=v.toMap();
                    if (!clip["audio"].toBool() || !QFileInfo::exists(clip["wave"].toUrl().toLocalFile()) ||
                        submittedPeak<0 || clip["silent"].toBool()!=(submittedPeak==0)) {app.exit(48);return;}
                }
                QObject::connect(editor,&Editor::rendered,&app,[&app](bool ok){app.exit(ok?0:49);});
                if (!editor->render(QUrl::fromLocalFile(args[3]),true,640,360)) app.exit(50);
            });
        } else if (args.size()==4 && args[1]=="--test-pages") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            auto url=QUrl::fromLocalFile(args[2]);
            QEventLoop imported;
            QObject::connect(editor,&Editor::prepared,&imported,[&](bool ok){imported.exit(ok?0:1);});
            if (!editor->importSource(url) || (editor->preparing() && imported.exec())) return 39;
            if (!editor->placePage(url,0,0,0)) return 40;
            editor->trimClip(true,0,false,30);
            if (!editor->placePage(url,1,180,0)) return 41;
            editor->seek(0);
            const auto first=editor->currentFrame();
            editor->seek(165);
            if (first.isNull() || first!=editor->currentFrame()) return 42;
            editor->seek(195);
            if (first==editor->currentFrame()) return 43;
            QObject::connect(editor,&Editor::rendered,&app,[&app](bool ok){app.exit(ok?0:44);});
            if (!editor->render(QUrl::fromLocalFile(args[3]),true,640,360)) return 45;
        } else if (args.size()==4 && (args[1]=="--test-4k" || args[1]=="--test-hdr")) {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            auto url=QUrl::fromLocalFile(args[2]);
            QEventLoop imported;
            QObject::connect(editor,&Editor::prepared,&imported,[&](bool ok){imported.exit(ok?0:1);});
            if (!editor->importSource(url) || (editor->preparing() && imported.exec()) || !editor->insertSource(url,0,0)) return 33;
            bool pq=args[1]=="--test-hdr";
            editor->trimClip(true,0,false,30-editor->count());
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){if(!ok) qWarning()<<editor->property("status"); app.exit(ok?0:34);});
            if (!editor->render(QUrl::fromLocalFile(args[3]),true,pq?640:3840,pq?360:2160,60,35,pq)) return 35;
        } else if (args.size()==3 && args[1]=="--test-speech") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            auto url=QUrl::fromLocalFile(args[2]);
            if (!editor->importSource(url) || !editor->placeSource(url,0)) return 31;
            QObject::connect(editor,&Editor::changed,&app,[&app,editor]{
                if (!editor->property("captions").toList().isEmpty()) {
                    qInfo()<<editor->property("captions").toList().first().toMap()["text"].toString();
                    app.exit(0);
                }
            });
            QTimer::singleShot(0,editor,&Editor::transcribe);
            QTimer::singleShot(60000,&app,[&app,editor]{qWarning()<<editor->property("status");app.exit(32);});
        } else if (args.size()==4 && args[1]=="--test-library-drop") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            auto *shelf=window->findChild<QQuickItem*>("mediaShelf");
            auto *track=window->findChild<QQuickItem*>("track");
            if (!editor->importSource(QUrl::fromLocalFile(args[2])) || editor->count()!=0) return 20;
            QTimer::singleShot(200,window,[&,window,editor,shelf,track,args] {
                const auto from=shelf->mapToScene({20,20}).toPoint();
                const auto to=track->mapToScene({track->width()/3,track->height()/2}).toPoint();
                QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,from);
                QTest::mouseMove(window,to);
                QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,to);
                const auto clips=editor->visualTracks();
                if (clips.size()!=1 || std::abs(clips.first().toMap()["offset"].toInt()-300)>1) {app.exit(21);return;}
                editor->moveTrack(true,0,360);
                const int originalLength=editor->visualTracks().first().toMap()["frames"].toInt();
                editor->insertSource(QUrl::fromLocalFile(args[2]),390,0);
                if (editor->visualTracks().size()!=3 || editor->count()!=360+2*originalLength) {app.exit(28);return;}
                editor->undoEdit(false);
                if (editor->visualTracks().size()!=1 || editor->count()!=360+originalLength) {app.exit(29);return;}
                editor->detachAudio(0);
                editor->trimClip(true,0,false,-10);
                editor->undoEdit(false);
                if (editor->audioTracks().size()!=1 || editor->visualTracks().first().toMap()["audio"].toBool()) {app.exit(25);return;}
                QString vid=editor->visualTracks().first().toMap()["id"].toString();
                QString aud=editor->audioTracks().first().toMap()["id"].toString();
                editor->moveSelection({vid,aud},30);
                if (editor->visualTracks().first().toMap()["offset"].toInt()!=390 ||
                    editor->audioTracks().first().toMap()["offset"].toInt()!=390) {app.exit(36);return;}
                editor->splitAudio(0,400);
                if (editor->audioTracks().size()!=2 || editor->visualTracks().size()!=1) {app.exit(37);return;}
                editor->undoEdit(false); editor->undoEdit(false);
                if (editor->audioTracks().first().toMap()["id"].toString()!=aud) {app.exit(38);return;}
                editor->transformClip(0,.35,.55,75,15,85,5);
                editor->setCaption(-1,"Montage Logixel",30,60,false);
                editor->fadeClip(true,0,15);
                const QString project=args[3]+".logixel";
                if (!editor->saveProject(QUrl::fromLocalFile(project),true)) {app.exit(26);return;}
                Editor restored;
                if (!restored.loadProject(project) || restored.count()!=editor->count() ||
                    restored.audioTracks().size()!=1 || restored.visualTracks().size()!=1 ||
                    restored.property("captions").toList().size()!=1 ||
                    restored.visualTracks().first().toMap()["rotation"].toInt()!=15) {app.exit(27);return;}
                if (editor->visualTracks().first().toMap()["offset"].toInt()!=360) {app.exit(22);return;}
                QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){
                    if (!ok) qWarning()<<editor->property("status");
                    app.exit(ok?0:23);
                });
                if (!editor->render(QUrl::fromLocalFile(args[3]),true)) app.exit(24);
            });
        } else if (args.size()==6 && args[1]=="--test-composition") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            if (!openTestClip(editor,args[2])) return 14;
            editor->seek(30);
            if (!openTestClip(editor,args[3]) || !openTestClip(editor,args[4])) return 15;
            editor->moveTrack(false,0,90);
            editor->adjustTrack(false,0,50);
            editor->adjustTrack(true,0,50);
            editor->splitVisual(0,75);
            if (editor->visualTracks().size()!=2 || editor->audioTracks().size()!=1) return 16;
            for (int frame : {15,60,90,185}) {
                editor->seek(frame);
                if (!editor->currentFrame().save(args[5]+"."+QString::number(frame)+".png")) return 17;
            }
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){
                if (!ok) qWarning()<<editor->property("status");
                app.exit(ok?0:18);
            });
            if (!editor->render(QUrl::fromLocalFile(args[5]))) return 19;
        } else if ((args.size()==4 || args.size()==5) && args[1]=="--test-split") {
            auto *window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor = window->findChild<Editor*>("editor");
            auto *track = window->findChild<QQuickItem*>("track");
            if (!track || !openTestClip(editor, args[2]) || editor->count() < 4) return 4;
            if (editor->property("audioOnly").toBool()) track=window->findChild<QQuickItem*>("linkedAudio");
            if (args.size()==5 && !openTestClip(editor,args[4])) return 4;
            const auto background=editor->audioTracks();
            QTimer::singleShot(200, window, [&,window,editor,track,args,background] {
                const int middle = editor->count() / 2;
                clickItem(window, track, 0.5, true);
                if (editor->segmentStarts() != QList<int>{0, middle}) { app.exit(10); return; }
                editor->seek(middle + 1);
                clickItem(window, editor, 0.5, true);
                if (editor->segmentStarts() != QList<int>{0, middle, middle + 1}) { app.exit(11); return; }
                if (args.size()==5) {
                    const auto after=editor->audioTracks();
                    if (background.size()!=1 || after.size()!=1 ||
                        background[0].toMap()["frames"]!=after[0].toMap()["frames"] ||
                        background[0].toMap()["name"]!=after[0].toMap()["name"]) { app.exit(13); return; }
                }
                clickItem(window, track, 0.25, false);
                if (editor->property("first").toInt() != 0 || editor->property("limit").toInt() != middle) {
                    app.exit(12); return;
                }
                QObject::connect(editor, &Editor::rendered, &app, [&app](bool ok){ app.exit(ok ? 0 : 5); });
                if (!editor->render(QUrl::fromLocalFile(args[3]))) app.exit(6);
            });
#endif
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
