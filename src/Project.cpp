#include "Editor.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QPainter>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>

QJsonObject Editor::snapshot() const {
    QJsonArray sources, clips, audio;
    for (const auto &item : library)
        sources.append(item.toMap().value("url").toUrl().toLocalFile());
    for (const auto &l : layers)
        clips.append(QJsonObject{{"id",l.id},{"source",l.original},{"at",l.offset},{"in",l.in},{"length",l.length},
                                 {"gain",l.gain},{"audio",l.audio},{"size",l.size},{"x",l.x},{"y",l.y},{"rotation",l.rotation},{"opacity",l.opacity},{"crop",l.crop},{"lane",l.lane},{"fixedFrame",l.fixedFrame},{"fade",l.fade},{"fadeOut",l.fadeOut}});
    for (const auto &s : sounds)
        audio.append(QJsonObject{{"id",s.id},{"source",s.path},{"at",s.offset},{"in",s.in},{"length",s.length},{"gain",s.gain},{"fade",s.fade},{"fadeOut",s.fadeOut}});
    return {{"markers",QJsonArray::fromVariantList(timelineMarkers)},{"tracks",QJsonObject::fromVariantMap(flags)},{"version",1},{"sources",sources},{"visual",clips},{"audio",audio},
            {"effects",QJsonArray::fromVariantList(effects)},{"captions",QJsonArray::fromVariantList(captions)},{"cursor",pos},{"first",start},{"limit",end}};
}

QUrl Editor::recoveryFolder() const {
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/Recovery");
}

void Editor::checkpoint() {
    if (restoring || baseFrames) return;
    ++revision;
    past.append(snapshot());
    if (past.size()>80) past.removeFirst();
    future.clear();
    scheduleRecovery();
}

bool Editor::saveProject(const QUrl &url,bool portable) {
    if (busy() || !url.isLocalFile()) return false;
    const QFileInfo target(url.toLocalFile());
    if (assets.contains(target.absoluteFilePath())) {error("Impossible de remplacer un média source.");return false;}
    auto doc=snapshot();
    QJsonObject paths;
    QDir dir=target.dir();
    QString mediaDir=target.completeBaseName()+"-media-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (portable && !dir.mkdir(mediaDir)) {error("Impossible de créer le dossier média."); return false;}
    int number=0;
    for (const auto source : doc["sources"].toArray()) {
        QString path=source.toString();
        QString relative=dir.relativeFilePath(path);
        if (portable) {
            relative=mediaDir+"/"+QString::number(++number)+"-"+QFileInfo(path).fileName();
            if (!QFile::copy(path,dir.filePath(relative))) {error("Copie impossible : "+path); return false;}
        }
        paths.insert(path,relative);
    }
    doc.insert("paths",paths);
    QSaveFile file(target.absoluteFilePath());
    const auto bytes=QJsonDocument(doc).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        error("Échec de l’enregistrement : "+file.errorString()); return false;
    }
    if (target.absoluteFilePath()!=recoveryFile) {savedRevision=revision; message="Projet enregistré · "+target.fileName(); emit changed();}
    return true;
}

bool Editor::openProjectWindow(const QUrl &url) {
    return url.isLocalFile() && QProcess::startDetached(QCoreApplication::applicationFilePath(),{"--project",url.toLocalFile()});
}

bool Editor::loadProject(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {error(file.errorString()); return false;}
    auto doc=QJsonDocument::fromJson(file.readAll()).object();
    if (doc["version"].toInt()!=1 || !doc["sources"].isArray()) {error("Format de projet inconnu."); return false;}
    QHash<QString,QString> resolved;
    restoring=true;
    for (auto v : doc["sources"].toArray()) {
        QString key=v.toString();
        QString local=QDir::cleanPath(QFileInfo(path).dir().absoluteFilePath(doc["paths"].toObject()[key].toString(key)));
        if (!QFileInfo::exists(local)) local=key;
        if (!QFileInfo(local).isFile()) {
            QEventLoop wait;
            auto c=connect(this,&Editor::replacementChosen,&wait,[&](const QUrl &url){local=url.toLocalFile(); wait.quit();});
            emit missingSource(key); wait.exec(); disconnect(c);
            if (!QFileInfo(local).isFile()) {restoring=false; error("Ouverture interrompue : "+key); return false;}
        }
        QEventLoop loop;
        auto connection=connect(this,&Editor::prepared,&loop,[&](bool ok){loop.exit(ok?0:1);});
        bool ok=importSource(QUrl::fromLocalFile(local));
        if (ok && preparing()) ok=loop.exec()==0;
        disconnect(connection);
        if (!ok) {restoring=false; return false;}
        resolved.insert(key,local);
    }
    for (QString field : {"visual","audio"}) {
        QJsonArray list;
        for (auto v : doc[field].toArray()) {
            auto c=v.toObject(); c["source"]=resolved.value(c["source"].toString()); list.append(c);
        }
        doc[field]=list;
    }
    doc["sources"]=snapshot()["sources"];
    bool ok=restore(doc);
    restoring=false; past.clear(); future.clear();
    if (!ok) error("Le projet contient un clip illisible.");
    return ok;
}

