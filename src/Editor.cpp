#include "Editor.h"
#include <QDesktopServices>
#include <QStandardPaths>
#include <QSaveFile>
#include <QCryptographicHash>
#include <QImageReader>
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QUuid>
#include <QRegularExpression>
#include <cmath>
#include <algorithm>
#include <array>

// Cache keys include file identity and modification time, never just the name.
static QString cacheImage(const QString &path,const QString &suffix) {
    const QFileInfo f(path);
    const auto key=path+"|"+QString::number(f.size())+"|"+QString::number(f.lastModified().toMSecsSinceEpoch());
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)+"/images-v1");
    if (!dir.mkpath(".")) return {};
    return dir.filePath(QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(),QCryptographicHash::Sha256).toHex())+suffix);
}
static void storeImage(const QString &path,const QImage &image,const char *format) {
    if (path.isEmpty() || image.isNull()) return;
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && image.save(&file,format)) file.commit();
}
static QString tool(const QString &name) {
    return QDir(qEnvironmentVariable("LOGIXEL_FFMPEG_BIN", QCoreApplication::applicationDirPath())).filePath(name + ".exe");
}
static double envelope(int frame,int length,int fade,int out) {
    return std::clamp(std::min(fade?frame/double(fade):1.,out?(length-frame)/double(out):1.),0.,1.);
}
static const QString toneMap = QStringLiteral(
    "zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=709,"
    "tonemap=tonemap=mobius:desat=2,zscale=t=709:m=709:r=limited,format=yuv420p,");
