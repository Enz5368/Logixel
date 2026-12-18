#include "SoundCatalog.h"
#include <QCoreApplication>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDir>

SoundCatalog::SoundCatalog() {
    connect(&job,&QProcess::finished,this,[this](int code,QProcess::ExitStatus state){
        const auto doc=QJsonDocument::fromJson(job.readAllStandardOutput());
        if (code || state!=QProcess::NormalExit || !doc.isArray())
            failure="Échec de l’analyse des sons. "+QString::fromUtf8(job.readAllStandardError()).right(160);
        else entries=doc.array().toVariantList();
        emit changed();
    });
    connect(&job,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if (e==QProcess::FailedToStart) {failure="Lecteur de médias absent.";emit changed();}
    });
}
SoundCatalog::~SoundCatalog() {
    job.disconnect(this);
    if (running()) {job.kill();job.waitForFinished();}
}
void SoundCatalog::scan(const QUrl &extra) {
    if (running()) return;
    failure.clear();
    const auto app=QCoreApplication::applicationDirPath();
    const auto python=qEnvironmentVariable("LOGIXEL_PYTHON");
    const auto cache=QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QStringList args={"--sounds",QDir(qEnvironmentVariable("LOGIXEL_FFMPEG_BIN",app)).filePath("ffmpeg.exe"),
                      cache+"/sounds-v1.json",qEnvironmentVariable("LOGIXEL_SOUNDS",app+"/asset/sound")};
    if (extra.isLocalFile()) args<<extra.toLocalFile();
    if (!python.isEmpty()) args.prepend(qEnvironmentVariable("LOGIXEL_IMPORT_VISUAL"));
    job.start(python.isEmpty()?app+"/media-reader/media-reader.exe":python,args);
    emit changed();
}
