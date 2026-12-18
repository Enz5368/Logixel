#include "SoundCatalog.h"
#include "Editor.h"
#include <QGuiApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QSaveFile>
#include <QElapsedTimer>
#include <QQmlContext>
#include <QPalette>
#include <QKeyEvent>
#include <QQmlApplicationEngine>
#include <QDir>
#include <QEventLoop>
#include <QQuickWindow>
#include <QJSValue>
#ifdef LOGIXEL_UI_TESTS
#include <QtTest/qtestmouse.h>
#include <QtTest/qtestkeyboard.h>
#include <QtTest/qtestcase.h>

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

int runWorkspaceTest(QGuiApplication &,QQuickWindow *,const QStringList &);

int main(int argc,char **argv) {
    qputenv("QT_QUICK_CONTROLS_STYLE","Basic");

    QCoreApplication::setApplicationName("Logixel");
    QTemporaryDir testSettings;
    if (argc>1 && QByteArray(argv[1]).startsWith("--test-") && testSettings.isValid())
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,testSettings.path());
    if (argc>1 && QByteArray(argv[1]).startsWith("--test-"))
        QStandardPaths::setTestModeEnabled(true);
    QSettings preferences(QSettings::IniFormat,QSettings::UserScope,"Logixel","Interactions");
    if (preferences.value("software",false).toBool() && qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND","software");
    QGuiApplication app(argc,argv);
    QPalette theme;
    theme.setColor(QPalette::Window,QColor("#19191b"));
    theme.setColor(QPalette::Base,QColor("#101011"));
    theme.setColor(QPalette::Button,QColor("#28282b"));
    theme.setColor(QPalette::Highlight,QColor("#d8c9ac"));
    theme.setColor(QPalette::HighlightedText,QColor("#101011"));
    for (auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText}) {
        theme.setColor(role,QColor("#f2f0eb"));
        theme.setColor(QPalette::Disabled,role,QColor("#a3a3a8"));
    }
    app.setPalette(theme);
    // Load the bundled plugins even when the parent directory contains non-ASCII characters.
    if (!QDir::setCurrent(app.applicationDirPath())) return 2;
    // MLT uses UCRT, while the Qt 6.8 MinGW kit uses MSVCRT. Set the plugin
    // data path in both environments before MLT reads its initialization files.
    const auto dataPath = qgetenv("LOGIXEL_MLT_DATA").isEmpty() ? QByteArray("share/mlt-7") : qgetenv("LOGIXEL_MLT_DATA");
    const auto plugins = qgetenv("LOGIXEL_MLT_PLUGINS").isEmpty() ? QByteArray("plugins/mlt") : qgetenv("LOGIXEL_MLT_PLUGINS");
    qputenv("MLT_DATA",dataPath);
    using PutEnv=int (__cdecl *)(const char *,const char *);
    // Limit per-source decoder queues when several layers are visible.
    const auto threads=qEnvironmentVariableIsEmpty("MLT_AVFORMAT_THREADS")?QByteArray("3"):qgetenv("MLT_AVFORMAT_THREADS");
    qputenv("MLT_AVFORMAT_THREADS",threads);
    if (auto setUcrt=reinterpret_cast<PutEnv>(GetProcAddress(GetModuleHandleW(L"ucrtbase.dll"),"_putenv_s"))) {
        setUcrt("MLT_DATA",dataPath.constData());
        setUcrt("MLT_AVFORMAT_THREADS",threads.constData());
    }
    if (!mlt_factory_init(plugins.constData())) return 2;
    mlt_environment_set("MLT_DATA",dataPath.constData());
    qmlRegisterType<SoundCatalog>("Logixel",1,0,"SoundCatalog");
    qmlRegisterType<Editor>("Logixel",1,0,"Preview");
    int result=1;
    {
        QQmlApplicationEngine engine;
        QDir().mkpath(QFileInfo(preferences.fileName()).absolutePath());
        engine.rootContext()->setContextProperty("preferencesPath",QUrl::fromLocalFile(preferences.fileName()));
        BOOL animations=TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animations,0);
        engine.rootContext()->setContextProperty("systemMotion",bool(animations));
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
        if (args.size()==4 && args[1]=="--test-workspace") {
            return runWorkspaceTest(app,qobject_cast<QQuickWindow*>(engine.rootObjects().first()),args);
        } else if ((args.size()==3 || args.size()==4) && args[1]=="--test-window") {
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
        } else if (args.size()==3 && args[1]=="--test-relink") {
            QTemporaryDir directory;
            const QString copy=directory.filePath("original.mp4");
            const QString moved=directory.filePath("moved.mp4");
            if (!directory.isValid() || !QFile::copy(args[2],copy)) return 125;
            Editor session;
            auto *editor=&session;
            auto url=QUrl::fromLocalFile(copy);
            if (!editor->importSource(url) || !QFile::rename(copy,moved)) return 126;
            const auto newUrl=QUrl::fromLocalFile(moved);
            if (!editor->relink(url,newUrl) || !editor->insertSource(newUrl,0,0)) return 127;
            if (editor->uses(url)!=0 || editor->uses(newUrl)!=1) return 128;
            const auto doc=QUrl::fromLocalFile(directory.filePath("relocated.logixel"));
            if (!editor->saveProject(doc)) return 129;
            Editor loaded;
            if (!loaded.loadProject(doc.toLocalFile()) || loaded.uses(newUrl)!=1) return 130;
            return 0;
        } else if (args.size()==4 && args[1]=="--test-motion") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            auto *prefs=window->findChild<QObject*>("interactionSettings");
            if (!prefs) return 105;
            window->resize(900,650);
            QVariantList urls{QUrl::fromLocalFile(args[2])};
            if (!QMetaObject::invokeMethod(window,"importFiles",Q_ARG(QVariant,QVariant(urls)))) return 106;
            if (!QTest::qWaitFor([&]{return editor->property("progress").toDouble()>0 && editor->busy();},15000)) return 107;
            QTest::qWait(70);
            if (!window->grabWindow().save(args[3]+".png")) return 108;
            if (!QTest::qWaitFor([&]{return !editor->busy();},30000)) return 109;
            if (!editor->insertSource(urls[0].toUrl(),0,0)) return 110;
            prefs->setProperty("motion",1);
            QTest::qWait(100);
            if (window->property("waves").toBool()) return 111;
            prefs->setProperty("motion",2);
            if (window->property("motionTime").toInt()!=0) return 112;
            auto *panel=window->findChild<QObject*>("appearance");
            if (!panel || !QMetaObject::invokeMethod(panel,"open")) return 113;
            QTest::qWait(700);
            if (!window->grabWindow().save(args[3]+".prefs.png")) return 114;
            QSettings saved(preferences.fileName(),QSettings::IniFormat);
            if (saved.value("motion").toInt()!=2) return 115;
            QMetaObject::invokeMethod(panel,"close");
            prefs->setProperty("motion",0);
            auto *exportPanel=window->findChild<QObject*>("renderDialog");
            if (!exportPanel || !QMetaObject::invokeMethod(exportPanel,"begin",Q_ARG(QVariant,QVariant(QUrl::fromLocalFile(args[3]))))) return 116;
            QTest::qWait(700);
            if (!window->grabWindow().save(args[3]+".export.png")) return 117;
            if (!QTest::qWaitFor([&]{return !editor->busy();},45000) || !exportPanel->property("success").toBool()) return 118;
            return 0;
        } else if (args.size()==4 && args[1]=="--test-cancel") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            const auto url=QUrl::fromLocalFile(args[2]);
            const auto dest=QUrl::fromLocalFile(args[3]);
            if (QFileInfo::exists(args[3])) return 93;
            editor->queueSource(url);
            editor->cancel();
            if (!QTest::qWaitFor([&]{return !editor->busy();},5000) ||
                !editor->property("library").toList().isEmpty()) return 94;
            QVariantList urls{QUrl::fromLocalFile(args[2]+".missing"),url};
            if (!QMetaObject::invokeMethod(window,"importFiles",Q_ARG(QVariant,QVariant(urls)))) return 95;
            if (!QTest::qWaitFor([&]{return !editor->busy() && editor->property("library").toList().size()==1;},10000)) return 96;
            if (!editor->insertSource(url,0,0) || !editor->render(dest,true,3840,2160,60,35)) return 97;
            if (!QTest::qWaitFor([&]{return editor->property("progress").toDouble()>0 || !editor->busy();},15000)) return 98;
            if (!editor->busy()) return 99;
            editor->cancel();
            if (!QTest::qWaitFor([&]{return !editor->busy();},5000) || QFileInfo::exists(args[3])) return 100;
            if (!editor->render(dest,true,1920,1080)) return 101;
            if (!QTest::qWaitFor([&]{return !editor->busy();},30000) || !QFileInfo::exists(args[3])) return 102;
            if (editor->render(dest,true)) return 103;
            return 0;
        } else if (args.size()>=4 && args[1]=="--test-interactions") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            QVariantList urls;
            for (const auto &path:args.mid(3)) urls<<QUrl::fromLocalFile(path);
            window->requestActivate();
            QTest::qWait(250);
            if (!QMetaObject::invokeMethod(window,"importFiles",Q_ARG(QVariant,QVariant(urls)))) return 80;
            if (!QTest::qWaitFor([&]{return !editor->busy() && editor->property("library").toList().size()==urls.size();},20000)) return 81;
            if (editor->count() || !editor->insertSource(urls.first().toUrl(),60,0)) return 82;
            QTest::qWait(300);
            auto *rows=window->findChild<QQuickItem*>("visualRows");
            if (!rows) return 83;
            auto *divider=window->findChild<QQuickItem*>("timelineDivider");
            auto *panel=window->findChild<QQuickItem*>("workspace");
            auto *upper=window->findChild<QQuickItem*>("upperPanels");
            if (!divider || !panel || !upper) return 130;
            const auto original=panel->height(), preview=upper->height();
            auto grip=[&]{return divider->mapToScene(QPointF(divider->width()/2,5)).toPoint();};
            auto *help=window->findChild<QObject*>("timelineHelp");
            if (!help) return 223;
            QTest::mouseMove(window,rows->mapToScene(QPointF(rows->width()*0.11,12)).toPoint());
            if (!QTest::qWaitFor([&]{return help->property("visible").toBool() &&
                help->property("text").toString().contains("Alt + glisser");},1500)) return 224;
            window->grabWindow().save(args[2]+".help.png");
            QTest::mouseMove(window,rows->mapToScene(QPointF(rows->width()*0.8,12)).toPoint());
            if (!QTest::qWaitFor([&]{return help->property("visible").toBool() &&
                help->property("text").toString().contains("Maj + glisser");},1500)) return 225;
            const auto start=grip();
            QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,start);
            QTest::mouseMove(window,start-QPoint(0,100),40);
            QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,start-QPoint(0,100));
            QTest::qWait(100);
            if (qAbs(panel->height()-original-100)>1 || qAbs(upper->height()-preview+100)>1) return 131;
            QTest::mouseDClick(window,Qt::LeftButton,Qt::NoModifier,grip());
            QTest::qWait(100);
            if (qAbs(panel->height()-original)>1) return 132;
            clickItem(window,rows,0.11,false);
            QTest::qWait(100);
            if (!window->findChild<QQuickItem*>("deleteSelection")->isVisible()) return 84;
            auto *guard=window->findChild<QObject*>("deletionGuard");
            QTest::keyPress(window,Qt::Key_Delete);
            QTest::qWait(150);
            if (!guard->property("holding").toBool()) return 85;
            QTest::keyRelease(window,Qt::Key_Delete);
            QTest::qWait(650);
            if (editor->count()==0 || guard->property("visible").toBool()) return 86;
            auto *remove=window->findChild<QQuickItem*>("deleteSelection");
            clickItem(window,remove,0.5,false);
            QTest::qWait(100);
            auto *button=window->findChild<QQuickItem*>("confirmHold");
            if (!button || !button->isVisible()) return 90;
            const auto center=button->mapToScene({button->width()/2,button->height()/2}).toPoint();
            QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,center);
            QTest::qWait(100);
            if (!guard->property("holding").toBool()) return 91;
            QTest::mouseMove(window,center+QPoint(0,100));
            QTest::qWait(650);
            QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,center+QPoint(0,100));
            if (!editor->count() || guard->property("holding").toBool()) return 92;
            QTest::keyClick(window,Qt::Key_Escape);
            QTest::qWait(100);
            clickItem(window,rows,0.11,false);
            QTest::keyPress(window,Qt::Key_Delete);
            QTest::qWait(120);
            QQuickWindow other;
            other.resize(100,100);
            other.show();
            other.requestActivate();
            QTest::qWait(680);
            QTest::keyRelease(window,Qt::Key_Delete);
            if (guard->property("visible").toBool() || !editor->count()) return 104;
            other.close();
            window->requestActivate();
            QTest::qWait(150);
            clickItem(window,rows,0.11,false);
            QTest::keyPress(window,Qt::Key_Delete);
            QTest::qWait(200);
            if (!window->grabWindow().save(args[2])) return 87;
            QTest::qWait(550);
            QTest::keyRelease(window,Qt::Key_Delete);
            if (editor->count()!=0) return 88;
            editor->undoEdit(false);
            if (!editor->count()) return 89;
            if (editor->removeAsset(urls.first().toUrl())) return 119;
            const auto first=editor->visualTracks().first().toMap();
            if (!editor->insertSource(urls.first().toUrl(),60,1)) return 120;
            const auto second=editor->visualTracks().last().toMap();
            editor->audioSettings(true,1,65,10);
            if (!editor->eraseClips({first["id"].toString(),second["id"].toString()},false) || editor->count()) return 121;
            editor->undoEdit(false);
            if (editor->visualTracks().size()!=2 || editor->visualTracks().last().toMap()["gain"].toInt()!=65) return 122;
            editor->undoEdit(true);
            if (editor->count() || !editor->removeAsset(urls.first().toUrl())) return 123;
            editor->undoEdit(false);
            const auto imported=editor->property("library").toList();
            if (imported.size()!=urls.size()) return 124;
            QVariant silent;
            for (const auto &asset:imported)
                if (asset.toMap()["url"].toUrl()==urls.last().toUrl()) silent=asset;
            if (editor->insertSelection({silent,silent},300,0).isEmpty()) return 131;
            const auto clips=editor->visualTracks();
            if (clips.size()!=2 || clips[1].toMap()["offset"].toInt()!=300+clips[0].toMap()["frames"].toInt()) return 132;
            editor->undoEdit(false);
            if (editor->count()) return 133;
            editor->undoEdit(true);
            if (editor->visualTracks().size()!=2) return 134;
            QMetaObject::invokeMethod(window,"changeZoom",Q_ARG(QVariant,QVariant(2)),Q_ARG(QVariant,QVariant(0.5)));
            QTest::qWait(250);
            window->setProperty("viewStart",250);
            QTest::qWait(100);
            const int span=window->property("span").toInt();
            const auto point=rows->mapToScene({rows->width()*80/span,16}).toPoint();
            const QPoint to=point+QPoint(qRound(rows->width()*30/span),0);
            QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,point);
            QTest::mouseMove(window,to);
            QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,to);
            QTest::qWait(150);
            bool relocated=false;
            for (const auto &clip:editor->visualTracks())
                if (clip.toMap()["id"]==clips.first().toMap()["id"] && std::abs(clip.toMap()["offset"].toInt()-330)<=1) relocated=true;
            if (!relocated) return 135;
            QTest::mouseClick(window,Qt::RightButton,Qt::NoModifier,to);
            QTest::qWait(200);
            window->grabWindow().save(args[2]+".menu.png");
            if (!window->property("clipMenuVisible").toBool()) return 226;
            QTest::keyClick(window,Qt::Key_Escape);
            QTest::qWait(250);
            const auto body=[&](int frame) {
                return rows->mapToScene({rows->width()*(frame-window->property("viewStart").toInt())/span,14}).toPoint();
            };
            QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,body(350));
            QTest::mouseClick(window,Qt::LeftButton,Qt::ControlModifier,body(580));
            auto selection=[&]{return window->property("clipSelection").value<QJSValue>().toVariant().toList().size();};
            if (selection()!=2) return 227;
            QTest::mouseClick(window,Qt::LeftButton,Qt::ControlModifier,body(580));
            if (selection()!=1) return 228;
            auto drag=[&](QPoint a,QPoint b,Qt::KeyboardModifiers mods) {
                QTest::mousePress(window,Qt::LeftButton,mods,a);
                for (int i=1;i<=5;++i) QTest::mouseMove(window,a+(b-a)*i/5,20);
                QTest::mouseRelease(window,Qt::LeftButton,mods,b);
                QTest::qWait(300);
            };
            const auto before=editor->visualTracks().size();
            const auto y=rows->property("contentY").toReal();
            drag(body(350),body(350)+QPoint(0,60),Qt::NoModifier);
            if (rows->property("contentY").toReal()!=y || rows->property("count").toInt()!=1 ||
                editor->visualTracks().last().toMap()["lane"].toInt()!=0) return 230;
            drag(body(350),body(380)+QPoint(0,40),Qt::AltModifier);
            if (editor->visualTracks().size()!=before+1 || qAbs(editor->visualTracks().last().toMap()["offset"].toInt()-360)>2) return 229;
            return 0;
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
        } else if (args.size()==4 && args[1]=="--test-transitions") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            auto url=QUrl::fromLocalFile(args[2]);
            if (!editor->importSource(url) || !editor->insertSource(url,0,0)) return 170;
            editor->splitVisual(0,45);
            for (QString name:{"black","flash","defocus","wipe","cross"}) {
                if (!editor->transition(0,45,24,name) || editor->count()!=90) return 171;
                if (name!="cross") editor->undoEdit(false);
            }
            if (editor->effectList().size()!=3) return 172;
            editor->configureEffect(0,{{"mask","ellipse"},{"radius",80},{"soft",15}});
            window->setProperty("fxPanel",true);
            QMetaObject::invokeMethod(window,"selectFx",Q_ARG(QVariant,QVariant(0)));
            QTest::qWait(400);
            window->grabWindow().save(args[3]+".png");
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){if(!ok) qWarning()<<editor->property("status");app.exit(ok?0:173);});
            if (!editor->render(QUrl::fromLocalFile(args[3]),true,640,360)) return 174;
        } else if (args.size()==4 && args[1]=="--test-track-mask") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            auto url=QUrl::fromLocalFile(args[2]);
            if (!editor->importSource(url) || !editor->insertSource(url,0,0)) return 175;
            editor->attachEffect("blur",0,60,0,100,editor->visualTracks().first().toMap()["id"].toString());
            editor->configureEffect(0,{{"mask","ellipse"},{"mx",25},{"my",50},{"radius",18}});
            editor->trackMask(0,false);
            if (!QTest::qWaitFor([&]{return !editor->tracking();},15000)) return 176;
            auto fx=editor->effectList().first().toMap();
            auto keys=fx["mxKeys"].toList();
            if (keys.size()<3 || keys.last().toMap()["value"].toDouble()<69 || fx["lost"].toInt()!=-1) {
                qWarning()<<editor->property("status");return 177;
            }
            editor->seek(10);editor->mark(true);editor->seek(19);editor->mark(false);
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){if(!ok) qWarning()<<editor->property("status");app.exit(ok?0:178);});
            if (!editor->render(QUrl::fromLocalFile(args[3]),false,320,180)) return 179;
        } else if (args.size()==4 && args[1]=="--test-recipes") {
            auto *editor=engine.rootObjects().first()->findChild<Editor*>("editor");
            auto url=QUrl::fromLocalFile(args[2]);
            if (!editor->importSource(url)) return 164;
            int failures=0;
            QTemporaryDir tmp;
            for (bool audio:{false,true}) {
                const auto options=editor->treatments(audio);
                for (int i=0;i<options.size();++i) {
                    const auto path=tmp.filePath(QString::number(i)+(audio?".wav":".mp4"));
                    editor->processMedia(url,QUrl::fromLocalFile(path),audio,i,.6);
                    if (!QTest::qWaitFor([&]{return !editor->busy();},30000)) return 165;
                    if (QFileInfo(path).size()<100) {
                        ++failures;qWarning()<<options[i]<<editor->property("status");
                    }
                }
            }
            if (failures) return 166;
            if (!editor->insertSource(url,0,0)) return 167;
            const auto id=editor->visualTracks().first().toMap()["id"].toString();
            editor->attachEffect("mono",0,30,0,100,id);
            QVariantList points={QVariantMap{{"at",0},{"value",0}},QVariantMap{{"at",29},{"value",100}}};
            editor->configureEffect(0,{{"amountKeys",points},{"curve","ease"}});
            editor->attachEffect("pixel",30,30,0,100,id);
            editor->configureEffect(1,{{"mask","ellipse"},{"mxKeys",points},{"soft",10}});
            editor->attachEffect("quiet",0,30,0,100,id);
            editor->configureEffect(2,{{"amountKeys",points}});
            int t=60;
            for (QString type:{"warm","cold","light","contrast","darken","sepia","opacity","saturate","vertical"})
                editor->attachEffect(type,t++,1,0,80,id);
            editor->seek(40);
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){if(!ok) qWarning()<<editor->property("status");app.exit(ok?0:168);});
            if (!editor->render(QUrl::fromLocalFile(args[3]),true,640,360)) return 169;
        } else if (args.size()==4 && args[1]=="--test-sounds") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            auto *catalog=window->findChild<SoundCatalog*>("soundCatalog");
            auto *grid=window->findChild<QQuickItem*>("soundGrid");
            auto *player=window->findChild<Editor*>("soundMonitor");
            auto *search=window->findChild<QQuickItem*>("soundSearch");
            if (!catalog || !grid || !search || !player || !QTest::qWaitFor([&]{return !catalog->running();},30000)) return 152;
            qInfo()<<"Catalogue"<<catalog->items().size()<<catalog->property("failure");
            if (catalog->items().size()<21 || editor->count()) return 153;
            window->setProperty("fxPanel",true);window->setProperty("soundPanel",true);
            search->setProperty("text","inquietante");
            QTest::qWait(300);
            if (grid->property("count").toInt()!=1) return 154;
            auto origin=grid->mapToScene({15,59}).toPoint();
            QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,origin);
            QTest::qWait(250);
            if (!player->playing() || player->property("cursor").toInt()<1 || editor->count()) return 155;
            QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,origin);
            if (player->playing()) return 156;
            QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,grid->mapToScene({grid->width()*0.55,33}).toPoint());
            QTest::qWait(100);
            if (!player->playing() || player->property("cursor").toInt()<player->count()/3) return 222;
            player->toggle();
            auto *track=window->findChild<QQuickItem*>("track");
            auto a=grid->mapToScene({25,15}).toPoint();
            auto b=track->mapToScene({track->width()/30.,track->height()/2}).toPoint();
            QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,a);
            QTest::mouseMove(window,b,80);
            QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,b);
            QTest::qWait(200);
            if (editor->audioTracks().size()!=1 || qAbs(editor->audioTracks().first().toMap()["offset"].toInt()-30)>1) return 157;
            const auto clip=editor->audioTracks().first().toMap();
            auto id=clip["id"].toString();
            editor->attachEffect("mute",30,60,0,100,id);
            editor->moveTrack(false,0,0);
            if (editor->effectList().first().toMap()["at"].toInt()!=0) return 158;
            editor->splitAudio(0,30);
            if (editor->effectList().size()!=2) return 159;
            editor->undoEdit(false);
            if (!editor->dropSound(catalog->items().first().toMap()["path"].toString(),30)) return 160;
            editor->loopAudio(1,2);
            if (editor->audioTracks().size()!=4) return 180;
            editor->undoEdit(false);
            if (editor->audioTracks().size()!=2) return 181;
            search->setProperty("text","");
            QTest::qWait(300);
            window->grabWindow().save(args[2]);
            QTemporaryDir tmp;
            const auto project=tmp.filePath("sons.logixel");
            Editor copy;
            if (!editor->saveProject(QUrl::fromLocalFile(project),true) || !copy.loadProject(project) ||
                copy.audioTracks().size()!=2 || copy.effectList()!=editor->effectList()) return 161;
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){if(!ok) qWarning()<<editor->property("status");app.exit(ok?0:162);});
            if (!editor->render(QUrl::fromLocalFile(args[3]),true)) return 163;
        } else if (args.size()==4 && args[1]=="--test-effects") {
            auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto *editor=window->findChild<Editor*>("editor");
            const auto url=QUrl::fromLocalFile(args[2]);
            QEventLoop prepared;
            QObject::connect(editor,&Editor::prepared,&prepared,[&](bool ok){prepared.exit(ok?0:1);});
            if (!editor->importSource(url) || (editor->preparing() && prepared.exec()) || !editor->insertSource(url,0,0)) return 140;
            QTest::qWait(300);
            clickItem(window,window->findChild<QQuickItem*>("effectsTab"),.5,false);
            QTest::qWait(200);
            auto *rows=window->findChild<QQuickItem*>("visualRows");
            std::function<QQuickItem*(QQuickItem*)> findTile=[&](QQuickItem *item)->QQuickItem* {
                if (item->objectName()=="fx-blur") return item;
                for (auto *child:item->childItems()) if (auto *found=findTile(child)) return found;
                return nullptr;
            };
            auto *tile=findTile(window->contentItem());
            if (!tile) return 141;
            auto drag=[&](QPoint a,QPoint b){
                QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,a);
                QTest::mouseMove(window,b,50);
                QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,b);
                QTest::qWait(150);
            };
            drag(tile->mapToScene({20,15}).toPoint(),rows->mapToScene({2,10}).toPoint());
            if (editor->effectList().size()!=1) return 142;
            auto *fx=window->findChild<QQuickItem*>("effectRows");
            const int edge=qRound(fx->width()*editor->count()/900.)-3;
            drag(fx->mapToScene({double(edge),12}).toPoint(),fx->mapToScene({double(edge-30),12}).toPoint());
            if (editor->effectList().first().toMap()["length"].toInt()>editor->count()-10) return 149;
            drag(fx->mapToScene({30,12}).toPoint(),fx->mapToScene({40,12}).toPoint());
            if (editor->effectList().first().toMap()["at"].toInt()<5) return 143;
            editor->editEffect(0,"blur",0,10,0,60);
            editor->editEffect(-1,"mono",10,10,0,100);
            editor->editEffect(-1,"mirror",20,10,0,100);
            editor->editEffect(-1,"negative",30,10,0,100);
            editor->editEffect(-1,"green",40,10,0,55);
            editor->editEffect(-1,"mute",30,30,0,100);
            editor->editEffect(-1,"monoAudio",0,12,0,100);
            editor->editEffect(-1,"left",12,12,0,60);
            editor->undoEdit(false);
            if (editor->effectList().size()!=7) return 144;
            editor->undoEdit(true);
            editor->editEffect(-1,"lowpass",0,10,0,100);
            editor->editEffect(-1,"highpass",12,10,0,100);
            editor->splitEffect(0,5);
            if (editor->effectList().size()!=11) return 150;
            editor->editEffect(-1,"cutout",50,6,0,100);
            QTest::qWait(200);
            if (!QTest::qWaitFor([&]{return !editor->masking();},30000)) return 145;
            qInfo()<<editor->property("status");
            editor->seek(52);
            if (editor->currentFrame().isNull()) return 146;
            QTemporaryDir folder;
            const auto project=folder.filePath("test.logixel");
            Editor copy;
            if (!folder.isValid() || !editor->saveProject(QUrl::fromLocalFile(project),true) ||
                !copy.loadProject(project) || copy.effectList()!=editor->effectList()) {
                qWarning()<<copy.property("status")<<copy.effectList().size()<<editor->effectList().size();
                for(int i=0;i<qMin(copy.effectList().size(),editor->effectList().size());++i)
                    if (copy.effectList()[i]!=editor->effectList()[i]) qWarning()<<copy.effectList()[i]<<editor->effectList()[i];
                return 151;
            }
            QObject::connect(editor,&Editor::rendered,&app,[&app,editor](bool ok){if(!ok) qWarning()<<editor->property("status");app.exit(ok?0:147);});
            if (!editor->render(QUrl::fromLocalFile(args[3]),true,640,360)) return 148;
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