static QImage readLayer(mlt_producer reader,mlt_profile profile,int frameNumber) {
    mlt_producer_seek(reader,frameNumber);
    mlt_frame frame=nullptr;
    if (mlt_service_get_frame(MLT_PRODUCER_SERVICE(reader),&frame,0) || !frame) return {};
    int w=profile->width,h=profile->height;
    mlt_image_format format=mlt_image_rgba;
    uint8_t *bytes=nullptr;
    QImage result;
    if (!mlt_frame_get_image(frame,&bytes,&format,&w,&h,0) && bytes && format==mlt_image_rgba)
        result=QImage(bytes,w,h,w*4,QImage::Format_RGBA8888).copy();
    mlt_frame_close(frame);
    return result;
}
Editor::Editor(QQuickItem *parent) : QQuickPaintedItem(parent) {
    connect(this,&Editor::mediaChanged,this,&Editor::syncEffects);
    connect(this,&Editor::mediaChanged,this,[this]{
        if (restoring) return;
        if (masking()) {
            for (const auto &fx:effects) for (const auto &layer:layers)
                if (maskPath(layer,fx.toMap())==currentMask) return;
            currentMask.clear();
            maskJob.kill();
        } else ensureMasks();
    },Qt::QueuedConnection);
    connect(&maskJob,&QProcess::readyReadStandardOutput,this,[this]{
        while (maskJob.canReadLine()) {
            auto line=maskJob.readLine().trimmed().split('/');
            if (line.size()==2 && line[1].toInt()>0) {
                message=QString("Détourage · %1 / %2 images").arg(line[0].toInt()).arg(line[1].toInt());
                emit changed();
            }
        }
    });
    connect(&maskJob,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if (e==QProcess::FailedToStart) error("Moteur de détourage introuvable.");
    });
    connect(&maskJob,&QProcess::finished,this,[this](int code,QProcess::ExitStatus state){
        if (currentMask.isEmpty()) {
            if (ensureMasks()) {message="Détourage annulé.";emit changed();}
            return;
        }
        int count=QDir(currentMask).entryList({"*.png"},QDir::Files).size();
        if (code || state!=QProcess::NormalExit || !count) {
            error("Détourage interrompu. "+QString::fromUtf8(maskJob.readAllStandardError()).right(200));
            return;
        }
        masksReady[currentMask]=count;
        if (frames && !playing()) showFrame(false);
        if (ensureMasks()) {message="Détourage prêt."; emit changed();}
    });
    connect(this,&Editor::mediaChanged,this,[this]{
        refreshSolo();
        references.clear();
        for (const auto &clip:layers) ++references[clip.original];
        for (const auto &clip:sounds) ++references[clip.path];
        if (library!=publishedLibrary) {
            publishedLibrary=library;
            emit libraryChanged();
        }
    });
    connect(&speech,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status){
        const auto srt=speechWav+".srt";
        QFile::remove(speechWav); speechWav.clear();
        if (code==0 && status==QProcess::NormalExit && importSrt(QUrl::fromLocalFile(srt)))
            message="Sous-titres automatiques ajoutés.";
        else message=cancelled?"Transcription annulée.":"Aucun sous-titre généré.";
        QFile::remove(srt); emit changed();
    });
    connect(&speech,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if (e==QProcess::FailedToStart) {QFile::remove(speechWav); speechWav.clear();error("Moteur de transcription indisponible.");}
    });
    connect(&recorder,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status){
        if (code==0 && status==QProcess::NormalExit && QFile::rename(captureTemp,captureTarget)) {
            const auto url=QUrl::fromLocalFile(captureTarget);
            const bool imported=!busy() && importSource(url);
            if (voicePosition>=0 && imported && placeSource(url,voicePosition))
                message="Voix off ajoutée au montage.";
            else message="Capture enregistrée · "+captureTarget;
        } else {
            message="Capture interrompue : "+QString::fromUtf8(recorder.readAllStandardError()).right(320);
            if (!QFileInfo::exists(captureTarget) && QFileInfo(captureTemp).size()>0) message+=" · "+captureTemp;
            else QFile::remove(captureTemp);
        }
        emit changed();
    });
    connect(&recorder,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if (e==QProcess::FailedToStart) error("Impossible de lancer l’enregistreur.");
    });
    connect(&analysis,&QProcess::finished,this,[this](int code,QProcess::ExitStatus state){
        const auto path=analysisPath;
        const bool succeeded=!code && state==QProcess::NormalExit;
        if (!cancelled && !thumbnailStage && succeeded) {
            inspected=analysis.readAllStandardOutput();
            const auto streams=QJsonDocument::fromJson(inspected).object()["streams"].toArray();
            for (const auto stream:streams) {
                const auto info=stream.toObject();
                if (info["codec_type"].toString()!="video" || info["disposition"].toObject()["attached_pic"].toInt()) continue;
                const auto cached=cacheImage(path,".jpg");
                if (!cached.isEmpty() && !QImage(cached).isNull()) {
                    thumbnailStage=true;thumbnailPath=cached;
                    break;
                }
                thumbnailStage=true;
                message="Création de la miniature…";
                thumbnailPath=proxyDir.filePath(QUuid::createUuid().toString()+".jpg");
                analysis.start(tool("ffmpeg"),{"-nostdin","-v","error","-threads","2","-i",path,
                    "-map","0:V:0","-frames:v","1","-vf","scale=180:100:force_original_aspect_ratio=decrease",
                    "-update","1",thumbnailPath});
                emit changed();
                return;
            }
        }
        analysisPath.clear();
        bool ok=false;
        if (cancelled) message="Import annulé.";
        else if (!succeeded && !thumbnailStage) message="Média illisible · "+QFileInfo(path).fileName();
        else {
            if (thumbnailStage && succeeded) {
                auto image=QImage(thumbnailPath);
                if (!image.isNull()) {
                    const auto cached=cacheImage(path,".jpg");
                    if (thumbnailPath!=cached) storeImage(cached,image,"JPEG");
                    importImage=QUrl::fromLocalFile(thumbnailPath);
                    if (image.convertToFormat(QImage::Format_Grayscale8).save(thumbnailPath+".gray.jpg"))
                        importGray=QUrl::fromLocalFile(thumbnailPath+".gray.jpg");
                }
            }
            ok=readStreams(path,inspected);
        }
        inspected.clear();
        if (!preparing()) {
            cataloguing=false;
            emit changed(); emit prepared(ok);
        }
    });
    connect(&analysis,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if (e!=QProcess::FailedToStart) return;
        analysisPath.clear(); cataloguing=false;
        error("FFprobe indisponible."); emit prepared(false);
    });
    autosave.setSingleShot(true);
    connect(&autosave,&QTimer::timeout,this,&Editor::saveRecovery);
    timer.setInterval(33);
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer,&QTimer::timeout,this,[this] {
        if (pos+1>=end && repeatMonitor) pos=start-1;
        if (pos+1>=end) { stop(); emit changed(); return; }
        ++pos;
        if (!showFrame(true)) stop();
        emit changed();
    });
    connect(&encoder,&QProcess::readyReadStandardError,this,[this] {
        diagnostics=(diagnostics+encoder.readAllStandardError()).right(2000);
    });
    connect(&encoder,&QProcess::readyReadStandardOutput,this,[this] {
        while (encoder.canReadLine()) {
            const auto line=encoder.readLine().trimmed();
            if (pendingDocument && line=="thumbnail=ready") {
                importImage=QUrl::fromLocalFile(temporary+".0.jpg");
                importGray=QUrl::fromLocalFile(temporary+".gray.jpg");
                emit changed();
            }
            if (pendingDocument && line=="motion=1") pendingMotion=true;
            if (pendingDocument && line.startsWith("size=")) {
                const auto dimensions=line.mid(5).split('x');
                if (dimensions.size()==2) {
                    pendingWidth=dimensions[0].toInt();
                    pendingHeight=dimensions[1].toInt();
                }
            }
            if (line.startsWith("speed=")) speed=QString::fromLatin1(line.mid(6)).trimmed();
            if (line.startsWith("pages=")) pendingFrames=line.mid(6).toInt()*150;
            if (line.startsWith("out_time_us=") && busy()) {
                const int length=preparing()?pendingFrames:renderFrames;
                bool valid=false;
                const auto us=line.mid(12).toLongLong(&valid);
                if (!valid || length<=0 || generating) continue;
                progress=std::clamp(us*30.0/(1000000.0*length),0.,.999);
                const QString label=preparing()?"Import":"Export";
                message=label+QString(" · %1 %").arg(int(progress*100));
                emit changed();
            }
        }
    });
    connect(&encoder,&QProcess::finished,this,[this](int code,QProcess::ExitStatus state) {
        finish(code==0 && state==QProcess::NormalExit && !cancelled);
    });
    connect(&encoder,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart) finish(false);
    });
}
Editor::~Editor() {
    stop();
    for (auto job:{&analysis,&hover,&maskJob,&tracker}) {
        job->disconnect(this);
        if (job->state()!=QProcess::NotRunning) {job->kill();job->waitForFinished();}
    }
    speech.disconnect(this);
    if (speech.state()!=QProcess::NotRunning) {speech.kill();speech.waitForFinished();}
    if (recording()) {
        recorder.disconnect(this); recorder.write("q\n");
        if (recorder.waitForFinished(8000) && recorder.exitCode()==0) QFile::rename(captureTemp,captureTarget);
    }
    for (auto *job : findChildren<QProcess*>(QString(),Qt::FindDirectChildrenOnly)) {
        job->disconnect(this);
        if (job->state()!=QProcess::NotRunning) { job->kill(); job->waitForFinished(); }
    }
    for (const auto &sound : sounds) mlt_producer_close(sound.reader);
    for (const auto &layer : layers) { mlt_producer_close(layer.reader); mlt_profile_close(layer.profile); }
    if (soundProfile) mlt_profile_close(soundProfile);
    disconnect(&encoder,nullptr,this,nullptr);
    if (encoder.state()!=QProcess::NotRunning) {encoder.kill(); encoder.waitForFinished();}
    if (!temporary.isEmpty()) QFile::remove(temporary);
    if (producer) mlt_producer_close(producer);
    if (profile) mlt_profile_close(profile);
}
void Editor::paint(QPainter *p) {
    if (picture.isNull()) return;
    QSizeF size=picture.size(); size.scale(boundingRect().size(),Qt::KeepAspectRatio);
    QRectF dest(QPointF(),size); dest.moveCenter(boundingRect().center());
    p->setRenderHint(QPainter::SmoothPixmapTransform); p->drawImage(dest,picture);
}
QString Editor::name() const {return QFileInfo(source).fileName();}
QVariantMap Editor::captureDevices() const {
    QProcess probe;
    probe.start(tool("ffmpeg"),{"-hide_banner","-list_devices","true","-f","dshow","-i","dummy"});
    probe.waitForFinished(4000);
    const auto report=QString::fromUtf8(probe.readAllStandardError());
    QRegularExpression pattern("\"([^\"\\r\\n]+)\" \\((video|audio)\\)");
    auto matches=pattern.globalMatch(report);
    QStringList cameras,mics;
    while (matches.hasNext()) {auto m=matches.next(); (m.captured(2)=="video"?cameras:mics)<<m.captured(1);}
    return {{"cameras",cameras},{"mics",mics}};
}
bool Editor::record(const QString &mode,const QString &camera,const QString &micro,const QUrl &url) {
    if (recording() || busy() || !url.isLocalFile()) return false;
    const bool voice=mode=="Voix off", webcam=mode=="Webcam";
    if ((voice && micro.isEmpty()) || (webcam && camera.isEmpty())) {error("Sélectionnez un périphérique."); return false;}
    voicePosition=voice?pos:-1;
    captureTarget=url.toLocalFile();
    QString suffix=voice?".wav":".mp4";
    if (!captureTarget.endsWith(suffix,Qt::CaseInsensitive)) captureTarget+=suffix;
    if (QFileInfo::exists(captureTarget)) {error("Choisissez un nouveau nom pour la capture.");return false;}
    captureTemp=QFileInfo(captureTarget).dir().filePath(".capture-"+QUuid::createUuid().toString()+suffix);
    QStringList args={"-hide_banner","-loglevel","error"};
    if (webcam) args<<"-f"<<"dshow"<<"-i"<<"video="+camera;
    else if (!voice) args<<"-f"<<"gdigrab"<<"-framerate"<<"30"<<"-i"<<"desktop";
    if (!micro.isEmpty()) args<<"-f"<<"dshow"<<"-i"<<"audio="+micro;
    if (!voice) args<<"-vf"<<"scale=trunc(iw/2)*2:trunc(ih/2)*2"<<"-pix_fmt"<<"yuv420p"<<"-c:v"<<"libopenh264"<<"-b:v"<<"8M";
    args<<"-c:a"<<(voice?"pcm_s16le":"aac")<<captureTemp;
    recorder.start(tool("ffmpeg"),args);
    message="Enregistrement en cours"; emit changed(); return true;
}
void Editor::finishRecording() {
    if (recording()) {recorder.write("q\n"); message="Finalisation de la capture…"; emit changed();}
}
void Editor::error(const QString &text) {
    message=text;
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    if (dir.mkpath(".")) {
        QFile log(dir.filePath("diagnostic.log"));
        if (log.size()>1048576) {QFile::remove(log.fileName()+".1");QFile::copy(log.fileName(),log.fileName()+".1");log.resize(0);}
        if (log.open(QIODevice::Append)) log.write((QDateTime::currentDateTime().toString(Qt::ISODate)+" "+text+"\n").toUtf8());
    }
    emit changed();
}
static bool isDocument(const QString &path) {
    static const auto formats=QString("jpg jpeg png bmp webp tif tiff heic heif avif gif ico pdf ppt pptx pps ppsx odp dng cr2 cr3 nef arw raf rw2").split(' ');
    return formats.contains(QFileInfo(path).suffix().toLower());
}
void Editor::queueSource(const QUrl &url) {
    if (busy() || !url.isLocalFile()) {emit prepared(false);return;}
    const auto path=url.toLocalFile();
    importImage=importGray=QUrl();
    progress=-1; speed.clear(); cancelled=false;
    if (assets.contains(path) || isDocument(path)) {
        const bool ok=importSource(url);
        if (!preparing()) emit prepared(ok);
        return;
    }
    thumbnailStage=false;
    pendingDocument=pendingMotion=false;
    cataloguing=true;
    analysisPath=path;
    message="Analyse · "+QFileInfo(path).fileName();
    analysis.start(tool("ffprobe"),{"-v","error","-show_streams","-of","json",path});
    emit changed();
}
void Editor::hoverPreview(const QUrl &url,int frame) {
    if (busy() || playing() || hover.state()!=QProcess::NotRunning) return;
    const auto a=assets.value(url.toLocalFile());
    if (a.path.isEmpty() || a.soundOnly || a.document) return;
    hover.disconnect(this);
    connect(&hover,&QProcess::finished,this,[this,url,frame](int code){
        const auto data=hover.readAllStandardOutput();
        if (!code && !data.isEmpty())
            emit previewReady(url,frame,QUrl("data:image/jpeg;base64,"+data.toBase64()));
    });
    hover.start(tool("ffmpeg"),{"-nostdin","-v","error","-ss",QString::number(frame/30.0),"-i",a.path,
        "-threads","1","-frames:v","1","-vf","scale=180:100:force_original_aspect_ratio=decrease","-f","mjpeg","pipe:1"});
}
void Editor::openLocal(const QUrl &url,bool folder) {
    if (url.isLocalFile()) QDesktopServices::openUrl(folder?QUrl::fromLocalFile(QFileInfo(url.toLocalFile()).absolutePath()):url);
}
bool Editor::open(const QUrl &url) {
    if (busy()) return false;
    if (!cataloguing) stop();
    const auto path=url.toLocalFile();
    importImage=importGray=QUrl();
    progress=-1; speed.clear();
    pendingDocument = false; pendingMotion=false;
    if (isDocument(path)) {
        pendingDocument = true;
        pendingWidth=1920; pendingHeight=1080;
        pendingAudio = false;
        pendingSource = path;
        pendingFrames = 0;
        temporary = proxyDir.filePath(QUuid::createUuid().toString()+".mp4");
        diagnostics.clear();
        cancelled = false;
        message = "Préparation des images…";
        QStringList args{path, temporary, tool("ffmpeg")};
        const auto python=qEnvironmentVariable("LOGIXEL_PYTHON");
        if (!python.isEmpty()) args.prepend(qEnvironmentVariable("LOGIXEL_IMPORT_VISUAL"));
        encoder.start(python.isEmpty()?QCoreApplication::applicationDirPath()+"/media-reader/media-reader.exe":python,args);
        emit changed();
        return true;
    }
    QProcess probe;
    probe.start(tool("ffprobe"),{"-v","error","-show_streams","-of","json",path});
    if (!probe.waitForFinished(15000) || probe.exitCode()!=0) {
        error("Impossible d’ouvrir ce média."); return false;
    }
    return readStreams(path,probe.readAllStandardOutput());
}
bool Editor::readStreams(const QString &path,const QByteArray &json) {
    const auto streams=QJsonDocument::fromJson(json).object()["streams"].toArray();
    QJsonObject video;
    pendingAudio = false;
    for (const auto stream : streams) {
        const auto info = stream.toObject();
        const auto type = info["codec_type"].toString();
        if (type == "audio") pendingAudio = true;
        if (type == "video" && video.isEmpty() && !info["disposition"].toObject()["attached_pic"].toInt()) video = info;
    }
    if (video.isEmpty()) {
        if (!pendingAudio) { error("Aucune piste lisible dans ce fichier."); return false; }
        return producer && !cataloguing ? addAudio(path) : loadVideo(path,path,1280,720,"Audio",true,true);
    }
    int w=video["width"].toInt(), h=video["height"].toInt();
    for (const auto side:video["side_data_list"].toArray())
        if (std::abs(side.toObject()["rotation"].toInt())%180==90) std::swap(w,h);
    if (w<=0 || h<=0) {error("Dimensions vidéo invalides."); return false;}
    const auto transfer=video["color_transfer"].toString();
    const auto codec=video["codec_name"].toString().toUpper();
    const bool sdr=transfer!="smpte2084" && transfer!="arib-std-b67";
    const int limit=720*std::clamp(previewPercent,25,100)/100;
    if (sdr && (!cataloguing || previewPercent>=100 || std::max(w,h)<=limit)) return loadVideo(path,path,w,h,codec,pendingAudio);
    if (!proxyDir.isValid()) {error("Stockage temporaire indisponible."); return false;}
    pendingSource=path;
    pendingWidth=w; pendingHeight=h; pendingCodec=codec;
    pendingFrames=qRound(video["duration"].toString().toDouble()*30);
    temporary=proxyDir.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".mp4");
    cancelled=false; diagnostics.clear();
    if (sdr) sdrProxies.insert(temporary);
    message="Préparation de l’aperçu vidéo…";
    encoder.start(tool("ffmpeg"),{"-hide_banner","-v","error","-nostdin","-progress","pipe:1",
        "-i",path,"-map","0:v:0","-map","0:a:0?","-vf",
        "fps=30,"+(sdr?QString():toneMap)+QString("scale=%1:%1:force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1").arg(limit),
        "-c:v","libopenh264","-b:v","3M","-c:a","aac","-ar","48000",temporary});
    emit changed(); return true;
}
bool Editor::loadVideo(const QString &path,const QString &original,int w,int h,const QString &codec,
                       bool audio,bool soundOnly,bool document) {
    auto nextProfile=mlt_profile_init("atsc_1080p_30");
    if (!nextProfile) {error("Profil MLT introuvable."); return false;}
    double scale=std::min(1.0,720.0/std::max(w,h));
    nextProfile->width=std::max(2,2*int(w*scale/2));
    nextProfile->height=std::max(2,2*int(h*scale/2));
    nextProfile->display_aspect_num=w; nextProfile->display_aspect_den=h;
    nextProfile->is_explicit=1;
    auto next=mlt_factory_producer(nextProfile,"loader",path.toUtf8().constData());
    if (!next || mlt_producer_get_length(next)<1) {
        if (next) mlt_producer_close(next);
        mlt_profile_close(nextProfile); error("Le moteur vidéo ne peut pas décoder ce fichier."); return false;
    }
    if (cataloguing) {
        QUrl thumb;
        if (document && QFileInfo::exists(path+".0.jpg")) thumb=QUrl::fromLocalFile(path+".0.jpg");
        else if (!soundOnly && !importImage.isEmpty() && path==original) thumb=importImage;
        else if (!soundOnly) {
            const auto file=proxyDir.filePath(QUuid::createUuid().toString()+".jpg");
            if (readLayer(next,nextProfile,0).scaled(160,90,Qt::KeepAspectRatio).save(file)) thumb=QUrl::fromLocalFile(file);
        }
        if (!restoring) {++revision; scheduleRecovery();}
        remember(original,thumb);
        auto item=library.last().toMap();
        item["gray"]=importGray;
        item["motion"]=document && pendingMotion;
        item["kind"]=soundOnly?"Audio":document?"Images":"Vidéos";
        item["date"]=QFileInfo(original).lastModified().toMSecsSinceEpoch();
        item["frames"]=mlt_producer_get_length(next);
        const QString ext=QFileInfo(original).suffix().toLower();
        if (QStringList{"pdf","ppt","pptx","pps","ppsx","odp"}.contains(ext)) {
            QVariantList pages;
            for (int n=0;n<mlt_producer_get_length(next);n+=150) {
                QString file=path+"."+QString::number(n/150)+".jpg";
                if (!QFileInfo::exists(file)) readLayer(next,nextProfile,n).scaled(160,90,Qt::KeepAspectRatio).save(file);
                pages<<QUrl::fromLocalFile(file);
            }
            item["pages"]=pages;
        }
        library.last()=item;
        if (soundOnly) prepareWave(original);
        assets.insert(original,{path,codec,w,h,audio,soundOnly,document,item["pages"].toList()});
        mlt_producer_close(next); mlt_profile_close(nextProfile);
        message="Média ajouté à la bibliothèque.";
        emit mediaChanged(); emit changed(); return true;
    }
    if (producer && !audioOnly) {
        QUrl thumb;
        for (const auto &value:library) {
            const auto asset=value.toMap();
            if (asset["url"].toUrl().toLocalFile()==original) thumb=asset["image"].toUrl();
        }
        if (thumb.isEmpty()) {
            auto firstImage=readLayer(next,nextProfile,0);
            if (firstImage.isNull()) {
                mlt_producer_close(next); mlt_profile_close(nextProfile);
                error("Visuel illisible."); return false;
            }
            auto file=proxyDir.filePath(QUuid::createUuid().toString()+".jpg");
            firstImage.scaled(160,90,Qt::KeepAspectRatio).save(file);
            thumb=QUrl::fromLocalFile(file);
        }
        layers.append({path,QFileInfo(original).fileName(),nextProfile,next,mlt_producer_get_length(next),pos,audio,thumb});
        layers.last().original=original;
        layers.last().lane=layers.size()>1?layers[layers.size()-2].lane+1:0;
        if (audio) prepareWave(original);
        remember(original,thumb);
        updateDuration(); showFrame(false);
        message="Visuel ajouté à la tête de lecture.";
        emit mediaChanged(); emit changed(); return true;
    }
    if (audioOnly && !addAudio(source)) {
        mlt_producer_close(next); mlt_profile_close(nextProfile); return false;
    }
    if (producer) mlt_producer_close(producer);
    if (profile) mlt_profile_close(profile);
    producer=next; profile=nextProfile; frames=mlt_producer_get_length(producer);
    baseFrames=frames;
    if (!proxy.isEmpty()) QFile::remove(proxy);
    hdr=path!=original && !document && !sdrProxies.contains(path);
    proxy=path!=original?path:QString();
    exportSource=document?path:original;
    linkedAudio=audio;
    audioOnly=soundOnly;
    if (audio) prepareWave(original);
    source=original; pos=start=0; end=frames;
    boundaries = {0};
    ranges = {{0, frames}};
    selected = 0;
    updateDuration();
    emit segmentsChanged();
    detail=QString("%1 × %2   ·   %3").arg(w).arg(h).arg(codec);
    if (hdr) detail+=" · HDR";
    message=hdr ? "Aperçu et export en SDR · Rec. 709" : "Média prêt";
    picture={}; const bool ok=showFrame(false);
    thumbnail = QUrl();
    if (ok && !audioOnly) {
        auto file = proxyDir.filePath(QUuid::createUuid().toString()+".jpg");
        if (picture.scaled(160,90,Qt::KeepAspectRatio,Qt::SmoothTransformation).save(file))
            thumbnail=QUrl::fromLocalFile(file);
    }
    if (ok) remember(original,thumbnail);
    emit mediaChanged(); emit changed(); return ok;
}
void Editor::remember(const QString &path,const QUrl &image) {
    const auto url=QUrl::fromLocalFile(path);
    for (const auto &item : library) if (item.toMap().value("url").toUrl()==url) return;
    library << QVariantMap{{"url",url},{"name",QFileInfo(path).fileName()},{"image",image}};
}
bool Editor::audition(const QString &path) {
    stop();
    if (producer) {mlt_producer_close(producer); producer=nullptr;}
    audioOnly=false;
    if (!loadVideo(path,path,1280,720,"Audio",true,true)) return false;
    toggle();
    return true;
}
bool Editor::dropSound(const QString &input,int at) {
    const auto path=QDir::fromNativeSeparators(input);
    if (busy() || at<0 || !QFileInfo(path).isFile()) return false;
    auto url=QUrl::fromLocalFile(path);
    if (!assets.contains(path)) {
        cataloguing=true;
        const bool ok=loadVideo(path,path,1280,720,"Audio",true,true);
        cataloguing=false;
        if (!ok) return false;
    } else if (!importSource(url)) return false;
    return insertSource(url,at,0);
}

