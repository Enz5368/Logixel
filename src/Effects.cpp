#include "Editor.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

namespace {
bool active(const QVariantMap &fx,int frame) {
    const int t=frame-fx["at"].toInt();
    return t>=0 && t<fx["length"].toInt();
}
}

void Editor::editEffect(int index,QString type,int at,int length,int lane,int amount) {
    static const QStringList allowed={"blur","mono","mirror","negative","green","cutout",
                                      "mute","quiet","boost","lowpass","highpass","monoAudio","left","right"};
    if ((!restoring && busy()) || index < -1 || index>=effects.size()) return;
    if (type.isEmpty() && index>=0) {
        if (!restoring) checkpoint();
        effects.removeAt(index);
    } else {
        if (!allowed.contains(type) || at<0 || length<=0 || qint64(at)+length>INT_MAX) return;
        QVariantMap item{{"type",type},{"at",at},{"length",length},{"lane",lane},{"amount",std::clamp(amount,1,100)}};
        if (!restoring) checkpoint();
        if (index<0) effects.append(item);
        else effects[index]=item;
    }
    if (restoring) return;
    if (frames) showFrame(false);
    emit mediaChanged();
    emit changed();
}

void Editor::splitEffect(int index,int frame) {
    if (busy() || index<0 || index>=effects.size()) return;
    auto first=effects[index].toMap(),second=first;
    int n=frame-first["at"].toInt();
    if (n<=0 || n>=first["length"].toInt()) return;
    checkpoint();
    second["length"]=first["length"].toInt()-n;
    second["at"]=frame;
    first["length"]=n;
    effects[index]=first;
    effects.insert(index+1,second);
    emit mediaChanged();
    emit changed();
}

// Cache by decoded stream and source range. Moving a block with its source reuses the masks.
QString Editor::maskPath(const Layer &l,const QVariantMap &fx) const {
    int a=std::max(l.offset,fx["at"].toInt());
    int b=std::min(l.offset+l.length,fx["at"].toInt()+fx["length"].toInt());
    if (a>=b || fx["type"]!="cutout" || fx["lane"].toInt()!=l.lane) return {};
    QString key=l.path+"|"+QString::number(l.fixedFrame);
    const auto &asset=assets[l.original];
    if (l.fixedFrame<0 && !(asset.document && asset.pages.isEmpty()))
        key+="|"+QString::number(l.in+a-l.offset)+"|"+QString::number(b-a);
    return proxyDir.filePath(QCryptographicHash::hash(key.toUtf8(),QCryptographicHash::Sha256).toHex());
}

bool Editor::ensureMasks() {
    if (masking()) return false;
    for (const auto &value:effects) for (const auto &l:layers) {
        auto fx=value.toMap();
        if (fx["type"]!="cutout") continue;
        const auto dir=maskPath(l,fx);
        if (dir.isEmpty() || masksReady.contains(dir)) continue;
        if (!proxyDir.isValid() || !QDir().mkpath(dir)) {error("Cache du détourage inaccessible.");return false;}
        int a=std::max(l.offset,fx["at"].toInt());
        int b=std::min(l.offset+l.length,fx["at"].toInt()+fx["length"].toInt());
        int first=l.fixedFrame>=0?l.fixedFrame:std::min(l.in+a-l.offset,mlt_producer_get_length(l.reader)-1);
        const auto app=QCoreApplication::applicationDirPath();
        QStringList args={"--masks",l.path,dir,QDir(qEnvironmentVariable("LOGIXEL_FFMPEG_BIN",app)).filePath("ffmpeg.exe"),
            qEnvironmentVariable("LOGIXEL_MASK",app+"/speech/u2netp.onnx"),QString::number(first/30.,'f',8),
            QString::number(l.fixedFrame>=0 || (assets[l.original].document && assets[l.original].pages.isEmpty())?1:b-a)};
        auto python=qEnvironmentVariable("LOGIXEL_PYTHON");
        if (!python.isEmpty()) args.prepend(qEnvironmentVariable("LOGIXEL_IMPORT_VISUAL"));
        currentMask=dir;
        maskJob.start(python.isEmpty()?app+"/media-reader/media-reader.exe":python,args);
        message="Détourage local en cours…";
        emit changed();
        return false;
    }
    return true;
}

