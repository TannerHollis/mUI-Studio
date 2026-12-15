// Draws a document with the real mgui library and the real XML runtime.
//
// The library keeps one global instance, so there is one Renderer, and it must
// be used from one thread. Each call loads the document into a screen the size
// of the simulated device, draws one frame, and reads back where every element
// ended up. What you see on the canvas is what the device draws.
#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QImage>
#include <QRect>
#include <QTemporaryDir>
#include <memory>
#include <vector>

#include "core/Document.h"
#include "core/Project.h"

// One drawn frame and what the runtime said about it.
struct RenderResult {
    QImage image;                       // device pixels, one image pixel per device pixel
    QHash<quint64, QRect> rects;        // screen rectangle of each element, by uid
    QStringList problems;               // what the runtime reported
};

// Draws documents. GUI thread only, because the library has one global screen.
class Renderer : public QObject {
    Q_OBJECT
public:
    // The one renderer.
    static Renderer &instance();

    // The project whose images and fonts the canvas draws. Pass null for none. The renderer
    // bakes each resource the first time it is needed, and again when its file or settings change.
    void setProject(const Project *project) { m_project = project; }

    // Draws the document at its device size and returns the frame and the rectangle of every element. A resource that
    // is still baking is drawn when it is ready, and `assetsChanged()` says so.
    RenderResult render(const Document &doc);

    // Loads a packed document the way a device does, with `mg_rt_load_packed()` from memory, and draws it.
    // `problems` tells you if the decoder refused it. There are no element rectangles.
    RenderResult renderPacked(const QByteArray &packed, const DeviceSettings &device);

    // How a resource of the project is doing, for the badge on an element that uses it.
    struct ResourceStatus {
        enum State { Ready, Baking, Failed, Unknown } state = Unknown;      // Unknown: the project has no such resource
        QString reason;                                                      // for Failed and Unknown
    };
    ResourceStatus status(const QString &resourceName) const;

    // A baked image (`kind` is 'i') or font ('f') of the project, or null if there is none by that name.
    const void *asset(char kind, const char *name) const;

    // Waits, with the event loop running, until every resource that was started has finished.
    // The canvas never calls this. Tests and tools that need the final picture do.
    bool waitForAssets(int timeoutMs);

    // Drops every baked resource from memory (the copies on disk stay). The next render bakes or loads again.
    void forgetAssets();

signals:
    // A resource finished baking, or failed to. The canvas should draw again.
    void assetsChanged();

private:
    Renderer() = default;
    QString resourceKey(const Resource &r) const;
    void startBake(const Resource &r, const QString &key, const QString &baker);
    bool prepare(int width, int height);
    QStringList refreshAssets();

    int m_w = 0, m_h = 0;
    QImage m_frame;
    bool m_ready = false;
    const Project *m_project = nullptr;
    struct Baked;
    std::vector<std::shared_ptr<Baked>> m_baked, m_retired;
    QHash<QString, std::shared_ptr<Baked>> m_cache;       // by resourceKey
    QHash<QString, QString> m_failed;                     // resourceKey -> why
    QSet<QString> m_pending;
    int m_jobs = 0;
    std::unique_ptr<QTemporaryDir> m_tmp;
};