bool Editor::restore(const QJsonObject &state) {
    stop();
    for (const auto &l:layers) {mlt_producer_close(l.reader); mlt_profile_close(l.profile);}
    for (const auto &s:sounds) mlt_producer_close(s.reader);
    layers.clear(); sounds.clear(); frames=pos=start=end=selected=0;
    timelineMarkers=state["markers"].toArray().toVariantList();
    flags=state["tracks"].toObject().toVariantMap();
    effects.clear();
    for (const auto &v:state["effects"].toArray()) {
        auto m=v.toObject();
        int before=effects.size();
        editEffect(-1,m["type"].toString(),m["at"].toInt(),m["length"].toInt(),m["lane"].toInt(),m["amount"].toInt());
        if (effects.size()>before) {
            auto item=effects.last().toMap();
            for (auto it=m.begin();it!=m.end();++it) if (!item.contains(it.key()) || it.key()=="id") item[it.key()]=it.value().toVariant();
            effects.last()=item;
        }
    }
    captions=state["captions"].toArray().toVariantList();
    if (!captions.isEmpty() && !ensureCanvas()) return false;
    boundaries={0}; ranges={{0,0}};
    for (QString field : {"visual","audio"}) {
        for (auto v : state[field].toArray()) {
            const auto c=v.toObject();
            auto key=c["source"].toString();
            int offset=c["at"].toInt(-1), length=c["length"].toInt(), in=c["in"].toInt();
            if (!assets.contains(key) || offset<0 || in<0 || length<=0 || qint64(offset)+length>INT_MAX || qint64(in)+length>INT_MAX) return false;
            if (field=="visual" || assets[key].soundOnly || !producer) {
                if (!placeSource(QUrl::fromLocalFile(key),offset)) return false;
                if (field=="audio" && !assets[key].soundOnly) removeVisual(layers.size()-1);
            }
            if (field=="visual") {
                if (layers.isEmpty()) return false;
                auto &l=layers.last(); l.in=in; l.length=length; l.size=std::clamp(c["size"].toInt(100),10,100); l.audio=c["audio"].toBool();
                l.x=std::clamp(c["x"].toDouble(.5),0.,1.); l.y=std::clamp(c["y"].toDouble(.5),0.,1.);
                l.rotation=std::clamp(c["rotation"].toInt(),-180,180); l.opacity=std::clamp(c["opacity"].toInt(100),0,100); l.crop=std::clamp(c["crop"].toInt(),0,90);
                if (assets[key].document) {
                    l.fixedFrame=std::clamp(c["fixedFrame"].toInt(-1),-1,mlt_producer_get_length(l.reader)-1);
                    const auto pages=assets[key].pages;
                    if (l.fixedFrame>=0 && l.fixedFrame/150<pages.size()) l.thumb=pages.at(l.fixedFrame/150).toUrl();
                }
                l.id=c["id"].toString(l.id); l.lane=c["lane"].toInt(l.lane);
                l.gain=std::clamp(c["gain"].toInt(100),0,200);
                l.fade=std::clamp(c["fade"].toInt(),0,length/2);
                l.fadeOut=std::clamp(c["fadeOut"].toInt(l.fade),0,length/2);
            } else {
                if (!assets[key].soundOnly && !addAudio(key)) return false;
                auto &s=sounds.last(); s.in=in; s.offset=offset; s.length=length; s.gain=std::clamp(c["gain"].toInt(100),0,200);
                s.id=c["id"].toString(s.id); s.fade=std::clamp(c["fade"].toInt(),0,length/2);
                s.fadeOut=std::clamp(c["fadeOut"].toInt(s.fade),0,length/2);
            }
        }
    }
    updateDuration();
    if (frames) {
        start=std::clamp(state["first"].toInt(),0,frames-1);
        end=std::clamp(state["limit"].toInt(frames),start+1,frames);
        ranges={{start,end}}; seek(state["cursor"].toInt());
    } else {picture={}; update();}
    emit mediaChanged(); emit segmentsChanged(); emit changed(); return true;
}

