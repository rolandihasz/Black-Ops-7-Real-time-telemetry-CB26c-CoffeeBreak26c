#include "dshow_capture.h"

#include <vector>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <thread>
#include <cstring>
#include <QElapsedTimer>
#include <QDebug>
#include <QMutex>

static int r_table[256];
static int g_table_u[256];
static int g_table_v[256];
static int b_table[256];
static uint8_t clamp_table[1024];

static void initTables()
{
    static bool inited = false;
    if (inited) return;
    for (int i = 0; i < 256; ++i) {
        int d = i - 128;
        r_table[i] = (409 * d + 128) >> 8;
        g_table_u[i] = (100 * d) >> 8;
        g_table_v[i] = (208 * d) >> 8;
        b_table[i] = (516 * d + 128) >> 8;
    }
    for (int i = -512; i < 512; ++i) {
        clamp_table[i + 512] = static_cast<uint8_t>(std::clamp(i, 0, 255));
    }
    inited = true;
}

static QImage fastNv12ToRgb(const uint8_t *nv12, int width, int height)
{
    initTables();
    QImage image(width, height, QImage::Format_RGB32);
    const uint8_t *yPlane = nv12;
    const uint8_t *uvPlane = nv12 + width * height;

    for (int y = 0; y < height; ++y) {
        uint32_t *scanLine = reinterpret_cast<uint32_t*>(image.scanLine(y));
        const uint8_t *yLine = yPlane + y * width;
        const uint8_t *uvLine = uvPlane + (y / 2) * width;

        for (int x = 0; x < width; ++x) {
            int yVal = yLine[x];
            int uvIdx = (x & ~1);
            int uVal = uvLine[uvIdx];
            int vVal = uvLine[uvIdx + 1];

            int r = clamp_table[yVal + r_table[vVal] + 512];
            int g = clamp_table[yVal - g_table_u[uVal] - g_table_v[vVal] + 512];
            int b = clamp_table[yVal + b_table[uVal] + 512];

            scanLine[x] = 0xFF000000 | (r << 16) | (g << 8) | b;
        }
    }
    return image;
}

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define STRSAFE_NO_DEPRECATE
#include <windows.h>
#include <dshow.h>

#ifndef __ISampleGrabberCB_INTERFACE_DEFINED__
#define __ISampleGrabberCB_INTERFACE_DEFINED__
static const IID IID_ISampleGrabberCB =
    { 0x0579154A, 0x2B53, 0x4994, { 0xB0, 0xD0, 0xE7, 0x73, 0x14, 0x8E, 0xFF, 0x85 } };

MIDL_INTERFACE("0579154A-2B53-4994-B0D0-E773148EFF85")
ISampleGrabberCB : public IUnknown
{
public:
    virtual HRESULT STDMETHODCALLTYPE SampleCB(double SampleTime, IMediaSample *pSample) = 0;
    virtual HRESULT STDMETHODCALLTYPE BufferCB(double SampleTime, BYTE *pBuffer, long BufferLen) = 0;
};
#endif

#ifndef __ISampleGrabber_INTERFACE_DEFINED__
#define __ISampleGrabber_INTERFACE_DEFINED__
static const IID IID_ISampleGrabber =
    { 0x6B652FFF, 0x11FE, 0x4FCE, { 0x92, 0xAD, 0x02, 0x66, 0xB5, 0xD7, 0xC7, 0x8F } };

MIDL_INTERFACE("6B652FFF-11FE-4fce-92AD-0266B5D7C78F")
ISampleGrabber : public IUnknown
{
public:
    virtual HRESULT STDMETHODCALLTYPE SetOneShot(BOOL OneShot) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMediaType(const AM_MEDIA_TYPE *pType) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetConnectedMediaType(AM_MEDIA_TYPE *pType) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBufferSamples(BOOL BufferThem) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentBuffer(long *pBufferSize, long *pBuffer) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSample(IMediaSample **ppSample) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCallback(ISampleGrabberCB *pCallback, long WhichMethodToCallback) = 0;
};
#endif