bool Editor::importSource(const QUrl &url) {
    if (busy()) return false;
    if (removedMedia.contains(url.toLocalFile())) {
        library.append(removedMedia.take(url.toLocalFile()));
        for (auto *history:{&past,&future})
            history->removeIf([&](const QJsonObject &entry){return entry["removedMedia"].toString()==url.toLocalFile();});
        ++revision;
        emit mediaChanged(); emit changed();
        return true;
    }
    if (assets.contains(url.toLocalFile())) return true;
    cataloguing=true;
    const bool ok=open(url);
    if (!preparing()) cataloguing=false;
    return ok;
}
bool Editor::placeSource(const QUrl &url,int frame) {
    const QString original=url.toLocalFile();
    if (!restoring && !QFileInfo::exists(original)) {error("Fichier déplacé. Utilisez Retrouver dans la bibliothèque.");return false;}
    if (busy() || removedMedia.contains(original) || !assets.contains(original)) return false;
    const auto a=assets.value(original);
    checkpoint();
    if (!ensureCanvas()) return false;
    stop(); pos=std::max(0,frame);
    if (a.soundOnly) return addAudio(original);
    return loadVideo(a.path,original,a.w,a.h,a.codec,a.audio,false,a.document);
}
bool Editor::ensureCanvas() {
    if (!producer) {
        profile=mlt_profile_init("atsc_1080p_30");
        if (!profile) return false;
        profile->width=720; profile->height=406;
        producer=mlt_factory_producer(profile,"color","#000000");
        if (!producer) {mlt_profile_close(profile); profile=nullptr; return false;}
        boundaries={0}; ranges={{0,0}};
        detail="Montage multipiste";
    }
    return true;
}
QVariantList Editor::audioTracks() const {
    QVariantList tracks;
    for (const auto &s : sounds)
        tracks << QVariantMap{{"id",s.id},{"gain",s.gain},{"waveError",failedWaves.contains(s.path)},{"silent",silentSources.contains(s.path)},{"fade",s.fade},{"fadeOut",s.fadeOut},{"in",s.in},{"sourceFrames",mlt_producer_get_length(s.reader)},{"name",QFileInfo(s.path).fileName()},{"frames",s.length},{"offset",s.offset},{"wave",waves.value(s.path)}};
    return tracks;
}
QVariantList Editor::visualTracks() const {
    QVariantList tracks;
    for (const auto &l : layers)
        tracks << QVariantMap{{"id",l.id},{"url",QUrl::fromLocalFile(l.original)},{"gain",l.gain},{"fade",l.fade},{"fadeOut",l.fadeOut},{"name",l.name},{"frames",l.length},{"offset",l.offset},{"thumb",l.thumb},{"audio",l.audio},
                              {"waveError",failedWaves.contains(l.original)},{"silent",silentSources.contains(l.original)},{"wave",waves.value(l.original)},{"in",l.in},{"sourceFrames",mlt_producer_get_length(l.reader)},{"aspect",double(l.profile->width)/l.profile->height},
                              {"x",l.x},{"y",l.y},{"size",l.size},{"rotation",l.rotation},{"opacity",l.opacity},{"crop",l.crop},{"lane",l.lane}};
    return tracks;
}
void Editor::moveTrack(bool visual,int index,int frame) {
    if (!restoring && index>=0 && (visual ? index<layers.size() && flag(laneKey(layers[index].lane),"locked") : index<sounds.size() && flag(sounds[index].id,"locked"))) return;
    if (busy() || index<0 || index>=(visual?layers.size():sounds.size())) return;
    stop();
    checkpoint();
    (visual?layers[index].offset:sounds[index].offset)=std::max(frame,0);
    updateDuration();
    showFrame(false); emit mediaChanged(); emit changed();
}
void Editor::updateDuration() {
    int total=baseFrames;
    for (const auto &s : sounds) total=std::max(total,s.offset+s.length);
    for (const auto &l : layers) total=std::max(total,l.offset+l.length);
    for (const auto &c:captions) {auto m=c.toMap(); total=std::max(total,m["at"].toInt()+m["length"].toInt());}
    if (ranges.isEmpty() || frames==total) return;
    // Keep explicit cuts selectable if their supporting overlay is shortened.
    if (baseFrames || boundaries.size()>1) total=std::max(total,boundaries.last()+1);
    auto &last=ranges.last();
    if (last.second==frames || last.second>total) last.second=total;
    last.first=std::max(0,std::min(last.first,last.second-1));
    frames=total; pos=std::max(0,std::min(pos,frames-1));
    start=ranges[selected].first; end=ranges[selected].second;
    emit segmentsChanged();
}
void Editor::splitVisual(int index,int frame) {
    if (!restoring && index>=0 && (index<layers.size() && flag(laneKey(layers[index].lane),"locked"))) return;
    if (busy() || index<0 || index>=layers.size()) return;
    auto right=layers[index];
    int distance=frame-right.offset;
    if (distance<=0 || distance>=right.length) return;
    right.profile=mlt_profile_clone(right.profile);
    if (!right.profile) return;
    right.reader=mlt_factory_producer(right.profile,"loader",right.path.toUtf8().constData());
    if (!right.reader) {mlt_profile_close(right.profile); return;}
    right.id=QUuid::createUuid().toString();
    right.in+=distance; right.length-=distance; right.offset=frame;
    checkpoint();
    divideAttachments(layers[index].id,right.id,frame);
    layers[index].length=distance;
    right.fade=0;
    layers[index].fadeOut=0;
    layers.insert(index+1,right);
    seek(frame); emit mediaChanged();
}
void Editor::splitAudio(int index,int frame) {
    if (!restoring && index>=0 && (index<sounds.size() && flag(sounds[index].id,"locked"))) return;
    if (busy() || index<0 || index>=sounds.size()) return;
    auto right=sounds[index];
    const int distance=frame-right.offset;
    if (distance<=0 || distance>=right.length) return;
    right.reader=mlt_factory_producer(soundProfile,"loader",right.path.toUtf8().constData());
    if (!right.reader) return;
    checkpoint(); stop();
    right.id=QUuid::createUuid().toString();
    right.offset=frame; right.in+=distance; right.length-=distance;
    divideAttachments(sounds[index].id,right.id,frame);
    sounds[index].length=distance;
    right.fade=0;
    sounds[index].fadeOut=0;
    if (flags.contains(sounds[index].id)) flags[right.id]=flags.value(sounds[index].id);
    sounds.insert(index+1,right);
    seek(frame); emit mediaChanged();
}

