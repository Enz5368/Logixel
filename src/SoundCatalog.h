#pragma once
#include <QObject>
#include <QProcess>
#include <QUrl>

class SoundCatalog : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString failure MEMBER failure NOTIFY changed)
public:
    SoundCatalog();
    ~SoundCatalog() override;
    QVariantList items() const { return entries; }
    bool running() const { return job.state()!=QProcess::NotRunning; }
    Q_INVOKABLE void scan(const QUrl &extra);
signals:
    void changed();
private:
    QProcess job;
    QVariantList entries;
    QString failure;
};