static const CLSID CLSID_SampleGrabber_Local = 
    { 0xC1F400A0, 0x3F08, 0x11d3, { 0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37 } };

static const CLSID CLSID_NullRenderer_Local = 
    { 0xC1F400A4, 0x3F08, 0x11d3, { 0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37 } };

static const GUID MEDIASUBTYPE_NV12_Local = 
    { 0x3231564E, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };

class DirectShowCallback : public ISampleGrabberCB
{
public:
    DirectShowCapture *parentCapture = nullptr;
    int width = 1920;
    int height = 1080;
    QElapsedTimer throttleTimer;
    long frameCounter = 0;
    int intervalMs = 15; // Target 60 FPS live streaming (~16ms)
    int targetFps = 60;

    DirectShowCallback() {
        throttleTimer.start();
    }

    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override {
        if (riid == IID_ISampleGrabberCB || riid == IID_IUnknown) {
            *ppv = static_cast<ISampleGrabberCB*>(this);
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP SampleCB(double, IMediaSample *) override { return S_OK; }

    STDMETHODIMP BufferCB(double, BYTE *pBuffer, long BufferLen) override {
        if (!parentCapture || !pBuffer) return S_OK;

        // Deliver at up to target FPS (e.g. 60 FPS live video stream)
        if (intervalMs > 0 && throttleTimer.elapsed() < intervalMs) {
            return S_OK;
        }
        throttleTimer.restart();

        if (BufferLen == width * height * 3 / 2) {
            QImage img = fastNv12ToRgb(pBuffer, width, height);
            emit parentCapture->frameReady(img);
        } else if (BufferLen == width * height * 3) {
            QImage img(pBuffer, width, height, width * 3, QImage::Format_BGR888);
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
            emit parentCapture->frameReady(img.mirrored(false, true));
#ifdef __clang__
#pragma clang diagnostic pop
#endif
        }

        if (++frameCounter == 1) {
            emit parentCapture->statusMessage(QStringLiteral("DirectShow: Live 60 FPS video stream active (%1x%2)")
                                              .arg(width).arg(height));
        }
        return S_OK;
    }
};

class DirectShowCaptureWorker
{
public:
    IGraphBuilder *graph = nullptr;
    ICaptureGraphBuilder2 *builder = nullptr;
    IMediaControl *control = nullptr;
    IBaseFilter *srcFilter = nullptr;
    IBaseFilter *grabberFilter = nullptr;
    ISampleGrabber *sampleGrabber = nullptr;
    IBaseFilter *nullRenderer = nullptr;
    DirectShowCallback callback;
    bool isRunning = false;
    bool comInitialized = false;

    ~DirectShowCaptureWorker() {
        cleanup();
    }

    void cleanup() {
        if (control) {
            control->Stop();
            control->Release();
            control = nullptr;
        }
        if (sampleGrabber) {
            sampleGrabber->SetCallback(nullptr, 0);
            sampleGrabber->Release();
            sampleGrabber = nullptr;
        }
        if (grabberFilter) {
            grabberFilter->Release();
            grabberFilter = nullptr;
        }
        if (nullRenderer) {
            nullRenderer->Release();
            nullRenderer = nullptr;
        }
        if (srcFilter) {
            srcFilter->Release();
            srcFilter = nullptr;
        }
        if (builder) {
            builder->Release();
            builder = nullptr;
        }
        if (graph) {
            graph->Release();
            graph = nullptr;
        }
        if (comInitialized) {
            CoUninitialize();
            comInitialized = false;
        }
        isRunning = false;
    }
};
#else
#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <linux/videodev2.h>

static QImage fastYuyvToRgb(const uint8_t *yuyv, int width, int height)
{
    initTables();
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        uint32_t *scanLine = reinterpret_cast<uint32_t*>(image.scanLine(y));
        const uint8_t *row = yuyv + y * width * 2;
        for (int x = 0; x < width; x += 2) {
            int y0 = row[x * 2 + 0];
            int u  = row[x * 2 + 1];
            int y1 = row[x * 2 + 2];
            int v  = row[x * 2 + 3];

            int rDiff = r_table[v];
            int gDiff = g_table_u[u] + g_table_v[v];
            int bDiff = b_table[u];

            int r0 = clamp_table[y0 + rDiff + 512];
            int g0 = clamp_table[y0 - gDiff + 512];
            int b0 = clamp_table[y0 + bDiff + 512];
            scanLine[x] = 0xFF000000 | (r0 << 16) | (g0 << 8) | b0;

            if (x + 1 < width) {
                int r1 = clamp_table[y1 + rDiff + 512];
                int g1 = clamp_table[y1 - gDiff + 512];
                int b1 = clamp_table[y1 + bDiff + 512];
                scanLine[x + 1] = 0xFF000000 | (r1 << 16) | (g1 << 8) | b1;
            }
        }
    }
    return image;
}

static QImage fastYuv420ToRgb(const uint8_t *yuv, int width, int height)
{
    initTables();
    QImage image(width, height, QImage::Format_RGB32);
    const uint8_t *yPlane = yuv;
    const uint8_t *uPlane = yuv + width * height;
    const uint8_t *vPlane = uPlane + (width / 2) * (height / 2);

    for (int y = 0; y < height; ++y) {
        uint32_t *scanLine = reinterpret_cast<uint32_t*>(image.scanLine(y));
        const uint8_t *yLine = yPlane + y * width;
        const uint8_t *uLine = uPlane + (y / 2) * (width / 2);
        const uint8_t *vLine = vPlane + (y / 2) * (width / 2);

        for (int x = 0; x < width; ++x) {
            int yVal = yLine[x];
            int uVal = uLine[x / 2];
            int vVal = vLine[x / 2];

            int r = clamp_table[yVal + r_table[vVal] + 512];
            int g = clamp_table[yVal - g_table_u[uVal] - g_table_v[vVal] + 512];
            int b = clamp_table[yVal + b_table[uVal] + 512];

            scanLine[x] = 0xFF000000 | (r << 16) | (g << 8) | b;
        }
    }
    return image;
}
#endif

class DirectShowCaptureWorker
{
public:
    struct {
        DirectShowCapture *parentCapture = nullptr;
        int width = 1920;
        int height = 1080;
        uint32_t pixfmt = 0;
        std::atomic<int> intervalMs{15};
        std::atomic<int> targetFps{60};
    } callback;