void Editor::moveSelection(const QStringList &ids,int delta) {
    for (const auto &id:ids) if (isLocked(id)) {error("Piste verrouillée.");return;}
    if (busy() || !delta || ids.isEmpty()) return;
    int first=INT_MAX, last=0;
    auto bounds=[&](const auto &clips) {
        for (const auto &c:clips) if (ids.contains(c.id)) {
            first=std::min(first,c.offset); last=std::max(last,c.offset+c.length);
        }
    };
    bounds(layers); bounds(sounds);
    if (first==INT_MAX) return;
    delta=std::clamp(delta,-first,INT_MAX-last);
    if (!delta) return;
    // Keep an unselected clip on the same visual track intact.
    for (const auto &c:layers) if (ids.contains(c.id))
        for (const auto &other:layers) if (c.lane==other.lane && !ids.contains(other.id)
            && c.offset+delta<other.offset+other.length && other.offset<c.offset+delta+c.length) {
            error("La sélection chevauche un clip sur cette piste."); return;
        }
    checkpoint(); stop();
    for (auto &c:layers) if (ids.contains(c.id)) c.offset+=delta;
    for (auto &c:sounds) if (ids.contains(c.id)) c.offset+=delta;
    updateDuration(); showFrame(false); emit mediaChanged(); emit changed();
}
void Editor::removeVisual(int index) {
    if (!restoring && index>=0 && (index<layers.size() && flag(laneKey(layers[index].lane),"locked"))) return;
    if (busy() || index<0 || index>=layers.size()) return;
    stop();
    checkpoint();
    const auto l=layers.takeAt(index);
    mlt_producer_close(l.reader); mlt_profile_close(l.profile);
    updateDuration();
    showFrame(false); emit mediaChanged(); emit changed();
}
void Editor::splitPreview() {
    for (int i=layers.size()-1;i>=0;--i) {
        const auto &l=layers[i];
        if (pos>=l.offset && pos<l.offset+l.length) {splitVisual(i,pos); return;}
    }
    if (pos<baseFrames) splitAt(pos);
}
void Editor::adjustTrack(bool visual,int index,int percentage) {
    if (!restoring && index>=0 && (visual ? index<layers.size() && flag(laneKey(layers[index].lane),"locked") : index<sounds.size() && flag(sounds[index].id,"locked"))) return;
    if (busy() || index<0 || index>=(visual?layers.size():sounds.size())) return;
    checkpoint();
    if (visual) layers[index].size=std::clamp(percentage,10,100);
    else sounds[index].gain=std::clamp(percentage,0,200);
    showFrame(false); emit changed();
}
bool Editor::addAudio(const QString &path) {
    if (!soundProfile) soundProfile=mlt_profile_init("atsc_1080p_30");
    if (!soundProfile) { error("Profil audio indisponible."); return false; }
    auto reader=mlt_factory_producer(soundProfile,"loader",path.toUtf8().constData());
    if (!reader || mlt_producer_get_length(reader)<1) {
        if (reader) mlt_producer_close(reader);
        error("Piste audio illisible."); return false;
    }
    sounds.append({path,reader,mlt_producer_get_length(reader),audioOnly && path==source ? 0 : pos});
    remember(path,QUrl());
    updateDuration();
    prepareWave(path);
    message="Piste audio indépendante ajoutée.";
    emit mediaChanged(); emit changed(); return true;
}
void Editor::removeAudio(int index) {
    if (!restoring && index>=0 && (index<sounds.size() && flag(sounds[index].id,"locked"))) return;
    if (busy() || index<0 || index>=sounds.size()) return;
    checkpoint();
    stop();
    mlt_producer_close(sounds.takeAt(index).reader);
    updateDuration();
    emit mediaChanged(); emit changed();
}
void Editor::prepareWave(const QString &path) {
    if (waves.contains(path) || pendingWaves.contains(path)) return;
    const auto cached=cacheImage(path,".png");
    const QImage wave(cached);
    if (!wave.isNull()) {
        if (wave.text("silent")=="1") silentSources.insert(path);
        waves.insert(path,QUrl::fromLocalFile(cached));
        for (auto &v:library) {
            auto m=v.toMap();
            if (m["url"].toUrl().toLocalFile()==path && m["kind"]=="Audio") {m["wave"]=waves[path];v=m;}
        }
        return;
    }
    pendingWaves.insert(path);
    queuedWaves.append(path);
    startWave();
}
void Editor::startWave() {
    if (queuedWaves.isEmpty() || runningWaves>=2) return;
    const auto path=queuedWaves.takeFirst();
    ++runningWaves;
    failedWaves.remove(path);
    const auto png=proxyDir.filePath(QUuid::createUuid().toString()+".png");
    auto *job=new QProcess(this);
    connect(job,&QProcess::finished,this,[this,job,path,png](int code,QProcess::ExitStatus status) {
        pendingWaves.remove(path);
        if (code==0 && status==QProcess::NormalExit) {
            if (job->readAllStandardError().contains("Peak level dB: -inf"))
                silentSources.insert(path);
            QImage wave(png);
            if (!wave.isNull()) {
                wave.setText("silent",silentSources.contains(path)?"1":"0");
                storeImage(cacheImage(path,".png"),wave,"PNG");
            }
            waves.insert(path,QUrl::fromLocalFile(png));
            for (auto &value:library) {
                auto item=value.toMap();
                if (item["url"].toUrl().toLocalFile()==path && item["kind"]=="Audio") {
                    item["wave"]=waves[path];
                    value=item;
                }
            }
        } else failedWaves.insert(path);
        --runningWaves;
        startWave();
        emit mediaChanged();
        job->deleteLater();
    });
    connect(job,&QProcess::errorOccurred,this,[this,job,path](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart) {
            pendingWaves.remove(path); failedWaves.insert(path);
            --runningWaves; job->deleteLater();
            QTimer::singleShot(0,this,&Editor::startWave);
            emit mediaChanged();
        }
    });
    job->start(tool("ffmpeg"),{"-nostdin","-hide_banner","-nostats","-loglevel","info","-i",path,"-filter_complex",
        "[0:a:0]astats=measure_perchannel=none:measure_overall=Peak_level,"
        "aformat=sample_rates=4000:channel_layouts=mono,showwavespic=s=2400x64:colors=white:scale=sqrt[wave]",
        "-map","[wave]","-frames:v","1","-update","1",png});
}
bool Editor::showFrame(bool sound) {
    if (!producer) return false;
    mlt_producer_seek(producer,std::max(0,std::min(pos,baseFrames-1)));
    mlt_frame frame=nullptr;
    if (mlt_service_get_frame(MLT_PRODUCER_SERVICE(producer),&frame,0) || !frame) return false;
    int w=profile->width,h=profile->height;
    mlt_image_format format=mlt_image_rgba;
    uint8_t *bytes=nullptr;
    const bool ok=audioOnly || (!mlt_frame_get_image(frame,&bytes,&format,&w,&h,0) && bytes && format==mlt_image_rgba);
    if (audioOnly) picture={};
    else if (ok) picture=QImage(bytes,w,h,w*4,QImage::Format_RGBA8888).copy();
    else message="Image indisponible.";
    if (pos>=baseFrames && !picture.isNull()) picture.fill(Qt::black);
    if (!picture.isNull()) {
        for (const auto &l : layers) {
            const int local=pos-l.offset;
            if (local<0 || local>=l.length || flag(laneKey(l.lane),"hidden")) continue;
            const int frameIndex=l.fixedFrame>=0?l.fixedFrame:std::min(local+l.in,mlt_producer_get_length(l.reader)-1);
            QImage image;
            if (sound && l.fixedFrame<0) image=readLayer(l.reader,l.profile,frameIndex);
            else {
                const auto key=l.path+"#"+QString::number(frameIndex);
                if (auto cached=pausedFrames.object(key)) image=*cached;
                else {
                    image=readLayer(l.reader,l.profile,frameIndex);
                    if (!image.isNull()) pausedFrames.insert(key,new QImage(image),int(image.sizeInBytes()/1024)+1);
                }
            }
            applyVisual(image,l);
            int dx=image.width()*l.crop/200,dy=image.height()*l.crop/200;
            QRect sourceRect=image.rect().adjusted(dx,dy,-dx,-dy);
            QSize targetSize=sourceRect.size().scaled(picture.size()* (l.size/100.0),Qt::KeepAspectRatio);
            QPainter painter(&picture);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.translate(picture.width()*l.x,picture.height()*l.y); painter.rotate(l.rotation);
            painter.setOpacity(l.opacity/100.*envelope(local,l.length,l.fade,l.fadeOut));
            painter.drawImage(QRect(-targetSize.width()/2,-targetSize.height()/2,targetSize.width(),targetSize.height()),image,sourceRect);
        }
    }
    if (!picture.isNull() && !captions.isEmpty()) {
        QPainter painter(&picture);
        for (auto v:captions) {
            auto c=v.toMap(); int local=pos-c["at"].toInt();
            if (local>=0 && local<c["length"].toInt())
                painter.drawImage(picture.rect(),captionImages.value(captionFile(c)));
        }
    }
    if (sound && device) sendAudio(frame);
    mlt_frame_close(frame); update(); return ok;
}
void Editor::sendAudio(mlt_frame frame) {
    while (!packets.empty() && (packets.front().header.dwFlags & WHDR_DONE)) {
        waveOutUnprepareHeader(device,&packets.front().header,sizeof(WAVEHDR)); packets.pop_front();
    }
    if (packets.size()>8) return;
    std::array<int,3200> mix{};
    const auto mixFrame = [&](mlt_frame input,int gain=100,const QString &owner={}) {
        int hz=48000, channels=2, samples=1600;
        mlt_audio_format fmt=mlt_audio_s16; void *data=nullptr;
        if (mlt_frame_get_audio(input,&data,&fmt,&hz,&channels,&samples) || !data ||
            hz!=48000 || channels!=2 || fmt!=mlt_audio_s16) return;
        const auto pcm=static_cast<const qint16*>(data);
        std::array<int,3200> channel{};
        for (int i=0;i<2*std::min(samples,1600);++i) channel[i]=pcm[i]*gain/100;
        if (!owner.isEmpty()) applySound(channel,owner);
        for (size_t i=0;i<mix.size();++i) mix[i]+=channel[i];
    };
    if (linkedAudio && pos<baseFrames) mixFrame(frame,monitorGain);
    auto mixReader=[&](const QString &owner,mlt_producer reader,int length,int offset,int in=0,int gain=100) {
        if (pos<offset || pos-offset>=length) return;
        mlt_producer_seek(reader,pos-offset+in);
        mlt_frame input=nullptr;
        if (!mlt_service_get_frame(MLT_PRODUCER_SERVICE(reader),&input,0) && input) {
            mixFrame(input,gain,owner); mlt_frame_close(input);
        }
    };
    for (const auto &s : sounds) if (audible(s.id)) mixReader(s.id,s.reader,s.length,s.offset,s.in,qRound(s.gain*envelope(pos-s.offset,s.length,s.fade,s.fadeOut)));
    for (const auto &l : layers) if (l.audio && audible(laneKey(l.lane))) mixReader(l.id,l.reader,l.length,l.offset,l.in,qRound(l.gain*envelope(pos-l.offset,l.length,l.fade,l.fadeOut)));
    applySound(mix);
    auto &chunk=packets.emplace_back();
    chunk.bytes.resize(6400);
    auto output=reinterpret_cast<qint16*>(chunk.bytes.data());
    for (size_t i=0;i<mix.size();++i) output[i]=std::clamp(mix[i],-32768,32767);
    chunk.header.lpData=chunk.bytes.data(); chunk.header.dwBufferLength=chunk.bytes.size();
    if (waveOutPrepareHeader(device,&chunk.header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR) {packets.pop_back(); return;}
    if (waveOutWrite(device,&chunk.header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR) {
        waveOutUnprepareHeader(device,&chunk.header,sizeof(WAVEHDR)); packets.pop_back();
        return;
    }
    leftPeak=rightPeak=0.;
    for (size_t sample=0;sample<mix.size();sample+=2) {
        leftPeak=std::max(leftPeak,std::abs(mix[sample]/32768.));
        rightPeak=std::max(rightPeak,std::abs(mix[sample+1]/32768.));
    }
    const int peak=std::min(32768,qRound(std::max(leftPeak,rightPeak)*32768));
    level=peak/32768.;
#ifdef LOGIXEL_UI_TESTS
    emit audioSubmitted(peak);
#endif
}
void Editor::stop() {
    leftPeak=rightPeak=level=0;
    timer.stop();
    if (device) {
        waveOutReset(device);
        for(auto &chunk:packets) waveOutUnprepareHeader(device,&chunk.header,sizeof(WAVEHDR));
        packets.clear(); waveOutClose(device); device=nullptr;
    }
}
void Editor::seek(int frame) {
    if (!producer) return;
    stop(); pos=std::clamp(frame,0,frames-1); showFrame(false); emit changed();
}
void Editor::toggle() {
    if (!producer) return;
    if (playing()) stop();
    else {
        if (pos<start || pos>=end-1) pos=start;
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        if(waveOutOpen(&device,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR)
            message="Sortie audio indisponible.";
        showFrame(true); timer.start();
    }
    emit changed();
}
void Editor::mark(bool entry) {
    if (!producer || busy()) return;
    if (pos < boundaries[selected] || pos >= boundaries.value(selected + 1, frames)) {
        error("Choisissez une image dans le segment actif.");
        return;
    }
    if (entry && pos<end) start=pos;
    else if (!entry && pos>=start) end=pos+1;
    else {error("Le point de sortie doit suivre le point d’entrée."); return;}
    ranges[selected] = {start, end};
    emit changed();
}
void Editor::selectAt(int frame) {
    if (!producer || busy() || frame < 0 || frame >= frames) return;
    selected = std::upper_bound(boundaries.cbegin(), boundaries.cend(), frame) - boundaries.cbegin() - 1;
    start = ranges[selected].first;
    end = ranges[selected].second;
    seek(frame);
}

void Editor::splitAt(int frame) {
    if (!producer || busy() || frame < 0 || frame >= frames) return;
    selectAt(frame);
    if (frame <= start || frame >= end) {
        error("Pour scinder, choisissez une image à l’intérieur de la sélection.");
        return;
    }
    ranges[selected].second = frame;
    ++selected;
    ranges.insert(selected, {frame, end});
    boundaries.insert(selected, frame);
    start = frame;
    message = "Coupe créée. Cliquez sur un segment pour le sélectionner.";
    emit segmentsChanged();
    emit changed();
}
bool Editor::render(const QUrl &destination,bool full,int width,int height,int fps,int mbps,bool hdrOutput) {
    if (!producer || busy()) return false;
    stop();
    target=destination.toLocalFile();
    const bool gif=target.endsWith(".gif",Qt::CaseInsensitive);
    const bool wav=target.endsWith(".wav",Qt::CaseInsensitive);
    if (!wav && !ensureMasks()) {error("Attendez la fin du détourage avant l’export.");return false;}
    if(!gif && !wav && !target.endsWith(".mp4",Qt::CaseInsensitive)) target+=".mp4";
    if (width<0 || height<0 || width>4096 || height>4096 || width%2 || height%2 || fps<1 || fps>60 || mbps<1 || mbps>100) {
        error("Dimensions, cadence ou débit incorrects."); return false;
    }
    if(QFileInfo::exists(target)) {error("Choisissez un nouveau nom pour l’export."); return false;}
    temporary=QFileInfo(target).dir().filePath(".logixel-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+"."+QFileInfo(target).suffix());
    cancelled=false; diagnostics.clear(); message="Export en cours…";
    const int start=full?0:this->start;
    const int end=full?frames:this->end;
    progress=-1; speed.clear();
    renderFrames=end-start;
    const QString seekTime=QString::number(start/30.0,'f',8);
    QStringList args={"-hide_banner","-v","error","-nostdin","-progress","pipe:1"};
    if (!exportSource.isEmpty()) args << "-ss" << seekTime << "-i" << exportSource;
    QStringList inputs,filters,audioFilters;
    if (linkedAudio && start<baseFrames) inputs << "0:a:0";
    int inputIndex=exportSource.isEmpty()?0:1;
    auto addInput=[&](const QString &path,int offset,int in=0,int duration=-1) {
        int skip=std::max(0,start-offset);
        args << "-ss" << QString::number((skip+in)/30.0,'f',8);
        if (duration>0) args << "-t" << QString::number((duration-skip)/30.0,'f',8);
        args << "-i" << path;
        return inputIndex++;
    };
    auto addSound=[&](const QString &owner,int index,int offset,int gain=100,int fade=0,int length=0,int fadeOut=0) {
        QString label=QString::number(index)+":a:0";
        if (fade || fadeOut) {
            const int skip=std::max(0,start-offset);
            QString out="fade"+QString::number(index);
            const auto entrance=fade?QString("(t*30+%1)/%2").arg(skip).arg(fade):QString("1");
            const auto exit=fadeOut?QString("(%1-t*30)/%2").arg(length-skip).arg(fadeOut):QString("1");
            audioFilters<<QString("[%1]volume='min(1,max(0,min(%2,%3)))':eval=frame[%4]").arg(label,entrance,exit,out);
            label=out;
        }
        const auto chain=soundEffects(std::max(offset,start),owner);
        if (!chain.isEmpty()) {
            const auto mapped="soundfx"+QString::number(index);
            audioFilters<<"["+label+"]anull"+chain+"["+mapped+"]";
            label=mapped;
        }
        if (offset>start || gain!=100) {
            QString delayed="delay"+QString::number(index);
            audioFilters << QString("[%1]volume=%4,aresample=48000,adelay=%2S:all=1[%3]").arg(label).arg(qint64(std::max(0,offset-start))*1600).arg(delayed).arg(gain/100.0);
            label=delayed;
        }
        inputs << label;
    };
    for (const auto &s : sounds)
        if (audible(s.id) && s.offset<end && s.offset+s.length>start) addSound(s.id,addInput(s.path,s.offset,s.in,s.length),s.offset,s.gain,s.fade,s.length,s.fadeOut);
    QString videoMap="0:v:0";
    if (audioOnly || start>=baseFrames) {
        args << "-f" << "lavfi" << "-i" << QString("color=black:s=%1x%2:r=30:d=%3").arg(profile->width).arg(profile->height).arg((end-start+1)/30.0,0,'f',8);
        videoMap=QString::number(inputIndex++)+":v:0";
    }
    const double ratio=double(profile->display_aspect_num)/profile->display_aspect_den;
    const int boxW=width?width:(ratio>=1?1920:1080), boxH=height?height:(ratio>=1?1080:1920);
    const int w=std::max(2,2*int(std::min(double(boxW),boxH*ratio)/2));
    const int h=std::max(2,2*int(std::min(double(boxH),boxW/ratio)/2));
    QString scale=QString("scale=%1:%2:force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1").arg(w).arg(h);
    hdrOutput=hdrOutput && !gif && !wav;
    // Convert each layer into the same PQ working space before compositing.
    auto colour=[&](bool highRange) -> QString {
        if (!hdrOutput) return highRange?toneMap:QString();
        const QString defaults=highRange?"":"pin=709:tin=709:min=709:";
        return "zscale="+defaults+"p=2020:t=smpte2084:m=2020_ncl:r=limited:npl=100,format=yuv420p10le,";
    };
    filters << "["+videoMap+"]fps=30,"+colour(hdr && start<baseFrames)+scale+",tpad=stop_mode=add:stop_duration="+QString::number(std::max(0,end-baseFrames)/30.0,'f',8)+"[base]";
    QString composite="base";
    for (const auto &l : layers) {
        if (l.offset>=end || l.offset+l.length<=start) continue;
        if (flag(laneKey(l.lane),"hidden")) {
            if (l.audio && audible(laneKey(l.lane)))
                addSound(l.id,addInput(l.original,l.offset,l.in,l.length),l.offset,l.gain,l.fade,l.length,l.fadeOut);
            continue;
        }
        const int sourceFrames=l.fixedFrame>=0?l.fixedFrame+1:mlt_producer_get_length(l.reader);
        const int sourceStart=l.fixedFrame>=0?l.fixedFrame:std::min(sourceFrames-1,l.in+std::max(0,start-l.offset));
        const int idx=inputIndex++;
        const int duration=std::min(end,l.offset+l.length)-std::max(start,l.offset);
        const bool useOriginal=l.original!=l.path && !assets.value(l.original).document;
        const bool hdrLayer=useOriginal && !sdrProxies.contains(l.path);
        args << "-ss" << QString::number(sourceStart/30.,'f',8) << "-t" << QString::number((l.fixedFrame>=0?1:duration)/30.,'f',8) << "-i" << (useOriginal?l.original:l.path);
        const int delay=std::max(0,l.offset-start);
        const QString layerScale=QString("scale=%1:%2:force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1")
            .arg(std::max(2,2*(w*l.size/200))).arg(std::max(2,2*(h*l.size/200)));
        QString geometry=colour(hdrLayer);
        const auto fx=wav?QString():videoEffects(l,std::max(start,l.offset),duration,args,filters,inputIndex);
        if (!fx.isEmpty()) geometry+=QString("tpad=stop_mode=clone:stop=%1,trim=end_frame=%1,").arg(duration)+fx;
        if (l.crop) geometry+=QString("crop=iw*%1:ih*%1,").arg(1.-l.crop/100.);
        geometry+=layerScale;
        if (l.rotation || l.opacity!=100) {
            geometry+=QString(hdrOutput?",format=gbrap16le,colorchannelmixer=aa=%1":",format=rgba,colorchannelmixer=aa=%1").arg(l.opacity/100.);
            if (l.rotation) geometry+=QString(",rotate=%1*PI/180:ow=rotw(%1*PI/180):oh=roth(%1*PI/180):c=none").arg(l.rotation);
        }
        QString fadeFilter;
        if (l.fade || l.fadeOut) {
            fadeFilter=QString("format=rgba,setpts=PTS-STARTPTS+%1/TB,").arg(std::max(0,start-l.offset)/30.);
            if (l.fade) fadeFilter+=QString("fade=t=in:st=0:d=%1:alpha=1,").arg(l.fade/30.);
            if (l.fadeOut) fadeFilter+=QString("fade=t=out:st=%1:d=%2:alpha=1,").arg((l.length-l.fadeOut)/30.).arg(l.fadeOut/30.);
        }
        filters << QString("[%1:v:0]fps=30,%2,tpad=stop_mode=clone:stop_duration=%4,trim=end_frame=%5,%6setpts=PTS-STARTPTS+%3/(30*TB)[layer%1]").arg(idx).arg(geometry).arg(delay).arg(std::max(0,duration-sourceFrames+sourceStart)/30.,0,'f',8).arg(duration).arg(fadeFilter);
        QString next="comp"+QString::number(idx);
        filters << QString("[%1][layer%2]overlay=x=W*%5-w/2:y=H*%6-h/2:eof_action=pass:enable='gte(n,%3)'[%4]").arg(composite).arg(idx).arg(delay).arg(next).arg(l.x).arg(l.y);
        composite=next;
        if (l.audio && audible(laneKey(l.lane))) addSound(l.id,idx,l.offset,l.gain,l.fade,l.length,l.fadeOut);
    }
    if (!wav) for (auto v:captions) {
        auto c=v.toMap(); int at=c["at"].toInt(),limit=at+c["length"].toInt();
        if (at>=end || limit<=start) continue;
        int idx=inputIndex++;
        args << "-i" << captionFile(c);
        filters << QString("[%1:v]scale=%2:%3,format=rgba[text%1]").arg(idx).arg(w).arg(h);
        QString next="title"+QString::number(idx);
        filters << QString("[%1][text%2]overlay=enable='between(n,%3,%4)'[%5]").arg(composite).arg(idx).arg(std::max(0,at-start)).arg(limit-start-1).arg(next);
        composite=next;
    }
    if (hdrOutput) {
        for (auto &filter:filters) filter.replace("overlay=","overlay=format=yuv420p10:");
    }
    if (wav) filters.clear();
    else if (width && height) {
        filters << QString("[%1]scale=%2:%3:force_original_aspect_ratio=decrease:force_divisible_by=2,pad=%2:%3:(ow-iw)/2:(oh-ih)/2,setsar=1[out]").arg(composite).arg(width).arg(height);
        composite="out";
    }
    if (!gif && !inputs.isEmpty()) {
        filters << audioFilters << "["+inputs.join("][")+"]amix=inputs="+QString::number(inputs.size())+":normalize=0,apad=whole_dur="+QString::number((end-start)/30.,'f',8)+",atrim=duration="+QString::number((end-start)/30.,'f',8)+soundEffects(start)+"[mix]";
    } else if (wav) {temporary.clear(); error("La sélection ne contient aucun son."); return false;}
    const auto graph=filters.join(';');
    if (graph.size()>12000) {
        QFile file(proxyDir.filePath("export-filter.txt"));
        auto bytes=graph.toUtf8();
        if (!file.open(QIODevice::WriteOnly|QIODevice::Truncate) || file.write(bytes)!=bytes.size()) {
            temporary.clear();error("Espace insuffisant pour le graphe d’effets.");return false;
        }
        file.close();args<<"-/filter_complex"<<file.fileName();
    } else args<<"-filter_complex"<<graph;
    if (!wav) args << "-map" << "["+composite+"]" << "-r" << QString::number(fps);
    if (!gif && !inputs.isEmpty()) args << "-map" << "[mix]";
    args << "-t" << QString::number((end-start)/30.0,'f',8);
    if (wav) {
        args << "-c:a" << "pcm_s16le";
        if (!speechWav.isEmpty()) args << "-ar" << "16000" << "-ac" << "1";
        else args << "-ar" << "48000" << "-ac" << "2";
    }
    else if (hdrOutput) args << QStringList{"-pix_fmt","yuv420p10le","-c:v","libsvtav1","-preset","10",
        "-b:v",QString::number(mbps)+"M","-color_primaries","bt2020","-color_trc","smpte2084","-colorspace","bt2020nc",
        "-c:a","aac","-b:a","192k","-movflags","+faststart"};
    else if (gif) args << "-loop" << "0";
    else args << QStringList{"-pix_fmt","yuv420p","-c:v","libopenh264","-b:v",QString::number(mbps)+"M","-c:a","aac","-b:a","192k","-movflags","+faststart"};
    if (hdr && !hdrOutput) args << "-color_primaries" << "bt709" << "-color_trc" << "bt709" << "-colorspace" << "bt709";
    args << temporary;
    encoder.start(tool("ffmpeg"),args); emit changed(); return true;
}
void Editor::cancel() {if (busy()) {cancelled=true; if (soundBake.state()!=QProcess::NotRunning) soundBake.kill(); else if (analyzing()) analysis.kill(); else if (speech.state()!=QProcess::NotRunning) speech.kill(); else encoder.kill();}}
void Editor::transcribe() {
    if (busy() || !frames) return;
    const auto dir=qEnvironmentVariable("LOGIXEL_SPEECH",QCoreApplication::applicationDirPath()+"/speech");
    if (!QFileInfo::exists(dir+"/ggml-base.bin") || !QFileInfo::exists(dir+"/Release/whisper-cli.exe")) {
        error("Installez le pack local de transcription.");return;
    }
    speechWav=proxyDir.filePath(QUuid::createUuid().toString()+".wav");
    if (!render(QUrl::fromLocalFile(speechWav),true)) speechWav.clear();
}
void Editor::generateMedia(const QUrl &url,const QUrl &destination,bool animated,bool motion) {
    const auto key=url.toLocalFile();
    if (busy() || !assets.contains(key) || !destination.isLocalFile()) return;
    const auto asset=assets.value(key); const QString suffix=(animated || motion)?".mp4":".mov";
    target=destination.toLocalFile(); if (!target.endsWith(suffix,Qt::CaseInsensitive)) target+=suffix;
    if (QFileInfo::exists(target)) {error("Choisissez un nouveau nom pour ce média.");return;}
    temporary=QFileInfo(target).dir().filePath(".media-"+QUuid::createUuid().toString()+suffix);
    QStringList args;
    if (motion) args<<"--motion"<<key<<temporary<<tool("ffmpeg");
    else if (animated) args<<"--animate"<<key<<temporary;
    else args<<"--cutout"<<asset.path<<temporary<<tool("ffmpeg")<<qEnvironmentVariable("LOGIXEL_MASK",QCoreApplication::applicationDirPath()+"/speech/u2netp.onnx")
             <<QString::number(asset.w)<<QString::number(asset.h);
    auto python=qEnvironmentVariable("LOGIXEL_PYTHON");
    if (!python.isEmpty()) args.prepend(qEnvironmentVariable("LOGIXEL_IMPORT_VISUAL"));
    generating=true; cancelled=false; diagnostics.clear();
    message=motion?"Extraction de la séquence animée…":animated?"Rendu des animations avec PowerPoint…":"Détourage local en cours…";
    encoder.start(python.isEmpty()?QCoreApplication::applicationDirPath()+"/media-reader/media-reader.exe":python,args);
    emit changed();
}
namespace {
using Recipe=QPair<QString,QString>;
QList<Recipe> recipes(bool audio,double p) {
    auto number=[](double n){return QString::number(n,'f',4);};
    if (audio) return {
        {"Voix · Nettoyage","highpass=f=85,afftdn=nr="+number(5+20*p)+",acompressor=threshold=0.15:ratio=3,alimiter=limit=0.95:latency=1"},
        {"Bruit de fond","afftdn=tn=1:nr="+number(2+35*p)},
        {"Clics et impulsions","adeclick=t="+number(8-6*p)},
        {"Sifflantes","deesser=i="+number(p)},
        {"Porte de bruit","agate=threshold="+number(.001+.06*p)},
        {"Ronflement 50 Hz","equalizer=f=50:t=q:w=8:g="+number(-30*p)+",equalizer=f=100:t=q:w=8:g="+number(-20*p)},
        {"Normalisation LUFS","loudnorm=I="+number(-24+12*p)+":TP=-1.5:LRA=11"},
        {"Compresseur","acompressor=threshold=0.12:ratio="+number(1+7*p)},
        {"Limiteur","alimiter=level=0:latency=1:limit="+number(.99-.6*p)},
        {"Graves","bass=g="+number(24*p-12)},
        {"Aigus","treble=g="+number(24*p-12)},
        {"Écho","aecho=0.8:0.72:280:"+number(.01+.75*p)},
        {"Réverbération","aecho=0.8:0.75:37|71|113|179:"+number(.5*p)+"|"+number(.35*p)+"|"+number(.25*p)+"|"+number(.18*p)},
        {"Grotte","aecho=0.7:0.68:120|240|490:"+number(.55*p)+"|"+number(.4*p)+"|"+number(.35*p)},
        {"Voix grave ou aiguë","asetrate="+number(48000*(.75+.5*p))+",aresample=48000,atempo="+number(1/(.75+.5*p))},
        {"Téléphone","highpass=f=350,lowpass=f="+number(3600-1600*p)},
        {"Radio","highpass=f=200,lowpass=f=3800,acrusher=bits="+number(14-9*p)},
        {"Robot","tremolo=f="+number(20+70*p)+":d=0.95,flanger"},
        {"Sous-marin","lowpass=f="+number(1100-850*p)+",vibrato=f=3:d=0.35"},
        {"Vitesse sans changer la hauteur","atempo="+number(.5+1.5*p)},
        {"Retirer les silences","silenceremove=start_periods=1:start_duration=0.05:start_threshold=-"+number(65-40*p)+"dB:start_silence=0.12:stop_periods=-1:stop_duration=0.45:stop_threshold=-"+number(65-40*p)+"dB:stop_silence=0.16"},
        {"Lecture inversée","areverse"}
    };
    return {
        {"Stabilisation","deshake=rx=32:ry=32:edge=mirror"},
        {"Netteté","unsharp=5:5:"+number(2*p)},
        {"Réduction du bruit","atadenoise=0a="+number(.01+.2*p)},
        {"Correction automatique","normalize=strength="+number(p)},
        {"Vignettage","vignette=angle="+number(1.3*p)},
        {"Grain argentique","noise=alls="+number(36*p)+":allf=t+u"},
        {"Décalage RGB","rgbashift=rh="+QString::number(qRound(p*18))+":bh=-"+QString::number(qRound(p*18))},
        {"VHS","chromashift=cbh="+QString::number(qRound(p*16))+",noise=alls="+number(18*p)+":allf=t"},
        {"Distorsion optique","lenscorrection=k1="+number(p*1.6-.8)},
        {"Cinéma","curves=preset=strong_contrast,drawbox=x=0:y=0:w=iw:h=ih*0.09:t=fill,drawbox=x=0:y=ih*0.91:w=iw:h=ih*0.09:t=fill"},
        {"Vintage","curves=preset=vintage"},
        {"Zoom progressif","fps=30,zoompan=z='min(zoom+"+number(.001+.008*p)+",2)':x='iw/2-iw/zoom/2':y='ih/2-ih/zoom/2':d=1:s=SIZE:fps=30"},
        {"Interpolation 60 i/s","minterpolate=fps=60:mi_mode=mci"},
        {"Lecture inversée","reverse"}
    };
}
}
QStringList Editor::treatments(bool audio) const {
    QStringList names;
    for (const auto &item:recipes(audio,.5)) names<<item.first;
    return names;
}
void Editor::processMedia(const QUrl &url,const QUrl &destination,bool audio,int preset,double amount) {
    const auto key=url.toLocalFile();
    const auto items=recipes(audio,std::clamp(amount,.01,1.));
    if (busy() || !assets.contains(key) || !destination.isLocalFile() || preset<0 || preset>=items.size()) return;
    const auto a=assets.value(key);
    if ((audio && !a.audio) || (!audio && a.soundOnly)) {error("Aucun flux compatible dans cette source.");return;}
    const QString suffix=audio?".wav":".mp4";
    target=destination.toLocalFile();
    if (!target.endsWith(suffix,Qt::CaseInsensitive)) target+=suffix;
    if (QFileInfo::exists(target)) {error("Choisissez un nouveau nom.");return;}
    temporary=QFileInfo(target).dir().filePath(".variant-"+QUuid::createUuid().toString()+suffix);
    QString filter=items[preset].second;
    filter.replace("SIZE",QString("%1x%2").arg(a.w).arg(a.h));
    QStringList args={"-v","error","-nostdin","-i",audio || !a.document?key:a.path};
    if (audio) args<<"-map"<<"0:a:0"<<"-af"<<("aresample=48000,"+filter)<<"-ar"<<"48000"<<"-c:a"<<"pcm_s24le";
    else {
        args<<"-map"<<"0:v:0"<<"-map"<<"0:a:0?"<<"-vf"<<(filter+",format=yuv420p")<<"-c:v"<<"libopenh264"<<"-b:v"<<"16M"<<"-c:a"<<"aac";
        if (filter=="reverse" && a.audio) args<<"-af"<<"areverse";
    }
    generating=true;cancelled=false;diagnostics.clear();args<<temporary;
    encoder.start(tool("ffmpeg"),args);message="Traitement local · "+items[preset].first;emit changed();
}
void Editor::effectMedia(const QUrl &url,const QUrl &destination,double speed,double saturation,double contrast) {
    auto key=url.toLocalFile();
    if (busy() || !assets.contains(key) || !destination.isLocalFile()) return;
    speed=std::clamp(speed,.25,4.); contrast=std::clamp(contrast,.5,2.); saturation=std::clamp(saturation,0.,2.);
    target=destination.toLocalFile(); if (!target.endsWith(".mp4",Qt::CaseInsensitive)) target+=".mp4";
    if (QFileInfo::exists(target)) {error("Choisissez un nouveau nom.");return;}
    const auto a=assets.value(key); if (a.soundOnly) return;
    temporary=QFileInfo(target).dir().filePath(".effect-"+QUuid::createUuid().toString()+".mp4");
    QStringList args={"-v","error","-nostdin","-i",a.document?a.path:key,"-vf",QString("setpts=(PTS-STARTPTS)/%1,hue=s=%2,lutrgb=r=(val-128)*%3+128:g=(val-128)*%3+128:b=(val-128)*%3+128,fps=30,format=yuv420p").arg(speed).arg(saturation).arg(contrast),"-c:v","libopenh264","-b:v","12M"};
    if (a.audio) args<<"-af"<<QString("atempo=%1,atempo=%1").arg(std::sqrt(speed))<<"-c:a"<<"aac";
    generating=true;cancelled=false;diagnostics.clear();args<<temporary;
    encoder.start(tool("ffmpeg"),args);message="Préparation de la variante…";emit changed();
}
void Editor::finish(bool ok) {
    if (!busy()) return;
    if (preparing()) {
        const QString path=temporary;
        const QString original=pendingSource;
        temporary.clear(); pendingSource.clear();
        if (ok) ok=loadVideo(path,original,pendingWidth,pendingHeight,pendingDocument?"Pages / image":pendingCodec,
                             pendingAudio,false,pendingDocument);
        else message=cancelled?"Import annulé.":"Import impossible. "+QString::fromUtf8(diagnostics).right(240);
        if (!ok) QFile::remove(path);
        cataloguing=false;
        emit changed(); emit prepared(ok);
        return;
    }
    ok=ok && QFile::rename(temporary,target);
    if (!ok) QFile::remove(temporary);
    temporary.clear();
    if (generating) {
        generating=false;
        if (ok) importSource(QUrl::fromLocalFile(target));
        else error(cancelled?"Opération annulée.":"Échec de préparation : "+QString::fromUtf8(diagnostics).right(350));
        emit changed();return;
    }
    if (!speechWav.isEmpty() && ok) {
        const auto dir=qEnvironmentVariable("LOGIXEL_SPEECH",QCoreApplication::applicationDirPath()+"/speech");
        message="Transcription locale en cours…";
        speech.start(dir+"/Release/whisper-cli.exe",{"-m",dir+"/ggml-base.bin","-l","auto","-t","4","-osrt","-of",speechWav,"-f",speechWav});
        emit changed(); return;
    }
    speechWav.clear();
    message=ok ? "Export enregistré · "+target : cancelled ? "Export annulé." :
        "Échec de l’export. "+QString::fromUtf8(diagnostics).right(350);
    emit changed(); emit rendered(ok);
}