void Editor::undoEdit(bool redo) {
    auto &from=redo?future:past;
    auto &to=redo?past:future;
    if (busy() || restoring || from.isEmpty()) return;
    ++revision;
    auto target=from.takeLast();
    auto current=snapshot();
    const bool libraryOnly=target.contains("removedMedia");
    if (libraryOnly) {
        const auto key=target.take("removedMedia").toString();
        current["removedMedia"]=key;
        if (target["sources"].toArray().contains(key)) {
            if (removedMedia.contains(key)) library.append(removedMedia.take(key));
        } else {
            for (int i=0;i<library.size();++i)
                if (library[i].toMap()["url"].toUrl().toLocalFile()==key)
                    removedMedia.insert(key,library.takeAt(i));
        }
    }
    to.append(current);
    if (libraryOnly) {
        scheduleRecovery();
        emit mediaChanged(); emit changed();
        return;
    }
    restoring=true;
    bool ok=restore(target); restoring=false;
    if (!ok) error("Impossible de restaurer cette modification.");
    scheduleRecovery();
}

void Editor::detachAudio(int i) {
    if (!restoring && i>=0 && (i<layers.size() && flag(laneKey(layers[i].lane),"locked"))) return;
    if (busy() || i<0 || i>=layers.size() || !layers[i].audio) return;
    checkpoint(); stop();
    auto &l=layers[i];
    if (!addAudio(l.original)) return;
    auto &s=sounds.last(); s.offset=l.offset; s.length=l.length; s.in=l.in; s.gain=l.gain; s.fade=l.fade; s.fadeOut=l.fadeOut; l.audio=false;
    for (auto &v:effects) {
        auto fx=v.toMap();
        const QStringList audioTypes={"mute","quiet","boost","lowpass","highpass","monoAudio","left","right","phase"};
        if (fx["owner"]==l.id && audioTypes.contains(fx["type"].toString())) {
            fx["owner"]=s.id;v=fx;
        }
    }
    updateDuration(); emit mediaChanged(); emit changed();
}

void Editor::trimClip(bool visual,int i,bool left,int delta) {
    if (!restoring && i>=0 && (visual ? i<layers.size() && flag(laneKey(layers[i].lane),"locked") : i<sounds.size() && flag(sounds[i].id,"locked"))) return;
    if (busy() || !delta || i<0 || i>=(visual?layers.size():sounds.size())) return;
    auto trim=[&](auto &clip){
        int max=mlt_producer_get_length(clip.reader)-clip.in;
        if (left) delta=std::clamp(delta,-std::min(clip.offset,clip.in),clip.length-1);
        else {
            if (visual && assets[layers[i].original].document) max=30*3600*12;
            delta=std::clamp(delta,1-clip.length,max-clip.length);
        }
        if (visual) for (const auto &other:layers) {
            if (other.id==clip.id || other.lane!=layers[i].lane) continue;
            if (left && other.offset+other.length<=clip.offset)
                delta=std::max(delta,other.offset+other.length-clip.offset);
            if (!left && other.offset>=clip.offset+clip.length)
                delta=std::min(delta,other.offset-clip.offset-clip.length);
        }
        if (!delta) return;
        checkpoint();
        if (left) {clip.in+=delta; clip.offset+=delta; clip.length-=delta;}
        else clip.length+=delta;
        clip.fade=std::min(clip.fade,clip.length/2);clip.fadeOut=std::min(clip.fadeOut,clip.length/2);
    };
    stop(); if (visual) trim(layers[i]); else trim(sounds[i]);
    updateDuration(); if (frames) showFrame(false); emit mediaChanged(); emit changed();
}

