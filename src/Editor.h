#pragma once
#include <array>
#include <QQuickPaintedItem>
#include <QImage>
#include <QCache>
#include <QProcess>
#include <QTimer>
#include <QSet>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>
#include <framework/mlt.h>
#include <windows.h>
#include <mmsystem.h>
#include <list>

class Editor : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QUrl importImage MEMBER importImage NOTIFY changed)
    Q_PROPERTY(QUrl importGray MEMBER importGray NOTIFY changed)
    Q_PROPERTY(double progress MEMBER progress NOTIFY changed)
    Q_PROPERTY(int monitorGain MEMBER monitorGain)
    Q_PROPERTY(bool repeatMonitor MEMBER repeatMonitor)
    Q_PROPERTY(double leftPeak MEMBER leftPeak NOTIFY changed)
    Q_PROPERTY(double rightPeak MEMBER rightPeak NOTIFY changed)
    Q_PROPERTY(bool tracking READ tracking NOTIFY changed)
    Q_PROPERTY(double level MEMBER level NOTIFY changed)
    Q_PROPERTY(QString speed MEMBER speed NOTIFY changed)
    Q_PROPERTY(int autosaveSeconds MEMBER autosaveSeconds)
    Q_PROPERTY(int previewPercent MEMBER previewPercent)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(QVariantList markers READ markers NOTIFY mediaChanged)
    Q_PROPERTY(QVariantMap trackFlags READ trackFlags NOTIFY mediaChanged)
    Q_PROPERTY(int revision MEMBER revision NOTIFY changed)
    Q_PROPERTY(bool analyzing READ analyzing NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int baseFrames MEMBER baseFrames NOTIFY mediaChanged)
    Q_PROPERTY(int cursor MEMBER pos NOTIFY changed)
    Q_PROPERTY(int first MEMBER start NOTIFY changed)
    Q_PROPERTY(int limit MEMBER end NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString description MEMBER detail NOTIFY changed)
    Q_PROPERTY(QString status MEMBER message NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool preparing READ preparing NOTIFY changed)
    Q_PROPERTY(bool recording READ recording NOTIFY changed)
    Q_PROPERTY(QList<int> segmentStarts READ segmentStarts NOTIFY segmentsChanged)
    Q_PROPERTY(bool linkedAudio MEMBER linkedAudio NOTIFY mediaChanged)
    Q_PROPERTY(bool audioOnly MEMBER audioOnly NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList audioTracks READ audioTracks NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList visualTracks READ visualTracks NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList library MEMBER library NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList effects READ effectList NOTIFY mediaChanged)
    Q_PROPERTY(bool masking READ masking NOTIFY changed)
    Q_PROPERTY(QVariantList captions MEMBER captions NOTIFY mediaChanged)
    Q_PROPERTY(QUrl thumbnail MEMBER thumbnail NOTIFY mediaChanged)
    Q_PROPERTY(QUrl linkedWave READ linkedWave NOTIFY mediaChanged)
