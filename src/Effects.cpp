#include "Editor.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QPainter>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

namespace {
bool active(const QVariantMap &fx,int frame) {
    const int t=frame-fx["at"].toInt();
    return !fx["disabled"].toBool() && t>=0 && t<fx["length"].toInt();
}
}

static bool matches(const QVariantMap &f,int lane,const QString &id) {
    if (f["disabled"].toBool()) return false;
    if (!f["owner"].toString().isEmpty()) return f["owner"].toString()==id;
    return f["below"].toBool()?lane<=f["lane"].toInt():lane==f["lane"].toInt();
}

void Editor::syncEffects() {
    if (restoring) return;
    bool modified=false;
    for (int i=effects.size()-1;i>=0;--i) {
        auto f=effects[i].toMap();
        const QString owner=f.value("owner").toString();
        if (owner.isEmpty()) continue;
        bool found=false;
        auto bind=[&](const auto &clip,int lane){
            if (clip.id!=owner) return;
            found=true;
            const int origin=clip.offset-clip.in;
            const int delta=origin-f.value("anchor",origin).toInt();
            f["anchor"]=origin;
            f["lane"]=lane;
            const auto begin=qint64(f["at"].toInt())+delta;
            const auto end=begin+f["length"].toInt();
            if (end<=clip.offset || begin>=qint64(clip.offset)+clip.length) {found=false;return;}
            const int newStart=int(std::max<qint64>(clip.offset,begin));
            if (newStart>begin) f["phase"]=f.value("phase").toInt()+int(newStart-begin);
            f["at"]=newStart;
            f["length"]=int(std::min<qint64>(end,qint64(clip.offset)+clip.length)-newStart);
            if (effects[i].toMap()!=f) {effects[i]=f;modified=true;}
        };
        for (const auto &l:layers) bind(l,l.lane);
        for (const auto &a:sounds) bind(a,0);
        if (!found) {effects.removeAt(i);modified=true;}
    }
    if (modified && frames && !playing()) showFrame(false);
}

void Editor::divideAttachments(const QString &owner,const QString &right,int frame) {
    for (int i=effects.size()-1;i>=0;--i) {
        auto f=effects[i].toMap();
        if (f["owner"]!=owner) continue;
        int a=f["at"].toInt(),b=a+f["length"].toInt();
        if (b<=frame) continue;
        if (a<frame) {
            auto left=f;left["length"]=frame-a;effects[i]=left;
            f["at"]=frame;f["length"]=b-frame;f["id"]=QUuid::createUuid().toString();
            f["phase"]=f["phase"].toInt()+frame-a;
            effects.insert(i+1,f);
            f["owner"]=right;effects[i+1]=f;
        } else {f["owner"]=right;effects[i]=f;}
    }
}

void Editor::attachEffect(QString type,int at,int length,int lane,int amount,QString owner) {
    const auto n=effects.size();
    editEffect(-1,type,at,length,lane,amount);
    if (effects.size()==n) return;
    auto f=effects.last().toMap();f["owner"]=owner;effects.last()=f;
    emit mediaChanged();
    if (frames) showFrame(false);
}