void Editor::raiseLayer(int i,int direction) {
    if (!restoring && i>=0 && (i<layers.size() && flag(laneKey(layers[i].lane),"locked"))) return;
    if (busy() || i<0 || i>=layers.size()) return;
    const int lane=layers[i].lane;
    int next=lane;
    for (const auto &l:layers) {
        if (direction>0 && l.lane>lane && (next==lane || l.lane<next)) next=l.lane;
        if (direction<0 && l.lane<lane && (next==lane || l.lane>next)) next=l.lane;
    }
    if (next==lane || flag(laneKey(next),"locked")) return;
    checkpoint();
    const auto old=flags.take(laneKey(lane));
    const auto other=flags.take(laneKey(next));
    if (old.isValid()) flags[laneKey(next)]=old;
    if (other.isValid()) flags[laneKey(lane)]=other;
    for (auto &l:layers) {if (l.lane==lane) l.lane=next; else if (l.lane==next) l.lane=lane;}
    std::stable_sort(layers.begin(),layers.end(),[](const auto &a,const auto &b){return a.lane<b.lane;});
    showFrame(false); emit mediaChanged(); emit changed();
}
QString Editor::insertSelection(const QVariantList &selection,int frame,int lane) {
    if (busy() || restoring || baseFrames || frame<0 || selection.isEmpty()) return {};
    qint64 limit=std::max(frame,frames);
    for (const auto &value:selection) {
        const auto item=value.toMap();
        const auto url=item["url"].toUrl();
        if (!assets.contains(url.toLocalFile()) || removedMedia.contains(url.toLocalFile()) || !available(url)) {
            error("Un média est introuvable. Retrouvez le fichier dans la bibliothèque.");
            return {};
        }
        limit+=item["frames"].toInt();
        if (limit>INT_MAX) return {};
    }
    const auto previousFuture=future;
    checkpoint();
    restoring=true;
    QString inserted;
    for (const auto &value:selection) {
        const auto item=value.toMap();
        const auto url=item["url"].toUrl();
        const bool ok=item.contains("page")?placePage(url,item["page"].toInt(),frame,lane):insertSource(url,frame,lane);
        if (!ok) {
            restore(past.takeLast());
            restoring=false; future=previousFuture;
            error("Dépôt interrompu. Vérifiez les fichiers sélectionnés.");
            return {};
        }
        if (assets[url.toLocalFile()].soundOnly) inserted=sounds.last().id;
        else {
            for (const auto &clip:layers)
                if (clip.offset==frame && clip.lane==lane) inserted=clip.id;
        }
        frame+=item["frames"].toInt();
    }
    restoring=false;
    emit mediaChanged();
    return inserted;
}
bool Editor::insertSource(const QUrl &url,int frame,int lane) {
    if ((!assets.value(url.toLocalFile()).soundOnly && flag(laneKey(lane),"locked")) || !placeSource(url,frame)) return false;
    if (assets[url.toLocalFile()].soundOnly) return true;
    const bool previous=restoring; restoring=true;
    relocateVisual(layers.size()-1,frame,lane); restoring=previous;
    return true;
}
bool Editor::placePage(const QUrl &url,int page,int frame,int lane) {
    if (flag(laneKey(lane),"locked") || page<0 || page>=assets.value(url.toLocalFile()).pages.size() || !placeSource(url,frame)) return false;
    auto &l=layers.last();
    l.fixedFrame=std::min(page*150,l.length-1);
    l.length=150;
    l.thumb=assets[url.toLocalFile()].pages.value(page,l.thumb).toUrl();
    const bool previous=restoring; restoring=true;
    relocateVisual(layers.size()-1,frame,lane); restoring=previous;
    return true;
}
void Editor::relocateVisual(int index,int frame,int lane) {
    if (busy() || index<0 || index>=layers.size() || flag(laneKey(lane),"locked") || (!restoring && isLocked(layers[index].id))) return;
    frame=std::max(0,frame); checkpoint(); stop();
    const bool previous=restoring; restoring=true;
    auto clip=layers.takeAt(index);
    bool insert=false;
    for (const auto &l:layers) if (l.lane==lane && l.offset<frame+clip.length && frame<l.offset+l.length) insert=true;
    for (int i=0;i<layers.size();++i) {
        const auto &l=layers[i];
        if (l.lane==lane && l.offset<frame && l.offset+l.length>frame) {splitVisual(i,frame);break;}
    }
    if (insert) for (auto &l:layers) if (l.lane==lane && l.offset>=frame) l.offset+=clip.length;
    clip.lane=lane;clip.offset=frame;layers.append(clip);
    std::stable_sort(layers.begin(),layers.end(),[](const auto &a,const auto &b){return a.lane<b.lane;});
    restoring=previous;updateDuration();seek(frame);emit mediaChanged();
}
void Editor::rippleRemove(int i) {
    if (!restoring && i>=0 && (i<layers.size() && flag(laneKey(layers[i].lane),"locked"))) return;
    if (busy() || i<0 || i>=layers.size()) return;
    checkpoint(); restoring=true;
    const auto clip=layers[i]; removeVisual(i);
    for (auto &l:layers) if (l.lane==clip.lane && l.offset>=clip.offset+clip.length) l.offset-=clip.length;
    restoring=false;updateDuration();if (frames) showFrame(false);emit mediaChanged();emit changed();
}
bool Editor::previewAsset(const QUrl &url,Editor *monitor) {
    const auto key=url.toLocalFile();
    if (!monitor || monitor==this || !assets.contains(key)) return false;
    stop(); emit changed();
    const auto a=assets.value(key);
    monitor->stop();
    if (monitor->producer) {mlt_producer_close(monitor->producer);monitor->producer=nullptr;}
    monitor->audioOnly=false;
    // The catalog owns its prepared source, including converted pages and HDR proxies.
    return monitor->loadVideo(a.path,a.path,a.w,a.h,a.codec,a.audio,a.soundOnly);
}
void Editor::archiveEffect(int index) {
    if (index>=0 && index<effects.size()) savedEffect=effects[index].toMap();
}