public:
    bool dirty() const { return revision!=savedRevision; }
    QVariantList markers() const { return timelineMarkers; }
    QVariantMap trackFlags() const { return flags; }
    Q_INVOKABLE void setMarker(int frame,QString label);
    Q_INVOKABLE void toggleTrack(QString key,QString field);
    Q_INVOKABLE bool isLocked(QString id) const;
    Q_INVOKABLE bool prepareSound(QString file,int at,double begin,double finish,int tempo,int semitones);
    Q_INVOKABLE bool saveRecovery();
    explicit Editor(QQuickItem *parent=nullptr);
    ~Editor() override;
    void paint(QPainter *painter) override;
    QVariantList effectList() const { return effects; }
    bool masking() const { return maskJob.state()!=QProcess::NotRunning; }
    Q_INVOKABLE void configureEffect(int index,const QVariantMap &settings);
    bool tracking() const { return tracker.state()!=QProcess::NotRunning; }
    Q_INVOKABLE void trackMask(int index,bool face);
    Q_INVOKABLE void stopTracking() { if (tracking()) tracker.kill(); }
    Q_INVOKABLE bool transition(int lane,int at,int span,QString kind);
    Q_INVOKABLE void effectThumbnail(Editor *source,QString type,int intensity);
    Q_INVOKABLE void previewSetting(int index,QString key,int value);
    Q_INVOKABLE QString sampleColor(double x,double y) const;
    Q_INVOKABLE void loopAudio(int index,int repeats);
    Q_INVOKABLE void archiveEffect(int index);
    Q_INVOKABLE void cloneEffect(int index);
    Q_INVOKABLE void orderEffect(int index,int direction);
    Q_INVOKABLE void attachEffect(QString type,int at,int length,int lane,int amount,QString owner);
    Q_INVOKABLE void splitEffect(int index,int frame);
    Q_INVOKABLE void editEffect(int index,QString type,int at,int length,int lane,int amount);
    Q_INVOKABLE bool audition(const QString &path);
    Q_INVOKABLE bool dropSound(const QString &path,int at);
    int count() const { return frames; }
    QImage currentFrame() const { return picture; }
    bool playing() const { return timer.isActive(); }
    bool analyzing() const {return !analysisPath.isEmpty();}
    Q_INVOKABLE void queueSource(const QUrl &url);
    Q_INVOKABLE void hoverPreview(const QUrl &url,int frame);
    Q_INVOKABLE bool eraseClips(const QStringList &ids,bool ripple);
    Q_INVOKABLE bool removeAsset(const QUrl &url);
    Q_INVOKABLE bool trashProject(const QUrl &url);
    Q_INVOKABLE bool available(const QUrl &url) const;
    Q_INVOKABLE bool relink(const QUrl &url,const QUrl &replacement);
    Q_INVOKABLE int uses(const QUrl &url) const;
    Q_INVOKABLE void openLocal(const QUrl &url,bool folder);
    Q_INVOKABLE void audioSettings(bool visual,int index,int gain,int fade,int fadeOut=-1);
    bool busy() const { return soundBake.state()!=QProcess::NotRunning || analyzing() || !temporary.isEmpty() || speech.state()!=QProcess::NotRunning; }
    bool preparing() const { return !pendingSource.isEmpty(); }
    bool recording() const {return recorder.state()!=QProcess::NotRunning;}
    Q_INVOKABLE QVariantMap captureDevices() const;
    Q_INVOKABLE bool record(const QString &mode,const QString &camera,const QString &micro,const QUrl &file);
    Q_INVOKABLE void finishRecording();
    QString name() const;
    QVariantList audioTracks() const;
    QVariantList visualTracks() const;
    Q_INVOKABLE void moveTrack(bool visual, int index, int frame);
    Q_INVOKABLE void removeVisual(int index);
    Q_INVOKABLE void moveSelection(const QStringList &ids,int delta);
    Q_INVOKABLE void splitAudio(int index,int frame);
    Q_INVOKABLE void splitVisual(int index,int frame);
    Q_INVOKABLE void splitPreview();
    QUrl linkedWave() const { return waves.value(source); }
    Q_INVOKABLE void removeAudio(int index);
    QList<int> segmentStarts() const { return boundaries; }
    Q_INVOKABLE void selectAt(int frame);
    Q_INVOKABLE void splitAt(int frame);
    Q_INVOKABLE bool open(const QUrl &url);
    Q_INVOKABLE bool importSource(const QUrl &url);
    Q_INVOKABLE bool placeSource(const QUrl &url,int frame);
    Q_INVOKABLE QString insertSelection(const QVariantList &selection,int frame,int lane);
    Q_INVOKABLE bool insertSource(const QUrl &url,int frame,int lane);
    Q_INVOKABLE bool placePage(const QUrl &url,int page,int frame,int lane=0);
    Q_INVOKABLE bool previewAsset(const QUrl &url,Editor *monitor);
    Q_INVOKABLE void copyClip(bool visual,int index);
    Q_INVOKABLE void pasteClip(int frame);
    Q_INVOKABLE void relocateVisual(int index,int frame,int lane);
    Q_INVOKABLE void rippleRemove(int index);
    Q_INVOKABLE bool saveProject(const QUrl &url,bool portable=false);
    Q_INVOKABLE bool openProjectWindow(const QUrl &url);
    bool loadProject(const QString &path);
    Q_INVOKABLE void detachAudio(int index);
    Q_INVOKABLE void trimClip(bool visual,int index,bool left,int delta);
    Q_INVOKABLE void undoEdit(bool redo);
    Q_INVOKABLE void raiseLayer(int index,int direction);
    Q_INVOKABLE void setCaption(int index,const QString &text,int at,int length,bool subtitle);
    Q_INVOKABLE void removeCaption(int index);
    Q_INVOKABLE bool importSrt(const QUrl &file);
    Q_INVOKABLE void transcribe();
    Q_INVOKABLE void generateMedia(const QUrl &asset,const QUrl &destination,bool animated,bool motion=false);
    Q_INVOKABLE QStringList treatments(bool audio) const;
    Q_INVOKABLE void processMedia(const QUrl &source,const QUrl &destination,bool audio,int preset,double amount);
    Q_INVOKABLE void effectMedia(const QUrl &asset,const QUrl &destination,double speed,double saturation,double contrast);
    Q_INVOKABLE void fadeClip(bool visual,int index,int frames);
    Q_INVOKABLE void applyTemplate(int type);
    Q_INVOKABLE QUrl recoveryFolder() const;
    Q_INVOKABLE void seek(int frame);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void mark(bool entry);
    Q_INVOKABLE bool render(const QUrl &destination,bool full=false,int width=0,int height=0,int fps=30,int mbps=8,bool hdrOutput=false);
    Q_INVOKABLE void adjustTrack(bool visual,int index,int percentage);
    Q_INVOKABLE void previewTransform(int index,double x,double y,int size,int rotation,int crop);
    Q_INVOKABLE void transformClip(int index,double x,double y,int size,int rotation,int opacity,int crop);
    Q_INVOKABLE void cancel();