    std::atomic<bool> isRunning{false};
    std::atomic<bool> stopRequested{false};
    std::thread captureThread;
    int fd = -1;

    struct MmapBuffer {
        void *start = nullptr;
        size_t length = 0;
    };
    std::vector<MmapBuffer> buffers;

    ~DirectShowCaptureWorker() {
        cleanup();
    }

    void cleanup() {
        stopRequested = true;
        if (captureThread.joinable()) {
            captureThread.join();
        }
#ifdef Q_OS_LINUX
        if (fd >= 0) {
            enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            ioctl(fd, VIDIOC_STREAMOFF, &type);
        }
        for (auto &b : buffers) {
            if (b.start && b.start != MAP_FAILED) {
                munmap(b.start, b.length);
            }
        }
        buffers.clear();
        if (fd >= 0) {
            close(fd);
            fd = -1;
        }
#endif
        isRunning = false;
        stopRequested = false;
    }
};
#endif

DirectShowCapture::DirectShowCapture(QObject *parent)
    : QObject(parent), m_worker(new DirectShowCaptureWorker())
{
    m_worker->callback.parentCapture = this;
}

DirectShowCapture::~DirectShowCapture()
{
    stop();
    delete m_worker;
}

bool DirectShowCapture::isRunning() const
{
    return m_worker && m_worker->isRunning;
}

void DirectShowCapture::setTargetFps(int fps)
{
    if (m_worker) {
        m_worker->callback.targetFps = fps;
        if (fps >= 60 || fps <= 0) m_worker->callback.intervalMs = 0; // unlimited 60 FPS
        else m_worker->callback.intervalMs = 1000 / fps;
    }
}

int DirectShowCapture::targetFps() const
{
    return m_worker ? static_cast<int>(m_worker->callback.targetFps) : 60;
}

void DirectShowCapture::stop()
{
    if (m_worker) {
        m_worker->cleanup();
    }
}

bool DirectShowCapture::start(const QString &preferredDeviceName)
{
    stop();

#if defined(Q_OS_LINUX)
    QString selectedDevPath;
    QString selectedDevName;

    for (int i = 0; i < 16; ++i) {
        QString devPath = QStringLiteral("/dev/video%1").arg(i);
        int testFd = open(devPath.toLocal8Bit().constData(), O_RDWR | O_NONBLOCK);
        if (testFd < 0) continue;

        struct v4l2_capability cap;
        std::memset(&cap, 0, sizeof(cap));
        if (ioctl(testFd, VIDIOC_QUERYCAP, &cap) == 0) {
            uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
            if ((caps & V4L2_CAP_VIDEO_CAPTURE) && (caps & V4L2_CAP_STREAMING)) {
                QString cardName = QString::fromUtf8(reinterpret_cast<const char*>(cap.card));
                qInfo() << "V4L2: Found capture device:" << devPath << "-" << cardName;
                if (selectedDevPath.isEmpty() ||
                    cardName.contains(preferredDeviceName, Qt::CaseInsensitive) ||
                    cardName.contains(QStringLiteral("OBS"), Qt::CaseInsensitive)) {
                    selectedDevPath = devPath;
                    selectedDevName = cardName;
                    if (cardName.contains(preferredDeviceName, Qt::CaseInsensitive) ||
                        cardName.contains(QStringLiteral("OBS"), Qt::CaseInsensitive)) {
                        close(testFd);
                        break;
                    }
                }
            }
        }
        close(testFd);
    }

    if (selectedDevPath.isEmpty()) {
        return false;
    }

    int fd = open(selectedDevPath.toLocal8Bit().constData(), O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        return false;
    }
    m_worker->fd = fd;

    struct v4l2_format fmt;
    std::memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(fd, VIDIOC_G_FMT, &fmt) < 0) {
        fmt.fmt.pix.width = 1920;
        fmt.fmt.pix.height = 1080;
        fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        fmt.fmt.pix.field = V4L2_FIELD_NONE;
        if (ioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
            m_worker->cleanup();
            return false;
        }
    }