void Editor::loopAudio(int i,int repeats) {
    if (!restoring && i>=0 && (i<sounds.size() && flag(sounds[i].id,"locked"))) return;
    if (busy() || i<0 || i>=sounds.size() || repeats<1 || repeats>32) return;
    auto doc=snapshot();
    auto tracks=doc["audio"].toArray(),blocks=doc["effects"].toArray();
    const auto source=tracks[i].toObject();
    int frames=source["length"].toInt();
    if (qint64(source["at"].toInt())+qint64(frames)*(repeats+1)>INT_MAX) return;
    for (int n=1;n<=repeats;++n) {
        auto clip=source;
        auto id=QUuid::createUuid().toString();
        clip["id"]=id;clip["at"]=source["at"].toInt()+n*frames;tracks.append(clip);
        for (auto v:effects) {
            auto f=v.toMap();
            if (f["owner"].toString()!=source["id"].toString()) continue;
            f["owner"]=id;f["id"]=QUuid::createUuid().toString();
            f["at"]=f["at"].toInt()+n*frames;f["anchor"]=f["anchor"].toInt()+n*frames;
            blocks.append(QJsonObject::fromVariantMap(f));
        }
    }
    doc["audio"]=tracks;doc["effects"]=blocks;doc["limit"]=std::max(doc["limit"].toInt(),source["at"].toInt()+(repeats+1)*frames);
    checkpoint();restoring=true;
    if (!restore(doc)) {restore(past.takeLast());error("Répétition impossible.");}
    restoring=false;
}

