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

#include "core/Document.h"

struct RenderResult {
    QImage image;                       // device pixels, one image pixel per device pixel
    QHash<quint64, QRect> rects;        // screen rectangle of each element, by uid
    QStringList problems;               // what the runtime reported
};

class Renderer {
public:
    static Renderer &instance();

    RenderResult render(const Document &doc);

private:
    Renderer() = default;
    bool prepare(int width, int height);

    int m_w = 0, m_h = 0;
    QImage m_frame;
    bool m_ready = false;
};
