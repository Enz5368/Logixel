#include "Editor.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QUuid>
#include <cmath>
#include <algorithm>
#include <array>

static QString tool(const QString &name) {
    return QDir(qEnvironmentVariable("LOGIXEL_FFMPEG_BIN", QCoreApplication::applicationDirPath())).filePath(name + ".exe");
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
    timer.setInterval(33);
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer,&QTimer::timeout,this,[this] {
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
            if (pendingDocument && line.startsWith("size=")) {
                const auto dimensions=line.mid(5).split('x');
                if (dimensions.size()==2) {
                    pendingWidth=dimensions[0].toInt();
                    pendingHeight=dimensions[1].toInt();
                }
            }
            if (line.startsWith("frame=") && busy()) {
                const int length=preparing()?pendingFrames:renderFrames;
                if (length<=0) continue;
                const int percent=std::clamp(int(100.0*line.mid(6).toInt()/length),0,99);
                message=QString(preparing()?"Aperçu HDR vers SDR · %1 %":"Export en cours · %1 %").arg(percent);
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
void Editor::error(const QString &text) {message=text; emit changed();}
bool Editor::open(const QUrl &url) {
    if (busy()) return false;
    if (!cataloguing) stop();
    const auto path=url.toLocalFile();
    pendingDocument = false;
    static const QStringList visuals = QString("jpg jpeg png bmp webp tif tiff heic heif avif gif ico pdf ppt pptx pps ppsx odp").split(' ');
    if (visuals.contains(QFileInfo(path).suffix().toLower())) {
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
    const auto streams=QJsonDocument::fromJson(probe.readAllStandardOutput()).object()["streams"].toArray();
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
    if (transfer!="smpte2084" && transfer!="arib-std-b67") return loadVideo(path,path,w,h,codec,pendingAudio);
    if (!proxyDir.isValid()) {error("Stockage temporaire indisponible."); return false;}
    pendingSource=path;
    pendingWidth=w; pendingHeight=h; pendingCodec=codec;
    pendingFrames=qRound(video["duration"].toString().toDouble()*30);
    temporary=proxyDir.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".mp4");
    cancelled=false; diagnostics.clear();
    message="Préparation de l’aperçu HDR vers SDR…";
    encoder.start(tool("ffmpeg"),{"-hide_banner","-v","error","-nostdin","-progress","pipe:1",
        "-i",path,"-map","0:v:0","-map","0:a:0?","-vf",
        "fps=30,"+toneMap+"scale=720:720:force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1",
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
        if (!soundOnly) {
            const auto file=proxyDir.filePath(QUuid::createUuid().toString()+".jpg");
            if (readLayer(next,nextProfile,0).scaled(160,90,Qt::KeepAspectRatio).save(file)) thumb=QUrl::fromLocalFile(file);
        }
        remember(original,thumb);
        auto item=library.last().toMap();
        item["frames"]=mlt_producer_get_length(next);
        library.last()=item;
        assets.insert(original,{path,codec,w,h,audio,soundOnly,document});
        mlt_producer_close(next); mlt_profile_close(nextProfile);
        message="Média ajouté à la bibliothèque.";
        emit mediaChanged(); emit changed(); return true;
    }
    if (producer && !audioOnly) {
        auto firstImage=readLayer(next,nextProfile,0);
        if (firstImage.isNull()) {
            mlt_producer_close(next); mlt_profile_close(nextProfile);
            error("Visuel illisible."); return false;
        }
        auto file=proxyDir.filePath(QUuid::createUuid().toString()+".jpg");
        firstImage.scaled(160,90,Qt::KeepAspectRatio).save(file);
        layers.append({path,QFileInfo(original).fileName(),nextProfile,next,mlt_producer_get_length(next),pos,audio,QUrl::fromLocalFile(file)});
        layers.last().original=original;
        if (audio) prepareWave(original);
        remember(original,QUrl::fromLocalFile(file));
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
    hdr=path!=original && !document;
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
bool Editor::importSource(const QUrl &url) {
    if (busy()) return false;
    if (assets.contains(url.toLocalFile())) return true;
    cataloguing=true;
    const bool ok=open(url);
    if (!preparing()) cataloguing=false;
    return ok;
}
bool Editor::placeSource(const QUrl &url,int frame) {
    const QString original=url.toLocalFile();
    if (busy() || !assets.contains(original)) return false;
    const auto a=assets.value(original);
    if (!producer) {
        profile=mlt_profile_init("atsc_1080p_30");
        if (!profile) return false;
        profile->width=720; profile->height=406;
        producer=mlt_factory_producer(profile,"color","#000000");
        if (!producer) {mlt_profile_close(profile); profile=nullptr; return false;}
        boundaries={0}; ranges={{0,0}};
        detail="Montage multipiste";
    }
    stop(); pos=std::max(0,frame);
    if (a.soundOnly) return addAudio(original);
    return loadVideo(a.path,original,a.w,a.h,a.codec,a.audio,false,a.document);
}
QVariantList Editor::audioTracks() const {
    QVariantList tracks;
    for (const auto &s : sounds)
        tracks << QVariantMap{{"name",QFileInfo(s.path).fileName()},{"frames",s.length},{"offset",s.offset},{"wave",waves.value(s.path)}};
    return tracks;
}
QVariantList Editor::visualTracks() const {
    QVariantList tracks;
    for (const auto &l : layers)
        tracks << QVariantMap{{"name",l.name},{"frames",l.length},{"offset",l.offset},{"thumb",l.thumb},{"audio",l.audio},
                              {"wave",waves.value(l.original)},{"in",l.in},{"sourceFrames",mlt_producer_get_length(l.reader)}};
    return tracks;
}
void Editor::moveTrack(bool visual,int index,int frame) {
    if (busy() || index<0 || index>=(visual?layers.size():sounds.size())) return;
    stop();
    (visual?layers[index].offset:sounds[index].offset)=std::max(frame,0);
    updateDuration();
    showFrame(false); emit mediaChanged(); emit changed();
}
void Editor::updateDuration() {
    int total=baseFrames;
    for (const auto &s : sounds) total=std::max(total,s.offset+s.length);
    for (const auto &l : layers) total=std::max(total,l.offset+l.length);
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
    if (busy() || index<0 || index>=layers.size()) return;
    auto right=layers[index];
    int distance=frame-right.offset;
    if (distance<=0 || distance>=right.length) return;
    right.profile=mlt_profile_clone(right.profile);
    if (!right.profile) return;
    right.reader=mlt_factory_producer(right.profile,"loader",right.path.toUtf8().constData());
    if (!right.reader) {mlt_profile_close(right.profile); return;}
    right.in+=distance; right.length-=distance; right.offset=frame;
    layers[index].length=distance;
    layers.insert(index+1,right);
    seek(frame); emit mediaChanged();
}
void Editor::removeVisual(int index) {
    if (busy() || index<0 || index>=layers.size()) return;
    stop();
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
    if (busy() || index<0 || index>=(visual?layers.size():sounds.size())) return;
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
    if (busy() || index<0 || index>=sounds.size()) return;
    stop();
    mlt_producer_close(sounds.takeAt(index).reader);
    updateDuration();
    emit mediaChanged(); emit changed();
}
void Editor::prepareWave(const QString &path) {
    if (waves.contains(path) || pendingWaves.contains(path)) return;
    pendingWaves.insert(path);
    const auto png=proxyDir.filePath(QUuid::createUuid().toString()+".png");
    auto *job=new QProcess(this);
    connect(job,&QProcess::finished,this,[this,job,path,png](int code,QProcess::ExitStatus status) {
        pendingWaves.remove(path);
        if (code==0 && status==QProcess::NormalExit) {
            waves.insert(path,QUrl::fromLocalFile(png)); emit mediaChanged();
        }
        job->deleteLater();
    });
    connect(job,&QProcess::errorOccurred,this,[this,job,path](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart) {pendingWaves.remove(path); job->deleteLater();}
    });
    job->start(tool("ffmpeg"),{"-nostdin","-loglevel","error","-i",path,"-filter_complex",
        "[0:a:0]aformat=sample_rates=4000:channel_layouts=mono,showwavespic=s=1200x40:colors=white:scale=sqrt",
        "-frames:v","1",png});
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
            if (local<0 || local>=l.length) continue;
            auto image=readLayer(l.reader,l.profile,local+l.in);
            QSize targetSize=image.size().scaled(picture.size()* (l.size/100.0),Qt::KeepAspectRatio);
            QRect dest(QPoint(),targetSize); dest.moveCenter(picture.rect().center());
            QPainter painter(&picture); painter.drawImage(dest,image);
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
    const auto mixFrame = [&](mlt_frame input,int gain=100) {
        int hz=48000, channels=2, samples=1600;
        mlt_audio_format fmt=mlt_audio_s16; void *data=nullptr;
        if (mlt_frame_get_audio(input,&data,&fmt,&hz,&channels,&samples) || !data ||
            hz!=48000 || channels!=2 || fmt!=mlt_audio_s16) return;
        const auto pcm=static_cast<const qint16*>(data);
        for (int i=0;i<2*std::min(samples,1600);++i) mix[i]+=pcm[i]*gain/100;
    };
    if (linkedAudio && pos<baseFrames) mixFrame(frame);
    auto mixReader=[&](mlt_producer reader,int length,int offset,int in=0,int gain=100) {
        if (pos<offset || pos-offset>=length) return;
        mlt_producer_seek(reader,pos-offset+in);
        mlt_frame input=nullptr;
        if (!mlt_service_get_frame(MLT_PRODUCER_SERVICE(reader),&input,0) && input) {
            mixFrame(input,gain); mlt_frame_close(input);
        }
    };
    for (const auto &s : sounds) mixReader(s.reader,s.length,s.offset,0,s.gain);
    for (const auto &l : layers) if (l.audio) mixReader(l.reader,l.length,l.offset,l.in);
    auto &chunk=packets.emplace_back();
    chunk.bytes.resize(6400);
    auto output=reinterpret_cast<qint16*>(chunk.bytes.data());
    for (size_t i=0;i<mix.size();++i) output[i]=std::clamp(mix[i],-32768,32767);
    chunk.header.lpData=chunk.bytes.data(); chunk.header.dwBufferLength=chunk.bytes.size();
    if (waveOutPrepareHeader(device,&chunk.header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR) {packets.pop_back(); return;}
    if (waveOutWrite(device,&chunk.header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR) {
        waveOutUnprepareHeader(device,&chunk.header,sizeof(WAVEHDR)); packets.pop_back();
    }
}
void Editor::stop() {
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
bool Editor::render(const QUrl &destination,bool full) {
    if (!producer || busy()) return false;
    stop();
    target=destination.toLocalFile();
    if(!target.endsWith(".mp4",Qt::CaseInsensitive)) target+=".mp4";
    if(QFileInfo::exists(target)) {error("Choisissez un nouveau nom pour l’export."); return false;}
    temporary=QFileInfo(target).dir().filePath(".logixel-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".mp4");
    cancelled=false; diagnostics.clear(); message="Export en cours…";
    const int start=full?0:this->start;
    const int end=full?frames:this->end;
    renderFrames=end-start;
    const QString seekTime=QString::number(start/30.0,'f',8);
    QStringList args={"-hide_banner","-v","error","-nostdin","-progress","pipe:1"};
    if (!exportSource.isEmpty()) args << "-ss" << seekTime << "-i" << exportSource;
    QStringList inputs,filters;
    if (linkedAudio && start<baseFrames) inputs << "0:a:0";
    int inputIndex=exportSource.isEmpty()?0:1;
    auto addInput=[&](const QString &path,int offset,int in=0,int duration=-1) {
        int skip=std::max(0,start-offset);
        args << "-ss" << QString::number((skip+in)/30.0,'f',8);
        if (duration>0) args << "-t" << QString::number((duration-skip)/30.0,'f',8);
        args << "-i" << path;
        return inputIndex++;
    };
    auto addSound=[&](int index,int offset,int gain=100) {
        QString label=QString::number(index)+":a:0";
        if (offset>start || gain!=100) {
            QString delayed="delay"+QString::number(index);
            filters << QString("[%1]volume=%4,aresample=48000,adelay=%2S:all=1[%3]").arg(label).arg(qint64(std::max(0,offset-start))*1600).arg(delayed).arg(gain/100.0);
            label=delayed;
        }
        inputs << label;
    };
    for (const auto &s : sounds)
        if (s.offset<end && s.offset+s.length>start) addSound(addInput(s.path,s.offset),s.offset,s.gain);
    QString videoMap="0:v:0";
    if (audioOnly || start>=baseFrames) {
        args << "-f" << "lavfi" << "-i" << QString("color=black:s=%1x%2:r=30").arg(profile->width).arg(profile->height);
        videoMap=QString::number(inputIndex++)+":v:0";
    }
    const double ratio=double(profile->display_aspect_num)/profile->display_aspect_den;
    const int boxW=ratio>=1?1920:1080, boxH=ratio>=1?1080:1920;
    const int w=std::max(2,2*int(std::min(double(boxW),boxH*ratio)/2));
    const int h=std::max(2,2*int(std::min(double(boxH),boxW/ratio)/2));
    QString scale=QString("scale=%1:%2:force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1").arg(w).arg(h);
    filters << "["+videoMap+"]fps=30,"+(hdr && start<baseFrames?toneMap:QString())+scale+",tpad=stop_mode=add:stop_duration="+QString::number(std::max(0,end-baseFrames)/30.0,'f',8)+"[base]";
    QString composite="base";
    for (const auto &l : layers) {
        if (l.offset>=end || l.offset+l.length<=start) continue;
        const int idx=addInput(l.path,l.offset,l.in,l.length);
        const int delay=std::max(0,l.offset-start);
        const QString layerScale=QString("scale=%1:%2:force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1")
            .arg(std::max(2,2*(w*l.size/200))).arg(std::max(2,2*(h*l.size/200)));
        filters << QString("[%1:v:0]fps=30,%2,setpts=PTS-STARTPTS+%3/(30*TB)[layer%1]").arg(idx).arg(layerScale).arg(delay);
        QString next="comp"+QString::number(idx);
        filters << QString("[%1][layer%2]overlay=(W-w)/2:(H-h)/2:eof_action=pass:enable='gte(n,%3)'[%4]").arg(composite).arg(idx).arg(delay).arg(next);
        composite=next;
        if (l.audio) addSound(idx,l.offset);
    }
    if (!inputs.isEmpty())
        filters << "["+inputs.join("][")+"]amix=inputs="+QString::number(inputs.size())+":normalize=0[mix]";
    args << "-filter_complex" << filters.join(';') << "-map" << "["+composite+"]";
    if (!inputs.isEmpty()) args << "-map" << "[mix]";
    args << QStringList{"-t",QString::number((end-start)/30.0,'f',8),
        "-pix_fmt","yuv420p","-c:v","libopenh264","-b:v","8M","-c:a","aac","-b:a","192k","-movflags","+faststart"};
    if (hdr) args << "-color_primaries" << "bt709" << "-color_trc" << "bt709" << "-colorspace" << "bt709";
    args << temporary;
    encoder.start(tool("ffmpeg"),args); emit changed(); return true;
}
void Editor::cancel() {if (busy()) {cancelled=true; encoder.kill();}}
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
    message=ok ? "Export enregistré · "+target : cancelled ? "Export annulé." :
        "Échec de l’export. "+QString::fromUtf8(diagnostics).right(350);
    emit changed(); emit rendered(ok);
}