void Editor::copyClip(bool visual,int i) {
    const auto clips=snapshot()[visual?"visual":"audio"].toArray();
    if (i<0 || i>=clips.size()) return;
    savedEffect.clear();
    clipboardEffects.clear();
    for (auto v:effects) if (v.toMap()["owner"].toString()==clips[i].toObject()["id"].toString()) clipboardEffects<<v;
    clipboardVisual=visual; clipboardClip=clips[i].toObject();
}
void Editor::pasteClip(int frame) {
    if (!busy() && !savedEffect.isEmpty() && frame>=0 && frame<frames) {
        auto fx=savedEffect;fx["id"]=QUuid::createUuid().toString();fx["at"]=frame;
        fx["length"]=std::min(frames-frame,fx["length"].toInt());
        fx.remove("owner");fx.remove("anchor");
        checkpoint();effects.append(fx);showFrame(false);emit mediaChanged();emit changed();return;
    }
    if (clipboardClip.isEmpty() || removedMedia.contains(clipboardClip["source"].toString()) || busy()) return;
    auto c=clipboardClip; c["id"]=QUuid::createUuid().toString(); c["at"]=std::max(0,frame);
    auto doc=snapshot();
    const QString key=clipboardVisual?"visual":"audio";
    auto list=doc[key].toArray();
    if (clipboardVisual) {
        int lane=0; for (const auto &l:layers) lane=std::max(lane,l.lane+1);
        c["lane"]=lane;
    }
    list.append(c);doc[key]=list;
    auto attached=doc["effects"].toArray();
    for (auto v:clipboardEffects) {
        auto fx=v.toMap();
        fx["at"]=fx["at"].toInt()+c["at"].toInt()-clipboardClip["at"].toInt();
        fx["anchor"]=c["at"].toInt()-c["in"].toInt();fx["lane"]=c["lane"].toInt();
        fx["owner"]=c["id"].toString();fx["id"]=QUuid::createUuid().toString();
        attached.append(QJsonObject::fromVariantMap(fx));
    }
    doc["effects"]=attached;
    checkpoint();restoring=true;const bool ok=restore(doc);restoring=false;
    if (!ok) error("Collage impossible.");
}
void Editor::previewTransform(int i,double x,double y,int size,int rotation,int crop) {
    if (!restoring && i>=0 && (i<layers.size() && flag(laneKey(layers[i].lane),"locked"))) return;
    if (busy() || i<0 || i>=layers.size()) return;
    if (playing()) {stop();emit changed();}
    // The preview uses the same compositor, without committing intermediate states.
    auto &layer=layers[i];
    const auto saved=layer;
    layer.x=std::clamp(x,0.,1.); layer.y=std::clamp(y,0.,1.);
    layer.size=std::clamp(size,10,100);
    layer.rotation=std::clamp(rotation,-180,180);
    layer.crop=std::clamp(crop,0,90);
    showFrame(false);
    layer=saved;
}
void Editor::transformClip(int i,double x,double y,int size,int rotation,int opacity,int crop) {
    if (!restoring && i>=0 && (i<layers.size() && flag(laneKey(layers[i].lane),"locked"))) return;
    if (busy() || i<0 || i>=layers.size()) return;
    checkpoint(); auto &l=layers[i];
    l.x=std::clamp(x,0.,1.); l.y=std::clamp(y,0.,1.); l.size=std::clamp(size,10,100);
    l.rotation=std::clamp(rotation,-180,180); l.opacity=std::clamp(opacity,0,100); l.crop=std::clamp(crop,0,90);
    showFrame(false); emit mediaChanged(); emit changed();
}
void Editor::fadeClip(bool visual,int i,int count) {
    if (!restoring && i>=0 && (visual ? i<layers.size() && flag(laneKey(layers[i].lane),"locked") : i<sounds.size() && flag(sounds[i].id,"locked"))) return;
    if (busy() || i<0 || i>=(visual?layers.size():sounds.size())) return;
    checkpoint();
    if (visual) layers[i].fadeOut=layers[i].fade=std::clamp(count,0,layers[i].length/2);
    else sounds[i].fadeOut=sounds[i].fade=std::clamp(count,0,sounds[i].length/2);
    showFrame(false);emit changed();
}
void Editor::applyTemplate(int type) {
    if (busy() || !ensureCanvas()) return;
    const int frame=pos;
    checkpoint(); restoring=true;
    if (type==0) {
        setCaption(-1,"Titre du reportage",frame,90,false);
        setCaption(-1,"Nom de la personne · Lieu",frame+90,120,true);
    } else {
        setCaption(-1,"Chapitre 1",frame,60,false);
        setCaption(-1,"Chapitre 2",frame+150,60,false);
        setCaption(-1,"Générique",frame+300,90,false);
    }
    restoring=false;
}
QString Editor::captionFile(const QVariantMap &c) {
    bool sub=c["subtitle"].toBool();
    const auto text=c["text"].toString();
    const QString key=proxyDir.filePath(QString::fromLatin1(QCryptographicHash::hash((sub?"s"+text:"t"+text).toUtf8(),QCryptographicHash::Sha256).toHex())+".png");
    if (captionImages.contains(key)) return key;
    if (captionImages.size()>=8) captionImages.erase(captionImages.begin());
    if (QFileInfo::exists(key)) {captionImages.insert(key,QImage(key)); return key;}
    QImage image(960,540,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image); QFont f("Segoe UI"); f.setPixelSize(sub?27:52); f.setBold(true); p.setFont(f);
    QRect box=sub?QRect(45,318,870,190):QRect(45,40,870,460);
    int flags=Qt::AlignHCenter|Qt::TextWordWrap|(sub?Qt::AlignBottom:Qt::AlignVCenter);
    p.setPen(Qt::black); p.drawText(box.translated(2,2),flags,text);
    p.setPen(Qt::white); p.drawText(box,flags,text); p.end();
    image.save(key); captionImages.insert(key,image); return key;
}
void Editor::setCaption(int i,const QString &text,int at,int length,bool sub) {
    if (busy() || i < -1 || i>=captions.size() || at<0 || length<=0 || qint64(at)+length>INT_MAX || text.trimmed().isEmpty() || !ensureCanvas()) return;
    checkpoint();
    QVariantMap c{{"text",text},{"at",at},{"length",length},{"subtitle",sub}};
    if (i<0) captions.append(c); else captions[i]=c;
    updateDuration(); showFrame(false); emit changed(); emit mediaChanged();
}
void Editor::removeCaption(int i) {
    if (busy() || i<0 || i>=captions.size()) return;
    checkpoint(); captions.removeAt(i); updateDuration(); showFrame(false); emit changed(); emit mediaChanged();
}
bool Editor::importSrt(const QUrl &url) {
    QFile file(url.toLocalFile());
    if (busy() || !file.open(QIODevice::ReadOnly)) return false;
    auto content=QString::fromUtf8(file.readAll()).replace("\r","");
    QRegularExpression cue("(\\d{2}):(\\d{2}):(\\d{2})[,.](\\d{3}) --> (\\d{2}):(\\d{2}):(\\d{2})[,.](\\d{3})[^\\n]*\\n([\\s\\S]+?)(?=\\n\\s*\\n|$)");
    auto matches=cue.globalMatch(content); QVariantList items;
    while (matches.hasNext()) {
        auto m=matches.next();
        auto frame=[&](int n){return qRound(30*(3600*m.captured(n).toInt()+60*m.captured(n+1).toInt()+m.captured(n+2).toInt()+m.captured(n+3).toInt()/1000.));};
        const int at=frame(1),len=frame(5)-at;
        if (len>0) items.append(QVariantMap{{"text",m.captured(9).trimmed()},{"at",at},{"length",len},{"subtitle",true}});
    }
    if (items.isEmpty() || !ensureCanvas()) {error("Aucun sous-titre lisible."); return false;}
    checkpoint(); captions.append(items); updateDuration(); showFrame(false); emit mediaChanged(); emit changed(); return true;
}

