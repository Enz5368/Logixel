#include "Editor.h"
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQuickWindow>

// Called only by --test-workspace. All media and exports are synthetic.
int runWorkspaceTest(QGuiApplication &app,QQuickWindow *window,const QStringList &args) {
    auto *editor=window->findChild<Editor*>("editor");
    const auto url=QUrl::fromLocalFile(args[2]);
    const QDir output(args[3]);
    editor->setProperty("previewPercent",25);
    QEventLoop wait;
    QObject::connect(editor,&Editor::prepared,&wait,[&](bool ok){wait.exit(ok?0:1);});
    if (!editor->importSource(url) || (editor->preparing() && wait.exec())) return 201;
    if (!editor->insertSource(url,0,0) || editor->count()<60) return 202;
    editor->setMarker(12,"Repère");
    editor->audioSettings(true,0,75,8,15);
    const auto id=editor->visualTracks().first().toMap()["id"].toString();
    editor->toggleTrack("v:0","locked");
    editor->splitVisual(0,30);
    if (editor->visualTracks().size()!=1 || editor->eraseClips({id},false)) return 203;
    editor->undoEdit(false);
    if (editor->isLocked(id)) return 204;
    editor->undoEdit(true);
    if (!editor->isLocked(id)) return 205;
    editor->toggleTrack("v:0","locked");
    editor->splitVisual(0,45);
    if (editor->visualTracks().size()!=2) return 206;
    editor->undoEdit(false);
    // Export the exact same timeline twice, once from each preview mode.
    auto exportVideo=[&](Editor &session,const QString &name) {
        QEventLoop done;
        QObject::connect(&session,&Editor::rendered,&done,[&](bool ok){done.exit(ok?0:1);});
        return session.render(QUrl::fromLocalFile(output.filePath(name)),true,640,360) && done.exec()==0;
    };
    if (!exportVideo(*editor,"proxy.mp4")) return 220;
    if (!editor->saveRecovery()) return 207;
    const QDir dir(editor->recoveryFolder().toLocalFile());
    const auto files=dir.entryList({"*.logixel"},QDir::Files,QDir::Time);
    Editor recovered;
    if (files.isEmpty() || !recovered.loadProject(dir.filePath(files.first())) ||
        recovered.visualTracks().isEmpty() || recovered.visualTracks().first().toMap()["fadeOut"].toInt()!=15 || recovered.markers()!=editor->markers() || recovered.visualTracks().first().toMap()["gain"].toInt()!=75) return 208;
    if (!exportVideo(recovered,"original.mp4")) return 221;
    const auto project=output.filePath("session.logixel");
    if (!editor->saveProject(QUrl::fromLocalFile(project)) || editor->dirty()) return 209;
    QFile saved(project);if(!saved.open(QIODevice::ReadOnly))return 210;
    auto legacy=QJsonDocument::fromJson(saved.readAll()).object();
    legacy.remove("markers");legacy.remove("tracks");
    auto visual=legacy["visual"].toArray();
    auto clip=visual.first().toObject();clip.remove("fadeOut");visual[0]=clip;legacy["visual"]=visual;
    QFile old(output.filePath("ancien.logixel"));
    if(!old.open(QIODevice::WriteOnly))return 211;
    old.write(QJsonDocument(legacy).toJson());old.close();
    Editor previous;
    if(!previous.loadProject(old.fileName()) || !previous.markers().isEmpty() || previous.visualTracks().first().toMap()["fadeOut"].toInt()!=8)return 212;
    if(!editor->prepareSound(args[2],30,0.2,1.4,120,2))return 213;
    QElapsedTimer clock;clock.start();
    while(editor->busy() && clock.elapsed()<20000) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents,50);
    if(editor->audioTracks().size()!=1)return 214;
    const auto audio=editor->audioTracks().first().toMap();
    if(qAbs(audio["frames"].toInt()-30)>2)return 215;
    editor->moveSelection({id,audio["id"].toString()},10);
    if(editor->audioTracks().first().toMap()["offset"].toInt()!=40)return 216;
    editor->toggleTrack("v:0","mute");
    window->setProperty("fxPanel",true);window->setProperty("soundPanel",true);
    clock.restart();
    for(int i=0;i<60;++i)editor->seek(i);
    qInfo()<<"60 seeks (ms)"<<clock.elapsed();
    QTimer::singleShot(1500,window,[&app,editor,window,output]{
        if(!window->grabWindow().save(output.filePath("workspace.png"))) {app.exit(217);return;}
        QObject::connect(editor,&Editor::rendered,&app,[&app](bool ok){app.exit(ok?0:218);});
        if(!editor->render(QUrl::fromLocalFile(output.filePath("mix.wav")),true))app.exit(219);
    });
    return app.exec();
}
