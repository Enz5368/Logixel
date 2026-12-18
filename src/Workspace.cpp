#include "Editor.h"
#include <QCoreApplication>
#include <QDir>
#include <QDateTime>
#include <cmath>
#include <QStandardPaths>
#include <QFileInfo>

void Editor::scheduleRecovery() {
    if (restoring || !autosaveSeconds || autosave.isActive() ||
        QCoreApplication::arguments().value(1).startsWith("--test")) return;
    autosave.start(std::clamp(autosaveSeconds,1,600)*1000);
}

bool Editor::saveRecovery() {
    if (restoring || !dirty() || !autosaveSeconds) return false;
    if (busy()) {scheduleRecovery();return false;}
    const QDir folder(recoveryFolder().toLocalFile());
    if (!folder.mkpath(".")) {error("Dossier de récupération inaccessible.");return false;}
    if (recoveryFile.isEmpty())
        recoveryFile=folder.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".logixel");
    const auto base=recoveryFile.chopped(8);
    // Rotate only our own snapshots. The last valid main copy survives a failed write.
    if (QFileInfo::exists(recoveryFile)) {
        const auto backup=base+"-"+QString::number(QDateTime::currentMSecsSinceEpoch())+".logixel";
        if (!QFile::copy(recoveryFile,backup)) {error("Copie de récupération impossible.");return false;}
    }
    if (!saveProject(QUrl::fromLocalFile(recoveryFile))) return false;
    const auto previous=folder.entryList({QFileInfo(base).fileName()+"-*.logixel"},QDir::Files,QDir::Name|QDir::Reversed);
    for (int i=4;i<previous.size();++i) QFile::remove(folder.filePath(previous[i]));
    return true;
}

void Editor::setMarker(int frame,QString label) {
    if (busy() || frame<0 || frame>=frames) return;
    checkpoint();
    timelineMarkers.removeIf([frame](const QVariant &v){return v.toMap()["frame"].toInt()==frame;});
    label=label.trimmed().left(80);
    if (!label.isEmpty()) timelineMarkers.append(QVariantMap{{"frame",frame},{"label",label}});
    emit mediaChanged(); emit changed();
}

bool Editor::isLocked(QString id) const {
    for (const auto &l:layers) if (l.id==id) return flag(laneKey(l.lane),"locked");
    return flag(id,"locked");
}

void Editor::refreshSolo() {
    anySolo=false;
    for (const auto &l:layers) if (l.audio && flag(laneKey(l.lane),"solo")) {anySolo=true;return;}
    for (const auto &s:sounds) if (flag(s.id,"solo")) {anySolo=true;return;}
}

bool Editor::audible(const QString &key) const {
    return !flag(key,"mute") && (!anySolo || flag(key,"solo"));
}

void Editor::toggleTrack(QString key,QString field) {
    if (busy() || !QStringList{"mute","solo","hidden","locked"}.contains(field)) return;
    checkpoint();
    auto entry=flags.value(key).toMap();
    entry[field]=!entry.value(field).toBool();
    flags[key]=entry;
    if (frames) showFrame(false);
    emit mediaChanged();emit changed();
}

// Bake only edited samples. Projects reference a durable new WAV, never a temp file.
bool Editor::prepareSound(QString file,int at,double begin,double finish,int tempo,int semitones) {
    if (busy() || !QFileInfo(file).isFile() || begin<0 || finish<=begin ||
        tempo<50 || tempo>200 || qAbs(semitones)>12) return false;
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/Samples");
    if (!dir.mkpath(".")) {error("Dossier des extraits inaccessible.");return false;}
    const auto dest=dir.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".wav");
    const double pitch=std::pow(2.,semitones/12.);
    const auto rate=QString::number(std::sqrt(tempo/100./pitch),'f',8);
    const auto filter=QString("aresample=48000,asetrate=%1,aresample=48000,atempo=%2,atempo=%2")
        .arg(qRound(48000*pitch)).arg(rate);
    soundBake.disconnect(this);
    connect(&soundBake,&QProcess::finished,this,[this,dest,at](int code,QProcess::ExitStatus status){
        if (code || status!=QProcess::NormalExit) {QFile::remove(dest);error("Conversion du son impossible.");}
        else if (!dropSound(dest,at)) error("Insertion de l’extrait impossible.");
        emit changed();
    });
    connect(&soundBake,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if (e==QProcess::FailedToStart) error("FFmpeg introuvable.");
    });
    const auto bin=qEnvironmentVariable("LOGIXEL_FFMPEG_BIN",QCoreApplication::applicationDirPath());
    soundBake.start(QDir(bin).filePath("ffmpeg.exe"),{"-nostdin","-v","error","-ss",QString::number(begin,'f',3),
        "-i",file,"-vn","-af","atrim=duration="+QString::number(finish-begin,'f',3)+","+filter,
        "-c:a","pcm_s16le",dest});
    message="Préparation de l’extrait…";emit changed();return true;
}