int Editor::uses(const QUrl &url) const {
    return references.value(url.toLocalFile());
}

bool Editor::removeAsset(const QUrl &url) {
    if (busy() || restoring || baseFrames || uses(url) || recording()) return false;
    for (int i=0;i<library.size();++i) {
        if (library[i].toMap()["url"].toUrl()!=url) continue;
        checkpoint();
        past.last()["removedMedia"]=url.toLocalFile();
        removedMedia.insert(url.toLocalFile(),library.takeAt(i));
        emit mediaChanged(); emit changed();
        return true;
    }
    return false;
}

bool Editor::trashProject(const QUrl &url) {
    const auto path=url.toLocalFile();
    QFile project(path);
    if (busy() || !url.isLocalFile() || !path.endsWith(".logixel",Qt::CaseInsensitive)
        || QFileInfo(path).isSymLink() || !project.open(QIODevice::ReadOnly)) return false;
    const auto doc=QJsonDocument::fromJson(project.readAll()).object();
    project.close();
    if (!doc["sources"].isArray() || !doc["visual"].isArray() || doc["version"].toInt()!=1) return false;
    return QFile::moveToTrash(path);
}

bool Editor::eraseClips(const QStringList &ids,bool ripple) {
    if (busy() || restoring || ids.isEmpty() || baseFrames) return false;
    int found=0;
    for (const auto &l:layers) if (ids.contains(l.id)) ++found;
    for (const auto &s:sounds) if (ids.contains(s.id)) ++found;
    for (const auto &id:ids) if (isLocked(id)) return false;
    if (found!=ids.size()) return false;
    checkpoint(); stop();
    for (int i=layers.size()-1;i>=0;--i) {
        if (!ids.contains(layers[i].id)) continue;
        const auto clip=layers.takeAt(i);
        if (ripple) for (auto &other:layers)
            if (other.lane==clip.lane && other.offset>=clip.offset+clip.length)
                other.offset-=clip.length;
        mlt_producer_close(clip.reader); mlt_profile_close(clip.profile);
    }
    for (int i=sounds.size()-1;i>=0;--i)
        if (ids.contains(sounds[i].id)) mlt_producer_close(sounds.takeAt(i).reader);
    updateDuration();
    if (frames) showFrame(false);
    else {picture={}; update();}
    emit mediaChanged(); emit changed();
    return true;
}