    uint32_t pixfmt = fmt.fmt.pix.pixelformat;
    if (pixfmt != V4L2_PIX_FMT_YUYV && pixfmt != V4L2_PIX_FMT_NV12 &&
        pixfmt != V4L2_PIX_FMT_YUV420 && pixfmt != V4L2_PIX_FMT_RGB24 &&
        pixfmt != V4L2_PIX_FMT_BGR24) {
        fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        if (ioctl(fd, VIDIOC_S_FMT, &fmt) == 0) {
            pixfmt = fmt.fmt.pix.pixelformat;
        }
    }

    int width = static_cast<int>(fmt.fmt.pix.width);
    int height = static_cast<int>(fmt.fmt.pix.height);
    if (width <= 0 || height <= 0) {
        m_worker->cleanup();
        return false;
    }

    m_worker->callback.width = width;
    m_worker->callback.height = height;
    m_worker->callback.pixfmt = pixfmt;

    struct v4l2_requestbuffers req;
    std::memset(&req, 0, sizeof(req));
    req.count = 4;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (ioctl(fd, VIDIOC_REQBUFS, &req) < 0 || req.count < 1) {
        m_worker->cleanup();
        return false;
    }

    m_worker->buffers.resize(req.count);
    for (uint32_t i = 0; i < req.count; ++i) {
        struct v4l2_buffer buf;
        std::memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (ioctl(fd, VIDIOC_QUERYBUF, &buf) < 0) {
            m_worker->cleanup();
            return false;
        }
        m_worker->buffers[i].length = buf.length;
        m_worker->buffers[i].start = mmap(NULL, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, buf.m.offset);
        if (m_worker->buffers[i].start == MAP_FAILED) {
            m_worker->cleanup();
            return false;
        }
        if (ioctl(fd, VIDIOC_QBUF, &buf) < 0) {
            m_worker->cleanup();
            return false;
        }
    }

    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(fd, VIDIOC_STREAMON, &type) < 0) {
        m_worker->cleanup();
        return false;
    }

    m_worker->isRunning = true;
    m_worker->stopRequested = false;

    DirectShowCaptureWorker *worker = m_worker;
    m_worker->captureThread = std::thread([this, worker]() {
        QElapsedTimer throttleTimer;
        throttleTimer.start();

        while (!worker->stopRequested) {
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(worker->fd, &fds);

            struct timeval tv;
            tv.tv_sec = 0;
            tv.tv_usec = 100000; // 100 ms poll timeout

            int r = select(worker->fd + 1, &fds, NULL, NULL, &tv);
            if (r <= 0 || worker->stopRequested) continue;

            struct v4l2_buffer buf;
            std::memset(&buf, 0, sizeof(buf));
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;

            if (ioctl(worker->fd, VIDIOC_DQBUF, &buf) < 0) {
                continue;
            }

            int interval = worker->callback.intervalMs.load();
            if (interval <= 0 || throttleTimer.elapsed() >= interval) {
                throttleTimer.restart();
                const uint8_t *data = static_cast<const uint8_t*>(worker->buffers[buf.index].start);
                int w = worker->callback.width;
                int h = worker->callback.height;
                uint32_t pf = worker->callback.pixfmt;
                QImage img;

                if (pf == V4L2_PIX_FMT_YUYV && buf.bytesused >= static_cast<uint32_t>(w * h * 2)) {
                    img = fastYuyvToRgb(data, w, h);
                } else if (pf == V4L2_PIX_FMT_NV12 && buf.bytesused >= static_cast<uint32_t>(w * h * 3 / 2)) {
                    img = fastNv12ToRgb(data, w, h);
                } else if (pf == V4L2_PIX_FMT_YUV420 && buf.bytesused >= static_cast<uint32_t>(w * h * 3 / 2)) {
                    img = fastYuv420ToRgb(data, w, h);
                } else if (pf == V4L2_PIX_FMT_RGB24 && buf.bytesused >= static_cast<uint32_t>(w * h * 3)) {
                    img = QImage(data, w, h, w * 3, QImage::Format_RGB888).copy();
                } else if (pf == V4L2_PIX_FMT_BGR24 && buf.bytesused >= static_cast<uint32_t>(w * h * 3)) {
                    img = QImage(data, w, h, w * 3, QImage::Format_BGR888).copy();
                }

                if (!img.isNull()) {
                    emit frameReady(img);
                }
            }

            ioctl(worker->fd, VIDIOC_QBUF, &buf);
        }
    });

    emit statusMessage(QStringLiteral("V4L2 Active: Connected to '%1' [%2] (%3x%4)")
                       .arg(selectedDevName, selectedDevPath)
                       .arg(width)
                       .arg(height));
    return true;