signals:
    void previewReady(QUrl url,int frame,QUrl image);
    void missingSource(const QString &path);
    void replacementChosen(const QUrl &path);
    void libraryChanged();
    void mediaChanged();
    void segmentsChanged();
    void changed();
#ifdef LOGIXEL_UI_TESTS
    void audioSubmitted(int peak);
#endif
    void rendered(bool ok);
    void prepared(bool ok);
private:
    struct Packet { QByteArray bytes; WAVEHDR header{}; };
    void stop();
    bool loadVideo(const QString &path, const QString &original, int w, int h, const QString &codec,
                   bool audio, bool soundOnly=false, bool document=false);
    bool addAudio(const QString &path);
    void prepareWave(const QString &path);
    QHash<QString,QUrl> waves;
    QSet<QString> pendingWaves, silentSources, failedWaves;
    QStringList queuedWaves;
    int runningWaves=0;
    void startWave();
    struct Sound { QString path; mlt_producer reader; int length; int offset=0; int gain=100; int in=0; int fade=0,fadeOut=0; QString id=QUuid::createUuid().toString(); };
    struct Layer {
        QString path, name;
        mlt_profile profile;
        mlt_producer reader;
        int length, offset;
        bool audio;
        QUrl thumb;
        int in=0;
        int size=100;
        QString original;
        double x=0.5,y=0.5;
        int rotation=0,opacity=100,crop=0;
        int lane=0;
        int fixedFrame=-1;
        int fade=0,fadeOut=0,gain=100;
        QString id=QUuid::createUuid().toString();
    };
    QList<Layer> layers;
    QVariantList library,publishedLibrary;
    QHash<QString,int> references;
    QHash<QString,QVariant> removedMedia;
    int monitorGain=100;
    bool repeatMonitor=false;
    QVariantList captions, effects;
    QProcess maskJob,tracker;
    double leftPeak=0,rightPeak=0;
    QHash<QString,int> masksReady;
    QString currentMask;
    bool ensureMasks();
    QString maskPath(const Layer&,const QVariantMap&) const;
    void applyVisual(QImage&,const Layer&) const;
    QHash<int,std::array<double,2>> toneState;
    int lastSoundFrame=-1,lastSoundRevision=-1;
    void applySound(std::array<int,3200>&,const QString &owner={});
    void syncEffects();
    void divideAttachments(const QString &owner,const QString &right,int frame);
    QVariantList clipboardEffects;
    QVariantMap savedEffect;
    QString videoEffects(const Layer&,int,int,QStringList&,QStringList&,int&) const;
    QString soundEffects(int,const QString &owner={}) const;
    QHash<QString,QImage> captionImages;
    QString captionFile(const QVariantMap &caption);
    bool ensureCanvas();
    struct Asset {QString path,codec; int w,h; bool audio,soundOnly,document; QVariantList pages;};
    QHash<QString,Asset> assets;
    bool cataloguing=false,pendingMotion=false;
    QJsonObject snapshot() const;
    bool restore(const QJsonObject &state);
    bool restoring=false;
    QJsonObject clipboardClip;
    bool clipboardVisual=false;
    QList<QJsonObject> past,future;
    void checkpoint();
    QTimer autosave;
    int savedRevision=0, autosaveSeconds=5, previewPercent=100;
    QVariantList timelineMarkers;
    QVariantMap flags;
    static QString laneKey(int lane) {return "v:"+QString::number(lane);}
    bool flag(const QString &key,const QString &name) const {return flags.value(key).toMap().value(name).toBool();}
    bool audible(const QString &key) const;
    bool anySolo=false;
    void refreshSolo();
    void scheduleRecovery();
    QProcess soundBake;
    QSet<QString> sdrProxies;
    QString recoveryFile;
    void remember(const QString &path,const QUrl &image);
    int baseFrames=0;
    void updateDuration();
    QList<Sound> sounds;
    mlt_profile soundProfile{};
    bool linkedAudio=false, audioOnly=false, pendingAudio=false, pendingDocument=false;
    QString exportSource;
    QUrl thumbnail;
    void sendAudio(mlt_frame frame);
    bool showFrame(bool sound);
    void finish(bool success);
    void error(const QString &text);
    mlt_profile profile{};
    mlt_producer producer{};
    int frames=0, pos=0, start=0, end=0;
    QList<int> boundaries;
    QList<QPair<int, int>> ranges;
    int selected = 0;
    QString source, detail, message, temporary, target;
    QTemporaryDir proxyDir;
    QString pendingSource, proxy, pendingCodec;
    int pendingWidth=0, pendingHeight=0, pendingFrames=0;
    int renderFrames=0;
    bool cancelled=false, hdr=false;
    QByteArray diagnostics;
    QTimer timer;
    QUrl importImage,importGray;
    double progress=-1,level=0;
    int revision=0;
    QString speed,analysisPath;
    QProcess analysis,hover;
    QByteArray inspected;
    QString thumbnailPath;
    bool thumbnailStage=false;
    bool readStreams(const QString &path,const QByteArray &json);
    QProcess encoder;
    QProcess speech;
    QString speechWav;
    bool generating=false;
    QProcess recorder;
    QString captureTarget,captureTemp;
    int voicePosition=-1;
    QCache<QString,QImage> pausedFrames{12*1024};
    QImage picture;
    HWAVEOUT device{};
    std::list<Packet> packets;
};