void Editor::applyVisual(QImage &image,const Layer &l) const {
    if (image.isNull()) return;
    bool mirrored=false;
    for (const auto &v:effects) {
        auto fx=v.toMap();
        if (fx["lane"].toInt()!=l.lane || !active(fx,pos)) continue;
        QString type=fx["type"].toString();
        double amount=fx["amount"].toInt()/100.;
        if (type=="mirror") { image=image.mirrored(true,false);mirrored=!mirrored; }
        else if (type=="negative") image.invertPixels();
        else if (type=="blur") {
            const auto size=image.size();
            int div=1+qRound(amount*std::max(size.width(),size.height())/32.);
            image=image.scaled(std::max(1,size.width()/div),std::max(1,size.height()/div),
                Qt::IgnoreAspectRatio,Qt::SmoothTransformation).scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        } else if (type=="cutout") {
            const auto dir=maskPath(l,fx);
            int i=std::min(pos-std::max(l.offset,fx["at"].toInt()),masksReady.value(dir)-1);
            if (i>=0) {
                QImage mask(dir+"/"+QString::number(i)+".png");
                if (mirrored) mask=mask.mirrored(true,false);
                if (!mask.isNull()) image.setAlphaChannel(mask.scaled(image.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
            }
        } else if (type=="mono" || type=="green") {
            image.convertTo(QImage::Format_RGBA8888);
            for (int y=0;y<image.height();++y) {
                auto p=image.scanLine(y);
                for (int x=0;x<image.width();++x,p+=4) {
                    if (type=="mono") {
                        int gray=qRound(.299*p[0]+.587*p[1]+.114*p[2]);
                        for (int c=0;c<3;c++) p[c]=qRound(p[c]*(1-amount)+gray*amount);
                    } else if (p[0]*p[0]+(255-p[1])*(255-p[1])+p[2]*p[2]<3*255*255*.36*amount*amount) p[3]=0;
                }
            }
        }
    }
}

QString Editor::videoEffects(const Layer &l,int begin,int duration,QStringList &args,QStringList &filters,int &inputIndex) const {
    QString chain,maskTransforms;
    for (const auto &v:effects) {
        auto fx=v.toMap();
        int a=fx["at"].toInt(), b=a+fx["length"].toInt();
        if (fx["lane"].toInt()!=l.lane || b<=begin || a>=begin+duration) continue;
        QString type=fx["type"].toString(), filter;
        double amount=fx["amount"].toInt()/100.;
        if (type=="mirror") filter="hflip";
        if (type=="mono") filter="hue=s="+QString::number(1.-amount);
        if (type=="negative") filter="negate";
        if (type=="green") filter="format=rgba,colorkey=0x00ff00:"+QString::number(.6*amount);
        if (type=="blur") filter="gblur=sigma="+QString::number(12*amount);
        if (type=="cutout") {
            const auto dir=maskPath(l,fx);
            const int idx=inputIndex++;
            const int skip=std::min(masksReady.value(dir)-1,std::max(0,begin-std::max(l.offset,a)));
            args<<"-framerate"<<"30"<<"-start_number"<<QString::number(skip)<<"-i"<<dir+"/%d.png";
            QString mask="mask"+QString::number(idx);
            filters<<QString("[%1:v]format=gray,scale=%2:%3,tpad=start_mode=clone:start=%4[%5]")
                .arg(idx).arg(assets[l.original].w).arg(assets[l.original].h).arg(std::max(0,a-begin)).arg(mask);
            if (!maskTransforms.isEmpty()) {
                filters<<"["+mask+"]"+maskTransforms.chopped(1)+"["+mask+"flip]";
                mask+="flip";
            }
            filter="format=rgba[matte"+mask+"];[matte"+mask+"]["+mask+"]alphamerge";
        }
        const auto gate=QString("enable='between(n,%1,%2)',").arg(std::max(0,a-begin)).arg(b-begin-1);
        if (type=="mirror") maskTransforms+="hflip="+gate;
        if (!filter.isEmpty()) chain+=filter+(filter.contains('=') && type!="cutout"?":":"=")+gate;
    }
    return chain;
}

void Editor::applySound(std::array<int,3200> &mix) {
    if (lastSoundFrame+1!=pos || lastSoundRevision!=revision) toneState.clear();
    lastSoundFrame=pos;
    lastSoundRevision=revision;
    for (int i=0;i<effects.size();++i) {
        auto fx=effects[i].toMap();
        if (!active(fx,pos)) continue;
        QString type=fx["type"].toString();
        double amount=fx["amount"].toInt()/100.;
        if (type=="lowpass" || type=="highpass") {
            auto &state=toneState[i];
            const bool low=type=="lowpass";
            const double a=1.-std::exp(-2.*3.14159265*(low?1200.:120.)/48000.);
            for (size_t j=0;j<mix.size();++j) {
                double &y=state[j%2];
                y+=a*(mix[j]-y);
                mix[j]=qRound(low?y:mix[j]-y);
            }
            continue;
        }
        if (type=="monoAudio") {
            for (size_t i=0;i<mix.size();i+=2) mix[i]=mix[i+1]=(mix[i]+mix[i+1])/2;
            continue;
        }
        double gain=type=="mute"?0:type=="quiet"?1-amount:type=="boost"?1+amount:1;
        if (gain==1 && type!="left" && type!="right") continue;
        double left=type=="right"?1-amount:gain, right=type=="left"?1-amount:gain;
        for (size_t i=0;i<mix.size();++i) mix[i]=qRound(std::clamp(mix[i]*(i%2?right:left),-1.e8,1.e8));
    }
}

QString Editor::soundEffects(int begin) const {
    QString chain;
    for (const auto &v:effects) {
        auto fx=v.toMap();
        QString type=fx["type"].toString();
        int a=fx["at"].toInt()-begin, b=a+fx["length"].toInt();
        if (b<=0) continue;
        double amount=fx["amount"].toInt()/100.;
        QString filter;
        if (type=="lowpass") filter="lowpass=f=1200:p=1";
        else if (type=="highpass") filter="highpass=f=120:p=1";
        else if (type=="monoAudio") filter="extrastereo=m=0";
        else if (type=="left" || type=="right") filter="stereotools=balance_out="+QString::number(type=="left"?-amount:amount);
        else if (type=="mute" || type=="quiet" || type=="boost")
            filter="volume="+QString::number(type=="mute"?0:type=="quiet"?1-amount:1+amount);
        if (!filter.isEmpty()) chain+=QString(",%1:enable='gte(t,%2)*lt(t,%3)'").arg(filter).arg(a/30.,0,'f',8).arg(b/30.,0,'f',8);
    }
    if (!chain.isEmpty()) chain.prepend(",aresample=48000,asetnsamples=n=1600:p=0");
    return chain;
}