void Editor::audioSettings(bool visual,int index,int gain,int fade,int fadeOut) {
    if (!restoring && index>=0 && (visual ? index<layers.size() && flag(laneKey(layers[index].lane),"locked") : index<sounds.size() && flag(sounds[index].id,"locked"))) return;
    if (busy() || index<0 || index>=(visual?layers.size():sounds.size())) return;
    checkpoint();
    auto apply=[&](auto &clip){
        clip.gain=std::clamp(gain,0,200);
        clip.fade=std::clamp(fade,0,clip.length/2);
        clip.fadeOut=std::clamp(fadeOut<0?fade:fadeOut,0,clip.length/2);
    };
    if (visual) apply(layers[index]); else apply(sounds[index]);
    showFrame(false); emit mediaChanged(); emit changed();
}

bool Editor::available(const QUrl &url) const {
    return QFileInfo(url.toLocalFile()).isFile();
}

bool Editor::relink(const QUrl &url,const QUrl &replacement) {
    if (busy() || restoring || available(url) || !available(replacement)) return false;
    const auto old=url.toLocalFile(), next=replacement.toLocalFile();
    if (!assets.contains(old) || assets.contains(next)) return false;
    const auto before=snapshot();
    QEventLoop loop;
    auto done=connect(this,&Editor::prepared,&loop,[&](bool ok){loop.exit(ok?0:1);});
    bool ok=importSource(replacement);
    if (ok && preparing()) ok=loop.exec()==0;
    disconnect(done);
    if (!ok) return false;
    const auto previous=assets.value(old), replacementAsset=assets.value(next);
    auto discard=[&]{
        assets.remove(next);
        library.removeIf([&](const QVariant &entry){return entry.toMap()["url"].toUrl()==replacement;});
        emit mediaChanged();
    };
    if (previous.soundOnly!=replacementAsset.soundOnly || previous.document!=replacementAsset.document ||
        (previous.audio && !replacementAsset.audio)) {
        discard();
        error("Type ou piste audio incompatible.");
        return false;
    }
    const int length=library.last().toMap()["frames"].toInt();
    auto doc=before;
    for (QString field:{"visual","audio"}) {
        QJsonArray mapped;
        for (auto value:doc[field].toArray()) {
            auto clip=value.toObject();
            if (clip["source"].toString()==old) {
                const int required=previous.document?clip["fixedFrame"].toInt(-1)+1:
                    clip["in"].toInt()+clip["length"].toInt();
                if (required>length) {
                    discard(); error("La nouvelle source est trop courte."); return false;
                }
                clip["source"]=next;
            }
            mapped.append(clip);
        }
        doc[field]=mapped;
    }
    // Open every reader before replacing the live montage. A missing original may
    // still be playable through an existing handle and cannot be reopened on error.
    Editor staged;
    staged.restoring=true;
    staged.assets=assets;
    staged.library=library;
    if (!staged.restore(doc)) {discard();return false;}
    stop();
    layers.swap(staged.layers);
    sounds.swap(staged.sounds);
    std::swap(soundProfile,staged.soundProfile);
    library.removeIf([&](const QVariant &entry){return entry.toMap()["url"].toUrl()==url;});
    assets.remove(old);
    if (replacementAsset.audio) prepareWave(next);
    clipboardClip={}; past.clear(); future.clear(); ++revision;
    if (frames) showFrame(false);
    scheduleRecovery();
    emit mediaChanged(); emit changed();
    return true;
}
