#pragma once
#include <QQuickPaintedItem>
#include <QImage>
#include <QProcess>
#include <QTimer>
#include <QSet>
#include <QTemporaryDir>
#include <QUrl>
#include <framework/mlt.h>
#include <windows.h>
#include <mmsystem.h>
#include <list>

class Editor : public QQuickPaintedItem {
    Q_OBJECT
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
    Q_PROPERTY(QList<int> segmentStarts READ segmentStarts NOTIFY segmentsChanged)
    Q_PROPERTY(bool linkedAudio MEMBER linkedAudio NOTIFY mediaChanged)
    Q_PROPERTY(bool audioOnly MEMBER audioOnly NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList audioTracks READ audioTracks NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList visualTracks READ visualTracks NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList library MEMBER library NOTIFY mediaChanged)
    Q_PROPERTY(QUrl thumbnail MEMBER thumbnail NOTIFY mediaChanged)
    Q_PROPERTY(QUrl linkedWave READ linkedWave NOTIFY mediaChanged)
public:
    explicit Editor(QQuickItem *parent=nullptr);
    ~Editor() override;
    void paint(QPainter *painter) override;
    int count() const { return frames; }
    QImage currentFrame() const { return picture; }
    bool playing() const { return timer.isActive(); }
    bool busy() const { return !temporary.isEmpty(); }
    bool preparing() const { return !pendingSource.isEmpty(); }
    QString name() const;
    QVariantList audioTracks() const;
    QVariantList visualTracks() const;
    Q_INVOKABLE void moveTrack(bool visual, int index, int frame);
    Q_INVOKABLE void removeVisual(int index);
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
    Q_INVOKABLE void seek(int frame);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void mark(bool entry);
    Q_INVOKABLE bool render(const QUrl &destination,bool full=false);
    Q_INVOKABLE void adjustTrack(bool visual,int index,int percentage);
    Q_INVOKABLE void cancel();
signals:
    void mediaChanged();
    void segmentsChanged();
    void changed();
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
    QSet<QString> pendingWaves;
    struct Sound { QString path; mlt_producer reader; int length; int offset=0; int gain=100; };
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
    };
    QList<Layer> layers;
    QVariantList library;
    struct Asset {QString path,codec; int w,h; bool audio,soundOnly,document;};
    QHash<QString,Asset> assets;
    bool cataloguing=false;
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
    QProcess encoder;
    QImage picture;
    HWAVEOUT device{};
    std::list<Packet> packets;
};