#elif !defined(Q_OS_WIN)
    Q_UNUSED(preferredDeviceName);
    return false;
#else
    HRESULT hr = CoInitialize(NULL);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        emit statusMessage(QStringLiteral("DirectShow: CoInitialize failed: %1").arg(hr));
        return false;
    }
    m_worker->comInitialized = true;

    // 1. Create FilterGraph and CaptureGraphBuilder2
    hr = CoCreateInstance(CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER,
                          IID_IGraphBuilder, (void **)&m_worker->graph);
    if (FAILED(hr)) {
        emit statusMessage(QStringLiteral("DirectShow: FilterGraph creation failed"));
        m_worker->cleanup();
        return false;
    }

    hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, NULL, CLSCTX_INPROC_SERVER,
                          IID_ICaptureGraphBuilder2, (void **)&m_worker->builder);
    if (FAILED(hr)) {
        emit statusMessage(QStringLiteral("DirectShow: CaptureGraphBuilder2 creation failed"));
        m_worker->cleanup();
        return false;
    }
    m_worker->builder->SetFiltergraph(m_worker->graph);

    // 2. Enumerate DirectShow video capture devices
    ICreateDevEnum *pDevEnum = NULL;
    hr = CoCreateInstance(CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER,
                          IID_ICreateDevEnum, (void **)&pDevEnum);
    if (FAILED(hr)) {
        emit statusMessage(QStringLiteral("DirectShow: Device enumerator creation failed"));
        m_worker->cleanup();
        return false;
    }

    IEnumMoniker *pEnum = NULL;
    hr = pDevEnum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &pEnum, 0);
    if (hr != S_OK || !pEnum) {
        pDevEnum->Release();
        emit statusMessage(QStringLiteral("DirectShow: No video input devices found"));
        m_worker->cleanup();
        return false;
    }

    IMoniker *pMoniker = NULL;
    QString chosenName;
    IBaseFilter *selectedFilter = NULL;

    while (pEnum->Next(1, &pMoniker, NULL) == S_OK) {
        IPropertyBag *pPropBag = NULL;
        if (SUCCEEDED(pMoniker->BindToStorage(0, 0, IID_IPropertyBag, (void **)&pPropBag))) {
            VARIANT var;
            VariantInit(&var);
            if (SUCCEEDED(pPropBag->Read(L"FriendlyName", &var, 0))) {
                QString devName = QString::fromWCharArray(var.bstrVal);
                qInfo() << "DirectShow: Found capture device:" << devName;
                if (selectedFilter == NULL || devName.contains(preferredDeviceName, Qt::CaseInsensitive)) {
                    if (selectedFilter) selectedFilter->Release();
                    pMoniker->BindToObject(0, 0, IID_IBaseFilter, (void **)&selectedFilter);
                    chosenName = devName;
                    VariantClear(&var);
                    pPropBag->Release();
                    pMoniker->Release();
                    if (devName.contains(preferredDeviceName, Qt::CaseInsensitive)) {
                        break;
                    }
                    continue;
                }
                VariantClear(&var);
            }
            pPropBag->Release();
        }
        pMoniker->Release();
    }
    pEnum->Release();
    pDevEnum->Release();

    if (!selectedFilter) {
        emit statusMessage(QStringLiteral("DirectShow: Could not bind to '%1'").arg(preferredDeviceName));
        m_worker->cleanup();
        return false;
    }

    m_worker->srcFilter = selectedFilter;
    m_worker->graph->AddFilter(m_worker->srcFilter, L"Video Capture Source");

    // 3. Create Sample Grabber Filter
    hr = CoCreateInstance(CLSID_SampleGrabber_Local, NULL, CLSCTX_INPROC_SERVER,
                          IID_IBaseFilter, (void **)&m_worker->grabberFilter);
    if (FAILED(hr)) {
        emit statusMessage(QStringLiteral("DirectShow: Failed to create SampleGrabber"));
        m_worker->cleanup();
        return false;
    }
    m_worker->graph->AddFilter(m_worker->grabberFilter, L"SampleGrabber");
    m_worker->grabberFilter->QueryInterface(IID_ISampleGrabber, (void **)&m_worker->sampleGrabber);

    AM_MEDIA_TYPE mt;
    ZeroMemory(&mt, sizeof(AM_MEDIA_TYPE));
    mt.majortype = MEDIATYPE_Video;
    mt.subtype = MEDIASUBTYPE_NV12_Local;
    mt.formattype = FORMAT_VideoInfo;
    m_worker->sampleGrabber->SetMediaType(&mt);

    m_worker->callback.width = 1920;
    m_worker->callback.height = 1080;
    m_worker->callback.frameCounter = 0;
    m_worker->sampleGrabber->SetCallback(&m_worker->callback, 1); // 1 = BufferCB

    // 4. Create Null Renderer
    hr = CoCreateInstance(CLSID_NullRenderer_Local, NULL, CLSCTX_INPROC_SERVER,
                          IID_IBaseFilter, (void **)&m_worker->nullRenderer);
    if (FAILED(hr)) {
        emit statusMessage(QStringLiteral("DirectShow: Failed to create NullRenderer"));
        m_worker->cleanup();
        return false;
    }
    m_worker->graph->AddFilter(m_worker->nullRenderer, L"NullRenderer");

    // 5. Connect Source -> SampleGrabber -> NullRenderer
    hr = m_worker->builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video,
                                         m_worker->srcFilter, m_worker->grabberFilter,
                                         m_worker->nullRenderer);
    if (FAILED(hr)) {
        // Try without category constraint if PIN_CATEGORY_CAPTURE failed
        hr = m_worker->builder->RenderStream(NULL, &MEDIATYPE_Video,
                                             m_worker->srcFilter, m_worker->grabberFilter,
                                             m_worker->nullRenderer);
    }
    if (FAILED(hr)) {
        emit statusMessage(QStringLiteral("DirectShow: RenderStream failed (hr=0x%1)").arg(QString::number(static_cast<uint>(hr), 16)));
        m_worker->cleanup();
        return false;
    }

    // Inspect connected format
    AM_MEDIA_TYPE connMt;
    ZeroMemory(&connMt, sizeof(AM_MEDIA_TYPE));
    if (SUCCEEDED(m_worker->sampleGrabber->GetConnectedMediaType(&connMt))) {
        if (connMt.formattype == FORMAT_VideoInfo && connMt.cbFormat >= sizeof(VIDEOINFOHEADER)) {
            VIDEOINFOHEADER *vih = reinterpret_cast<VIDEOINFOHEADER *>(connMt.pbFormat);
            m_worker->callback.width = vih->bmiHeader.biWidth;
            m_worker->callback.height = std::abs(vih->bmiHeader.biHeight);
            qInfo() << "DirectShow: Connected capture resolution:" << m_worker->callback.width << "x" << m_worker->callback.height;
        }
        if (connMt.cbFormat != 0) CoTaskMemFree(reinterpret_cast<PVOID>(connMt.pbFormat));
        if (connMt.pUnk != NULL) connMt.pUnk->Release();
    }

    // 6. Run graph
    hr = m_worker->graph->QueryInterface(IID_IMediaControl, (void **)&m_worker->control);
    if (FAILED(hr) || !m_worker->control) {
        emit statusMessage(QStringLiteral("DirectShow: IMediaControl interface missing"));
        m_worker->cleanup();
        return false;
    }

    // CRITICAL: Disable reference clock synchronization for live capture to prevent stream freeze/stall
    IMediaFilter *pMediaFilter = nullptr;
    if (SUCCEEDED(m_worker->graph->QueryInterface(IID_IMediaFilter, (void **)&pMediaFilter)) && pMediaFilter) {
        pMediaFilter->SetSyncSource(NULL);
        pMediaFilter->Release();
    }

    hr = m_worker->control->Run();
    m_worker->isRunning = true;

    emit statusMessage(QStringLiteral("DirectShow Active: Connected to '%1' (%2x%3)")
                       .arg(chosenName)
                       .arg(m_worker->callback.width)
                       .arg(m_worker->callback.height));
    return true;
#endif
}
