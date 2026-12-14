#pragma once
#include <QQuickPaintedItem>
#include <QImage>
#include <QProcess>
#include <QTimer>
#include <QTemporaryDir>
#include <QUrl>
#include <framework/mlt.h>
#include <windows.h>
#include <mmsystem.h>
#include <list>

class Editor : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int cursor MEMBER pos NOTIFY changed)
    Q_PROPERTY(int first MEMBER start NOTIFY changed)
    Q_PROPERTY(int limit MEMBER end NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString description MEMBER detail NOTIFY changed)
    Q_PROPERTY(QString status MEMBER message NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool preparing READ preparing NOTIFY changed)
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
    Q_INVOKABLE bool open(const QUrl &url);
    Q_INVOKABLE void seek(int frame);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void mark(bool entry);
    Q_INVOKABLE bool render(const QUrl &destination);
    Q_INVOKABLE void cancel();
signals:
    void changed();
    void rendered(bool ok);
    void prepared(bool ok);
private:
    struct Packet { QByteArray bytes; WAVEHDR header{}; };
    void stop();
    bool loadVideo(const QString &path, const QString &original, int w, int h, const QString &codec);
    void sendAudio(mlt_frame frame);
    bool showFrame(bool sound);
    void finish(bool success);
    void error(const QString &text);
    mlt_profile profile{};
    mlt_producer producer{};
    int frames=0, pos=0, start=0, end=0;
    QString source, detail, message, temporary, target;
    QTemporaryDir proxyDir;
    QString pendingSource, proxy, pendingCodec;
    int pendingWidth=0, pendingHeight=0, pendingFrames=0;
    bool cancelled=false, hdr=false;
    QByteArray diagnostics;
    QTimer timer;
    QProcess encoder;
    QImage picture;
    HWAVEOUT device{};
    std::list<Packet> packets;
};
