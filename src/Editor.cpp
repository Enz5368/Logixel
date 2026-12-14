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

static QString tool(const QString &name) {
    return QCoreApplication::applicationDirPath() + "/" + name + ".exe";
}
static const QString toneMap = QStringLiteral(
    "zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=709,"
    "tonemap=tonemap=mobius:desat=2,zscale=t=709:m=709:r=limited,format=yuv420p,");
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
            if (line.startsWith("frame=") && busy()) {
                const int length=preparing()?pendingFrames:end-start;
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
    stop();
    const auto path=url.toLocalFile();
    QProcess probe;
    probe.start(tool("ffprobe"),{"-v","error","-select_streams","v:0","-show_streams","-of","json",path});
    if (!probe.waitForFinished(15000) || probe.exitCode()!=0) {
        error("Impossible d’ouvrir ce média."); return false;
    }
    const auto streams=QJsonDocument::fromJson(probe.readAllStandardOutput()).object()["streams"].toArray();
    if (streams.isEmpty()) {error("Ce fichier ne contient aucune piste vidéo."); return false;}
    const auto video=streams.first().toObject();
    int w=video["width"].toInt(), h=video["height"].toInt();
    for (const auto side:video["side_data_list"].toArray())
        if (std::abs(side.toObject()["rotation"].toInt())%180==90) std::swap(w,h);
    if (w<=0 || h<=0) {error("Dimensions vidéo invalides."); return false;}
    const auto transfer=video["color_transfer"].toString();
    const auto codec=video["codec_name"].toString().toUpper();
    if (transfer!="smpte2084" && transfer!="arib-std-b67") return loadVideo(path,path,w,h,codec);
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
bool Editor::loadVideo(const QString &path,const QString &original,int w,int h,const QString &codec) {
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
    if (producer) mlt_producer_close(producer);
    if (profile) mlt_profile_close(profile);
    producer=next; profile=nextProfile; frames=mlt_producer_get_length(producer);
    if (!proxy.isEmpty()) QFile::remove(proxy);
    hdr=path!=original;
    proxy=hdr?path:QString();
    source=original; pos=start=0; end=frames;
    detail=QString("%1 × %2   ·   %3").arg(w).arg(h).arg(codec);
    if (hdr) detail+=" · HDR";
    message=hdr ? "Aperçu et export en SDR · Rec. 709" : "Média prêt";
    picture={}; const bool ok=showFrame(false); emit changed(); return ok;
}
bool Editor::showFrame(bool sound) {
    if (!producer) return false;
    mlt_producer_seek(producer,pos);
    mlt_frame frame=nullptr;
    if (mlt_service_get_frame(MLT_PRODUCER_SERVICE(producer),&frame,0) || !frame) return false;
    int w=profile->width,h=profile->height;
    mlt_image_format format=mlt_image_rgba;
    uint8_t *bytes=nullptr;
    const bool ok=!mlt_frame_get_image(frame,&bytes,&format,&w,&h,0) && bytes && format==mlt_image_rgba;
    if (ok) picture=QImage(bytes,w,h,w*4,QImage::Format_RGBA8888).copy();
    else message="Image indisponible.";
    if (sound && device) sendAudio(frame);
    mlt_frame_close(frame); update(); return ok;
}
void Editor::sendAudio(mlt_frame frame) {
    while (!packets.empty() && (packets.front().header.dwFlags & WHDR_DONE)) {
        waveOutUnprepareHeader(device,&packets.front().header,sizeof(WAVEHDR)); packets.pop_front();
    }
    if (packets.size()>8) return;
    int hz=48000, channels=2, samples=1600;
    mlt_audio_format fmt=mlt_audio_s16; void *data=nullptr;
    if (mlt_frame_get_audio(frame,&data,&fmt,&hz,&channels,&samples) || !data ||
        hz!=48000 || channels!=2 || fmt!=mlt_audio_s16 || samples<=0) return;
    auto &chunk=packets.emplace_back();
    chunk.bytes=QByteArray(static_cast<const char*>(data),samples*4);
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
    if (entry && pos<end) start=pos;
    else if (!entry && pos>=start) end=pos+1;
    else {error("Le point de sortie doit suivre le point d’entrée."); return;}
    emit changed();
}
bool Editor::render(const QUrl &destination) {
    if (!producer || busy()) return false;
    stop();
    target=destination.toLocalFile();
    if(!target.endsWith(".mp4",Qt::CaseInsensitive)) target+=".mp4";
    if(QFileInfo::exists(target)) {error("Choisissez un nouveau nom pour l’export."); return false;}
    temporary=QFileInfo(target).dir().filePath(".logixel-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".mp4");
    cancelled=false; diagnostics.clear(); message="Export en cours…";
    QStringList args={"-hide_banner","-v","error","-nostdin","-progress","pipe:1","-ss",QString::number(start/30.0,'f',8),
        "-i",source,"-t",QString::number((end-start)/30.0,'f',8),"-map","0:v:0","-map","0:a:0?",
        "-vf","fps=30,"+(hdr?toneMap:QString())+"scale=w='if(gte(iw,ih),1920,1080)':h='if(gte(iw,ih),1080,1920)':force_original_aspect_ratio=decrease:force_divisible_by=2,setsar=1",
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
        if (ok) ok=loadVideo(path,original,pendingWidth,pendingHeight,pendingCodec);
        else message=cancelled?"Import annulé.":"Conversion HDR impossible. "+QString::fromUtf8(diagnostics).right(240);
        if (!ok) QFile::remove(path);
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