void Editor::trackMask(int index,bool face) {
    if (busy() || tracking() || index<0 || index>=effects.size()) return;
    const auto fx=effects[index].toMap();
    const auto owner=fx["owner"].toString();
    for (const auto &clip:layers) if (clip.id==owner) {
        if (assets[clip.original].document) {error("Sélectionnez un clip vidéo.");return;}
        const auto app=QCoreApplication::applicationDirPath();
        auto python=qEnvironmentVariable("LOGIXEL_PYTHON");
        QStringList args={"--track",(assets[clip.original].document?clip.path:clip.original),QDir(qEnvironmentVariable("LOGIXEL_FFMPEG_BIN",app)).filePath("ffmpeg.exe"),
            QString::number((clip.in+fx["at"].toInt()-clip.offset)/30.,'f',8),QString::number(fx["length"].toInt()),
            fx.value("mx",50).toString(),fx.value("my",50).toString(),fx.value("radius",50).toString(),face?"1":"0"};
        if (!python.isEmpty()) args.prepend(qEnvironmentVariable("LOGIXEL_IMPORT_VISUAL"));
        tracker.disconnect(this);
        connect(&tracker,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
            if (e==QProcess::FailedToStart) error("Module de suivi indisponible.");
        });
        connect(&tracker,&QProcess::finished,this,[this,index,fx,face](int code,QProcess::ExitStatus status) {
            const auto response=QJsonDocument::fromJson(tracker.readAllStandardOutput()).object();
            const auto rows=response["keys"].toArray();
            if (status!=QProcess::NormalExit || code) {error("Suivi interrompu. "+QString::fromUtf8(tracker.readAllStandardError()).right(140));return;}
            if (busy() || index>=effects.size() || effects[index].toMap()!=fx) {error("Effet modifié. Relancez le suivi.");return;}
            if (rows.isEmpty()) {error(face?"Aucun visage de face détecté au début du bloc.":"Sélectionnez une zone plus contrastée.");return;}
            QVariantList x,y;
            for (const auto &row:rows) {
                auto p=row.toArray();
                int t=p.at(0).toInt()+fx["phase"].toInt();
                x<<QVariantMap{{"at",t},{"value",p.at(1).toDouble()}};
                y<<QVariantMap{{"at",t},{"value",p.at(2).toDouble()}};
            }
            int lost=response["lost"].toInt(-1);
            configureEffect(index,{{"mxKeys",x},{"myKeys",y},{"radius",response["radius"].toDouble()},
                {"mask",face?"ellipse":fx["mask"].toString()},{"lost",lost}});
            if (lost>=0) seek(fx["at"].toInt()+lost);
            message=lost<0?"Suivi terminé · Vérifiez le masque avant export.":"Suivi perdu · Corrigez la position à la tête de lecture.";
            emit changed();
        });
        tracker.start(python.isEmpty()?app+"/media-reader/media-reader.exe":python,args);
        message="Suivi de la zone en cours…";emit changed();return;
    }
    error("Attachez le masque à un clip vidéo.");
}

QString Editor::sampleColor(double x,double y) const {
    if (picture.isNull() || width()<=0 || height()<=0) return {};
    QSizeF size=picture.size();size.scale(boundingRect().size(),Qt::KeepAspectRatio);
    const auto point=QPointF(x,y)-boundingRect().center()+QPointF(size.width()/2,size.height()/2);
    int px=std::floor(point.x()*picture.width()/size.width()),py=std::floor(point.y()*picture.height()/size.height());
    return picture.valid(px,py)?picture.pixelColor(px,py).name():QString();
}

