// Draws a document with the real mgui library and the real XML runtime.
//
// The library keeps one global instance, so there is one Renderer, and it must
// be used from one thread. Each call loads the document into a screen the size
// of the simulated device, draws one frame, and reads back where every element
// ended up. What you see on the canvas is what the device draws.
#pragma once

#include <QHash>
#include <QImage>
#include <QRect>
#include <QTemporaryDir>
#include <memory>
#include <vector>

#include "core/Document.h"
#include "core/Project.h"

struct RenderResult {
    QImage image;                       // device pixels, one image pixel per device pixel
    QHash<quint64, QRect> rects;        // screen rectangle of each element, by uid
    QStringList problems;               // what the runtime reported
};

class Renderer {
public:
    static Renderer &instance();

    // The project whose images and fonts the canvas draws. Pass null for none. The renderer
    // bakes each resource the first time it is needed, and again when its file or settings change.
    void setProject(const Project *project) { m_project = project; }

    RenderResult render(const Document &doc);

    // A baked image (`kind` is 'i') or font ('f') of the project, or null if there is none by that name.
    const void *asset(char kind, const char *name) const;

private:
    Renderer() = default;
    bool prepare(int width, int height);
    QStringList refreshAssets();

    int m_w = 0, m_h = 0;
    QImage m_frame;
    bool m_ready = false;
    const Project *m_project = nullptr;
    struct Baked;
    std::vector<std::shared_ptr<Baked>> m_baked, m_retired;
    QString m_assetKey;
    std::unique_ptr<QTemporaryDir> m_tmp;
};