void Editor::effectThumbnail(Editor *sourceEditor,QString type,int intensity) {
    if (producer || !sourceEditor || sourceEditor==this) return;
    if (sourceEditor->picture.isNull()) {
        picture=QImage(160,90,QImage::Format_RGBA8888);
        picture.fill(QColor("#213541"));
        QPainter p(&picture);
        p.setPen(Qt::NoPen);p.setBrush(QColor("#f9c078"));p.drawEllipse(78,11,45,45);
        p.setBrush(QColor("#729c92"));p.drawPolygon(QPolygon({{0,80},{32,18},{96,90},{0,90}}));
        p.setBrush(QColor("#385561"));p.drawPolygon(QPolygon({{0,90},{117,40},{160,62},{160,90}}));
    } else picture=sourceEditor->picture.scaled(160,90,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    effects={QVariantMap{{"type",type},{"amount",intensity},{"at",0},{"length",1},{"lane",0}}};
    applyVisual(picture,Layer{});
    effects.clear();
    update();
}

void Editor::previewSetting(int index,QString key,int value) {
    if (busy() || index<0 || index>=effects.size() || !frames || playing()) return;
    auto saved=effects[index];
    auto temp=saved.toMap();
    temp[key]=value;
    effects[index]=temp;
    showFrame(false);
    effects[index]=saved;
}

bool Editor::transition(int lane,int at,int span,QString kind) {
    if (busy() || span<2 || span>300) return false;
    layers.detach();
    const Layer *left=nullptr,*right=nullptr;
    int distance=std::max(15,span);
    for (const auto &l:std::as_const(layers)) {
        if (l.lane!=lane) continue;
        int edge=l.offset+l.length;
        if (std::abs(at-edge)>distance) continue;
        for (const auto &r:std::as_const(layers)) if (r.lane==lane && r.offset==edge) {
            left=&l;right=&r;distance=std::abs(at-edge);break;
        }
    }
    if (!left || !right) {error("Déposez la transition sur la jonction de deux clips contigus.");return false;}
    int n=std::min({span/2,left->length,right->length});
    if (n<2) {error("Clips trop courts pour cette transition.");return false;}
    const bool cross=kind=="cross" || kind=="wipe";
    if (cross) {
        const auto asset=assets[right->original];
        if (!asset.document || !asset.pages.isEmpty()) n=std::min(n,right->in);
        if (n<2) {error("Raccourcissez le début du second clip pour réserver des images au fondu.");return false;}
    }
    checkpoint();stop();
    auto add=[&](const Layer &clip,const QString &type,int begin,int from,int to) {
        QVariantList keys={QVariantMap{{"at",0},{"value",from}},QVariantMap{{"at",n-1},{"value",to}}};
        QVariantMap f={{"id",QUuid::createUuid().toString()},{"owner",clip.id},{"type",type},
            {"at",begin},{"length",n},{"amount",100},{"lane",lane},{"curve","ease"},{"amountKeys",keys}};
        if (kind=="wipe" && type=="opacity") {
            f.remove("amountKeys");f["mask"]="rect";f["radius"]=100;f["my"]=50;f["soft"]=4;
            f["mxKeys"]=QVariantList{QVariantMap{{"at",0},{"value",50}},QVariantMap{{"at",n-1},{"value",151}}};
        }
        effects.append(f);
    };
    const int edge=right->offset;
    if (cross) {
        auto &r=layers[right-layers.constData()];
        if (r.fixedFrame<0) r.in=std::max(0,r.in-n);
        r.offset-=n;r.length+=n;
        add(r,"opacity",edge-n,100,0);
        if (left->audio) add(*left,"quiet",edge-n,0,100);
        if (r.audio) add(r,"quiet",edge-n,100,0);
    } else {
        const QString type=kind=="flash"?"white":kind=="defocus"?"blur":"black";
        add(*left,type,edge-n,0,100);
        add(*right,type,edge,100,0);
    }
    seek(edge-n);
    emit mediaChanged();emit changed();
    return true;
}

void Editor::cloneEffect(int i) {
    if (busy() || i<0 || i>=effects.size()) return;
    auto f=effects[i].toMap();f["id"]=QUuid::createUuid().toString();
    checkpoint();effects.append(f);
    if (frames) showFrame(false);
    emit mediaChanged();emit changed();
}

void Editor::orderEffect(int i,int delta) {
    if (busy() || i<0 || i>=effects.size() || (delta!=-1 && delta!=1) || i+delta<0 || i+delta>=effects.size()) return;
    checkpoint();effects.swapItemsAt(i,i+delta);
    if (frames) showFrame(false);
    emit mediaChanged();emit changed();
}

void Editor::configureEffect(int i,const QVariantMap &patch) {
    if (busy() || i<0 || i>=effects.size()) return;
    auto f=effects[i].toMap();
    if (patch.contains("owner") && !patch["owner"].toString().isEmpty()) {
        const auto id=patch["owner"].toString();
        auto bind=[&](const auto &clip) {
            if (clip.id!=id) return;
            if (f["at"].toInt()>=clip.offset+clip.length || f["at"].toInt()+f["length"].toInt()<=clip.offset)
                f["at"]=clip.offset;
        };
        for (const auto &l:layers) bind(l);
        for (const auto &a:sounds) bind(a);
    }
    for (auto it=patch.begin();it!=patch.end();++it) f[it.key()]=it.value();
    if (f==effects[i].toMap()) return;
    checkpoint();effects[i]=f;
    if (frames) showFrame(false);
    emit mediaChanged();emit changed();
}

void Editor::editEffect(int index,QString type,int at,int length,int lane,int amount) {
    static const QStringList allowed={"blur","mono","mirror","negative","green","cutout","vertical","pixel","warm","cold","light","contrast","darken","sepia","opacity","saturate","black","white",
                                      "mute","quiet","boost","lowpass","highpass","monoAudio","left","right","phase"};
    if ((!restoring && busy()) || index < -1 || index>=effects.size()) return;
    if (type.isEmpty() && index>=0) {
        if (!restoring) checkpoint();
        effects.removeAt(index);
    } else {
        if (!allowed.contains(type) || at<0 || length<=0 || qint64(at)+length>INT_MAX) return;
        QVariantMap item{{"id",QUuid::createUuid().toString()},{"type",type},{"at",at},{"length",length},{"lane",lane},{"amount",std::clamp(amount,0,100)}};
        if (!restoring) checkpoint();
        if (index<0) effects.append(item);
        else {
            auto old=effects[index].toMap();
            item["id"]=old["id"];
            for (auto it=old.begin();it!=old.end();++it) if (!item.contains(it.key())) item[it.key()]=it.value();
            if (old["lane"].toInt()!=lane) item.remove("owner");
            effects[index]=item;
        }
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
    second["id"]=QUuid::createUuid().toString();second["phase"]=first.value("phase").toInt()+n;
    second["length"]=first["length"].toInt()-n;
    second["at"]=frame;
    first["length"]=n;
    effects[index]=first;
    effects.insert(index+1,second);
    emit mediaChanged();
    emit changed();
}

// Cache by decoded stream and source range. Moving a block with its source reuses the masks.
static QStringList maskOptions(const QVariantMap &fx) {
    QStringList args;
    for (QString name:{"threshold","edge","smooth","stability"})
        args<<QString::number(std::clamp(fx.value(name,name=="smooth"?10:name=="stability"?20:50).toInt(),0,100));
    return args;
}

QString Editor::maskPath(const Layer &l,const QVariantMap &fx) const {
    int a=std::max(l.offset,fx["at"].toInt());
    int b=std::min(l.offset+l.length,fx["at"].toInt()+fx["length"].toInt());
    if (a>=b || fx["type"]!="cutout" || !matches(fx,l.lane,l.id)) return {};
    QString key=l.path+"|"+QString::number(l.fixedFrame);
    const auto &asset=assets[l.original];
    if (l.fixedFrame<0 && !(asset.document && asset.pages.isEmpty()))
        key+="|"+QString::number(l.in+a-l.offset)+"|"+QString::number(b-a);
    key+="|"+maskOptions(fx).join("|");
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
        QStringList args={"--masks",assets[l.original].document?l.path:l.original,dir,QDir(qEnvironmentVariable("LOGIXEL_FFMPEG_BIN",app)).filePath("ffmpeg.exe"),
            qEnvironmentVariable("LOGIXEL_MASK",app+"/speech/u2netp.onnx"),QString::number(first/30.,'f',8),
            QString::number(l.fixedFrame>=0 || (assets[l.original].document && assets[l.original].pages.isEmpty())?1:b-a)};
        args<<maskOptions(fx);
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

// Key times are relative to the block. The phase preserves the curve after a cut.
namespace {
struct Value {
    double value;
    QString expr;
};
Value parameter(const QVariantMap &fx,const QString &name,int frame,const QString &time) {
    auto keys=fx[name+"Keys"].toList();
    double base=std::clamp(fx.value(name,50).toDouble(),0.,100.)/100.;
    if (keys.isEmpty()) return {base,QString::number(base)};
    const int phase=fx["phase"].toInt();
    const auto curve=fx["curve"].toString();
    auto val=[&](int i){return std::clamp(keys[i].toMap()["value"].toDouble(),0.,name=="mx"?151.:100.)/100.;};
    auto at=[&](int i){return keys[i].toMap()["at"].toInt()-phase;};
    double value=val(keys.size()-1);
    QString expr=QString::number(value);
    for (int i=keys.size()-2;i>=0;--i) {
        const double a=val(i),d=val(i+1)-a;
        int n=std::max(1,at(i+1)-at(i));
        double t=std::clamp(double(frame-at(i))/n,0.,1.);
        QString u=QString("clip(((%1)-(%2))/%3,0,1)").arg(time).arg(at(i)).arg(n);
        if (curve=="hold") {t=0;u="0";}
        if (curve=="ease") {t=t*t*(3-2*t);u="("+u+")^2*(3-2*"+u+")";}
        if (curve=="in") {t=t*t;u="("+u+")^2";}
        if (curve=="out") {t=1-(1-t)*(1-t);u="(1-(1-"+u+")^2)";}
        if (frame<at(i+1)) value=a+d*t;
        if (!time.isEmpty()) expr=QString("if(lt(%1,%2),%3+(%4)*%5,%6)").arg(time).arg(at(i+1)).arg(a).arg(d).arg(u,expr);
    }
    return {value,expr};
}
Value weight(const QVariantMap &fx,int frame,const QString &time) {
    auto v=parameter(fx,"amount",frame,time);
    int fade=std::min(fx["fade"].toInt(),fx["length"].toInt()/2);
    if (fade>0) {
        v.value*=std::clamp(double(std::min(frame,fx["length"].toInt()-1-frame))/fade,0.,1.);
        v.expr=QString("(%1)*clip(min(%2,%3-(%2))/%4,0,1)").arg(v.expr,time).arg(fx["length"].toInt()-1).arg(fade);
    }
    return v;
}
bool adjustable(const QString &type) {
    static const QStringList names={"mono","negative","blur","pixel","warm","cold","light","contrast","darken","sepia","opacity","saturate","black","white"};
    return names.contains(type);
}
void composite(QImage &image,QImage original,const QVariantMap &fx,int t) {
    double strength=weight(fx,t,{}).value;
    const auto mask=fx["mask"].toString();
    if (mask.isEmpty() && strength>=1.) return;
    if (strength<=0.) {image=original;return;}
    original.convertTo(QImage::Format_RGBA8888);
    image.convertTo(QImage::Format_RGBA8888);
    const double cx=parameter(fx,"mx",t,{}).value,cy=parameter(fx,"my",t,{}).value;
    const double radius=std::max(.01,parameter(fx,"radius",t,{}).value*.5);
    const double feather=std::max(.001,fx["soft"].toDouble()/100.);
    bool inverse=fx["inverse"].toBool();
    for (int y=0;y<image.height();++y) {
        auto dst=image.scanLine(y);
        auto src=original.constScanLine(y);
        double dy=std::abs(y/double(image.height())-cy)/radius;
        for (int x=0;x<image.width();++x,dst+=4,src+=4) {
            double opacity=strength;
            if (!mask.isEmpty()) {
                double dx=std::abs(x/double(image.width())-cx)/radius;
                double d=mask=="ellipse"?std::sqrt(dx*dx+dy*dy):std::max(dx,dy);
                double coverage=std::clamp((1.-d)/feather,0.,1.);
                opacity*=inverse?1.-coverage:coverage;
            }
            for (int c=0;c<4;++c) dst[c]=qRound(src[c]+opacity*(dst[c]-src[c]));
        }
    }
}
}
void Editor::applyVisual(QImage &image,const Layer &l) const {
    if (image.isNull()) return;
    bool mirrored=false;
    for (const auto &v:effects) {
        auto fx=v.toMap();
        if (!matches(fx,l.lane,l.id) || !active(fx,pos)) continue;
        QString type=fx["type"].toString();
        double amount=fx["amount"].toInt()/100.;
        const bool blend=adjustable(type);
        QImage original=blend?image:QImage();
        if (blend) amount=1.;
        if (type=="white" || type=="black") image.fill(type=="white"?Qt::white:Qt::black);
        else if (type=="vertical") image=image.mirrored(false,true);
        else if (type=="pixel") {
            auto size=image.size();
            image=image.scaled(std::max(1,size.width()/16),std::max(1,size.height()/16),Qt::IgnoreAspectRatio,Qt::SmoothTransformation).scaled(size);
        }
        else if (type=="mirror") { image=image.mirrored(true,false);mirrored=!mirrored; }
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
        } else if (blend || type=="green") {
            const QColor key(fx.value("color","#00ff00").toString());
            image.convertTo(QImage::Format_RGBA8888);
            for (int y=0;y<image.height();++y) {
                auto p=image.scanLine(y);
                for (int x=0;x<image.width();++x,p+=4) {
                    int r=p[0],g=p[1],b=p[2];
                    if (type=="green") {
                        if (std::pow(r-key.red(),2)+std::pow(g-key.green(),2)+std::pow(b-key.blue(),2)<3*255*255*.36*amount*amount) p[3]=0;
                    } else if (type=="opacity") p[3]=0;
                    else if (type=="sepia") {
                        p[0]=std::min(255,qRound(.393*r+.769*g+.189*b));
                        p[1]=std::min(255,qRound(.349*r+.686*g+.168*b));
                        p[2]=std::min(255,qRound(.272*r+.534*g+.131*b));
                    } else {
                        int gray=qRound(.299*r+.587*g+.114*b);
                        for (int c=0;c<3;c++) {
                            int v=p[c];
                            if (type=="mono") v=gray;
                            else if (type=="light") v+=64;
                            else if (type=="darken") v-=64;
                            else if (type=="warm") v+=40*(1-c);
                            else if (type=="cold") v-=40*(1-c);
                            else if (type=="contrast") v=2*v-128;
                            else if (type=="saturate") v=2*v-gray;
                            p[c]=std::clamp(v,0,255);
                        }
                    }
                }
            }
        }
        if (blend) composite(image,original,fx,pos-fx["at"].toInt());
    }
}

QString Editor::videoEffects(const Layer &l,int begin,int duration,QStringList &args,QStringList &filters,int &inputIndex) const {
    QString chain,maskTransforms;
    for (const auto &v:effects) {
        auto fx=v.toMap();
        int a=fx["at"].toInt(), b=a+fx["length"].toInt();
        if (!matches(fx,l.lane,l.id) || b<=begin || a>=begin+duration) continue;
        QString type=fx["type"].toString(), filter;
        double amount=fx["amount"].toInt()/100.;
        const bool blend=adjustable(type);
        if (blend) amount=1.;
        if (type=="white") filter="lutrgb=r=255:g=255:b=255";
        if (type=="black") filter="lutrgb=r=0:g=0:b=0";
        if (type=="vertical") filter="vflip";
        if (type=="pixel") filter="pixelize=w=16:h=16";
        if (type=="opacity") filter="colorchannelmixer=aa=0";
        if (type=="warm") filter="lutrgb=r=val+40:b=val-40";
        if (type=="cold") filter="lutrgb=r=val-40:b=val+40";
        if (type=="contrast") filter="lutrgb=r=2*val-128:g=2*val-128:b=2*val-128";
        if (type=="light") filter="lutrgb=r=val+64:g=val+64:b=val+64";
        if (type=="darken") filter="lutrgb=r=val-64:g=val-64:b=val-64";
        if (type=="sepia") filter="colorchannelmixer=.393:.769:.189:0:.349:.686:.168:0:.272:.534:.131";
        if (type=="saturate") filter="hue=s=2";
        if (type=="mirror") filter="hflip";
        if (type=="mono") filter="hue=s="+QString::number(1.-amount);
        if (type=="negative") filter="negate";
        if (type=="green") filter="format=rgba,colorkey=0x"+QColor(fx.value("color","#00ff00").toString()).name().mid(1)+":"+QString::number(std::max(.01,.6*amount));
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
        if (blend) {
            QString prefix="ef"+QString::number(inputIndex)+"x"+QString::number(chain.size());
            const QString time="(N-1+("+QString::number(begin-a)+"))";
            auto alpha=weight(fx,0,time).expr;
            auto mask=fx["mask"].toString();
            if (!mask.isEmpty()) {
                auto dx="abs(X/W-("+parameter(fx,"mx",0,time).expr+"))";
                auto dy="abs(Y/H-("+parameter(fx,"my",0,time).expr+"))";
                auto radius="max(.01,("+parameter(fx,"radius",0,time).expr+")*.5)";
                auto d=mask=="ellipse"?"sqrt("+dx+"^2+"+dy+"^2)":"max("+dx+","+dy+")";
                auto coverage="clip((1-"+d+"/"+radius+")/"+QString::number(std::max(.001,fx["soft"].toDouble()/100.))+",0,1)";
                alpha="("+alpha+")*("+(fx["inverse"].toBool()?"1-":"")+coverage+")";
            }
            chain+="format=gbrap,split["+prefix+"a]["+prefix+"b];["+prefix+"b]"+filter+",format=gbrap["+prefix+"c];["+prefix+"a]["+prefix+"c]blend=all_expr='A+(B-A)*("+alpha+")':enable='between(n,"+QString::number(std::max(0,a-begin))+","+QString::number(b-begin-1)+")',";
            continue;
        }
        const auto gate=QString("enable='between(n,%1,%2)',").arg(std::max(0,a-begin)).arg(b-begin-1);
        if (type=="mirror") maskTransforms+="hflip="+gate;
        if (!filter.isEmpty()) chain+=filter+(filter.contains('=') && type!="cutout"?":":"=")+gate;
    }
    return chain;
}

void Editor::applySound(std::array<int,3200> &mix,const QString &owner) {
    if ((lastSoundFrame!=pos && lastSoundFrame+1!=pos) || lastSoundRevision!=revision) toneState.clear();
    lastSoundFrame=pos;
    lastSoundRevision=revision;
    for (int i=0;i<effects.size();++i) {
        auto fx=effects[i].toMap();
        if (fx["owner"].toString()!=owner || !active(fx,pos)) continue;
        QString type=fx["type"].toString();
        double amount=fx["amount"].toInt()/100.;
        amount=weight(fx,pos-fx["at"].toInt(),{}).value;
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
        double gain=type=="phase"?-1:type=="mute"?0:type=="quiet"?1-amount:type=="boost"?1+amount:1;
        if (gain==1 && type!="left" && type!="right") continue;
        double left=type=="right"?1-amount:gain, right=type=="left"?1-amount:gain;
        for (size_t i=0;i<mix.size();++i) mix[i]=qRound(std::clamp(mix[i]*(i%2?right:left),-1.e8,1.e8));
    }
}

QString Editor::soundEffects(int begin,const QString &owner) const {
    QString chain;
    for (const auto &v:effects) {
        auto fx=v.toMap();
        QString type=fx["type"].toString();
        int a=fx["at"].toInt()-begin, b=a+fx["length"].toInt();
        if (b<=0 || fx["disabled"].toBool() || fx["owner"].toString()!=owner) continue;
        double amount=fx["amount"].toInt()/100.;
        QString filter;
        if (type=="phase") filter="volume=-1";
        else if (type=="lowpass") filter="lowpass=f=1200:p=1";
        else if (type=="highpass") filter="highpass=f=120:p=1";
        else if (type=="monoAudio") filter="extrastereo=m=0";
        else if (type=="left" || type=="right") filter="stereotools=balance_out="+QString::number(type=="left"?-amount:amount);
        else if (type=="mute" || type=="quiet" || type=="boost")
            filter=type=="mute"?"volume=0":"volume='1"+QString(type=="quiet"?"-":"+")+"("+weight(fx,0,"(t*30-("+QString::number(a)+"))").expr+")':eval=frame";
        if (!filter.isEmpty()) chain+=QString(",%1:enable='gte(t,%2)*lt(t,%3)'").arg(filter).arg(a/30.,0,'f',8).arg(b/30.,0,'f',8);
    }
    if (!chain.isEmpty()) chain.prepend(",aresample=48000,asetnsamples=n=1600:p=0");
    return chain;
}
