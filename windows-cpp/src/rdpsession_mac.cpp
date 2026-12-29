#include "rdpsession_mac.h"
#include "debug.h"

#include <QMutexLocker>

#include <freerdp/client.h>
#include <freerdp/client/channels.h>
#include <freerdp/client/cliprdr.h>
#include <freerdp/client/disp.h>
#include <freerdp/error.h>
#include <freerdp/freerdp.h>
#include <freerdp/gdi/gdi.h>
#include <freerdp/graphics.h>
#include <winpr/synch.h>
#include <winpr/user.h>

#include <cstring>

struct StarRdpContext {
    rdpClientContext common;     // must stay first
    RdpSession      *session;
    CliprdrClientContext *clip;
    DispClientContext    *disp;
    bool             dispReady;
};

namespace {

struct StarPointer {
    rdpPointer pointer;          // must stay first
    QImage    *image;
};

StarRdpContext *ctx(rdpContext *c) { return reinterpret_cast<StarRdpContext *>(c); }

} // namespace

// libfreerdp calls these; all of them run on the session or a channel thread.
struct RdpCallbacks {

    // ---- screen --------------------------------------------------------
    static void resizeFrame(rdpContext *c) {
        RdpSession *s = ctx(c)->session;
        QMutexLocker lock(&s->m_frameMutex);
        s->m_frame = QImage(c->gdi->width, c->gdi->height, QImage::Format_RGB32);
        s->m_frame.fill(Qt::black);
    }

    static BOOL beginPaint(rdpContext *c) {
        c->gdi->primary->hdc->hwnd->invalid->null = TRUE;
        return TRUE;
    }

    static BOOL endPaint(rdpContext *c) {
        rdpGdi *gdi = c->gdi;
        const GDI_RGN *dirty = gdi->primary->hdc->hwnd->invalid;
        if (dirty->null) return TRUE;

        RdpSession *s = ctx(c)->session;
        {
            QMutexLocker lock(&s->m_frameMutex);
            const QRect r = QRect(dirty->x, dirty->y, dirty->w, dirty->h)
                                & s->m_frame.rect()
                                & QRect(0, 0, gdi->width, gdi->height);
            for (int y = r.top(); y <= r.bottom(); ++y)
                std::memcpy(s->m_frame.scanLine(y) + r.x() * 4,
                            gdi->primary_buffer + size_t(y) * gdi->stride + r.x() * 4,
                            size_t(r.width()) * 4);
        }
        emit s->frameChanged();
        return TRUE;
    }

    static BOOL desktopResize(rdpContext *c) {
        if (!gdi_resize(c->gdi,
                        freerdp_settings_get_uint32(c->settings, FreeRDP_DesktopWidth),
                        freerdp_settings_get_uint32(c->settings, FreeRDP_DesktopHeight)))
            return FALSE;
        resizeFrame(c);
        emit ctx(c)->session->frameChanged();
        return TRUE;
    }

    // ---- mouse pointer -------------------------------------------------
    static BOOL pointerNew(rdpContext *c, rdpPointer *p) {
        auto *image = new QImage(p->width, p->height, QImage::Format_ARGB32);
        image->fill(Qt::transparent);
        if (!freerdp_image_copy_from_pointer_data(
                image->bits(), PIXEL_FORMAT_BGRA32, image->bytesPerLine(), 0, 0,
                p->width, p->height, p->xorMaskData, p->lengthXorMask,
                p->andMaskData, p->lengthAndMask, p->xorBpp, &c->gdi->palette)) {
            delete image;
            return FALSE;
        }
        reinterpret_cast<StarPointer *>(p)->image = image;
        return TRUE;
    }

    static void pointerFree(rdpContext *, rdpPointer *p) {
        auto *star = reinterpret_cast<StarPointer *>(p);
        delete star->image;
        star->image = nullptr;
    }

    static BOOL pointerSet(rdpContext *c, rdpPointer *p) {
        const QImage *image = reinterpret_cast<StarPointer *>(p)->image;
        if (!image) return TRUE;
        // The remote pointer is drawn for its scaled desktop.
        const qreal ratio = qMax(1.0, ctx(c)->session->m_wantedScale / 100.0);
        QImage copy = *image;
        copy.setDevicePixelRatio(ratio);
        emit ctx(c)->session->pointerChanged(
            copy, QPoint(int(p->xPos / ratio), int(p->yPos / ratio)), false);
        return TRUE;
    }

    static BOOL pointerHide(rdpContext *c) {
        emit ctx(c)->session->pointerChanged(QImage(), QPoint(), true);
        return TRUE;
    }

    static BOOL pointerDefault(rdpContext *c) {
        emit ctx(c)->session->pointerChanged(QImage(), QPoint(), false);
        return TRUE;
    }

    static BOOL pointerPosition(rdpContext *, UINT32, UINT32) { return TRUE; }

    // ---- clipboard (text only) -----------------------------------------
    static UINT announceClipboard(CliprdrClientContext *clip) {
        CLIPRDR_FORMAT format = {};
        format.formatId = CF_UNICODETEXT;
        CLIPRDR_FORMAT_LIST list = {};
        list.common.msgType = CB_FORMAT_LIST;
        list.numFormats = 1;
        list.formats = &format;
        return clip->ClientFormatList(clip, &list);
    }

    static UINT monitorReady(CliprdrClientContext *clip, const CLIPRDR_MONITOR_READY *) {
        CLIPRDR_GENERAL_CAPABILITY_SET general = {};
        general.capabilitySetType = CB_CAPSTYPE_GENERAL;
        general.capabilitySetLength = CB_CAPSTYPE_GENERAL_LEN;
        general.version = CB_CAPS_VERSION_2;
        general.generalFlags = CB_USE_LONG_FORMAT_NAMES;
        CLIPRDR_CAPABILITIES caps = {};
        caps.cCapabilitiesSets = 1;
        caps.capabilitySets = reinterpret_cast<CLIPRDR_CAPABILITY_SET *>(&general);
        const UINT rc = clip->ClientCapabilities(clip, &caps);
        return rc ? rc : announceClipboard(clip);
    }

    static UINT serverFormats(CliprdrClientContext *clip, const CLIPRDR_FORMAT_LIST *list) {
        CLIPRDR_FORMAT_LIST_RESPONSE ok = {};
        ok.common.msgType = CB_FORMAT_LIST_RESPONSE;
        ok.common.msgFlags = CB_RESPONSE_OK;
        const UINT rc = clip->ClientFormatListResponse(clip, &ok);
        if (rc) return rc;
        for (UINT32 i = 0; i < list->numFormats; ++i) {
            if (list->formats[i].formatId != CF_UNICODETEXT) continue;
            CLIPRDR_FORMAT_DATA_REQUEST request = {};
            request.requestedFormatId = CF_UNICODETEXT;
            return clip->ClientFormatDataRequest(clip, &request);
        }
        return CHANNEL_RC_OK;
    }

    static UINT serverWantsData(CliprdrClientContext *clip,
                                const CLIPRDR_FORMAT_DATA_REQUEST *request) {
        RdpSession *s = static_cast<StarRdpContext *>(clip->custom)->session;
        QString text;
        {
            QMutexLocker lock(&s->m_clipMutex);
            text = s->m_localClip;
        }
        text.replace("\r\n", "\n").replace('\n', "\r\n");

        CLIPRDR_FORMAT_DATA_RESPONSE response = {};
        response.common.msgType = CB_FORMAT_DATA_RESPONSE;
        response.common.msgFlags = CB_RESPONSE_FAIL;
        if (request->requestedFormatId == CF_UNICODETEXT) {
            response.common.msgFlags = CB_RESPONSE_OK;
            response.common.dataLen = UINT32((text.size() + 1) * 2);
            response.requestedFormatData = reinterpret_cast<const BYTE *>(text.utf16());
        }
        return clip->ClientFormatDataResponse(clip, &response);
    }

    static UINT serverData(CliprdrClientContext *clip,
                           const CLIPRDR_FORMAT_DATA_RESPONSE *response) {
        if (!(response->common.msgFlags & CB_RESPONSE_OK) || !response->requestedFormatData)
            return CHANNEL_RC_OK;
        std::vector<char16_t> chars(response->common.dataLen / 2);
        std::memcpy(chars.data(), response->requestedFormatData, chars.size() * 2);
        while (!chars.empty() && chars.back() == 0) chars.pop_back();
        QString text = QString::fromUtf16(chars.data(), qsizetype(chars.size()));
        text.replace("\r\n", "\n");
        emit static_cast<StarRdpContext *>(clip->custom)->session->remoteClipboard(text);
        return CHANNEL_RC_OK;
    }

    // ---- display control -----------------------------------------------
    static void sendSize(StarRdpContext *c) {
        RdpSession *s = c->session;
        if (!c->disp || !c->dispReady || s->m_wantedSize.isEmpty()) return;
        DISPLAY_CONTROL_MONITOR_LAYOUT layout = {};
        layout.Flags = DISPLAY_CONTROL_MONITOR_PRIMARY;
        layout.Width = UINT32(s->m_wantedSize.width());
        layout.Height = UINT32(s->m_wantedSize.height());
        layout.PhysicalWidth = UINT32(layout.Width * 254 / (s->m_wantedScale * 96 / 10));
        layout.PhysicalHeight = UINT32(layout.Height * 254 / (s->m_wantedScale * 96 / 10));
        layout.DesktopScaleFactor = UINT32(s->m_wantedScale);
        layout.DeviceScaleFactor = 100;
        c->disp->SendMonitorLayout(c->disp, 1, &layout);
    }

    static UINT displayCaps(DispClientContext *disp, UINT32, UINT32, UINT32) {
        auto *c = static_cast<StarRdpContext *>(disp->custom);
        RdpSession *s = c->session;
        s->post([c]() { c->dispReady = true; sendSize(c); });
        return CHANNEL_RC_OK;
    }

    // ---- channels ------------------------------------------------------
    static void channelConnected(void *context, const ChannelConnectedEventArgs *e) {
        auto *c = static_cast<StarRdpContext *>(context);
        if (std::strcmp(e->name, CLIPRDR_SVC_CHANNEL_NAME) == 0) {
            c->clip = static_cast<CliprdrClientContext *>(e->pInterface);
            c->clip->custom = c;
            c->clip->MonitorReady = monitorReady;
            c->clip->ServerFormatList = serverFormats;
            c->clip->ServerFormatDataRequest = serverWantsData;
            c->clip->ServerFormatDataResponse = serverData;
            c->clip->ServerCapabilities = [](CliprdrClientContext *, const CLIPRDR_CAPABILITIES *) -> UINT {
                return CHANNEL_RC_OK;
            };
            c->clip->ServerFormatListResponse =
                [](CliprdrClientContext *, const CLIPRDR_FORMAT_LIST_RESPONSE *) -> UINT {
                    return CHANNEL_RC_OK;
                };
        } else {
            if (std::strcmp(e->name, DISP_DVC_CHANNEL_NAME) == 0) {
                c->disp = static_cast<DispClientContext *>(e->pInterface);
                c->disp->custom = c;
                c->disp->DisplayControlCaps = displayCaps;
            }
            // Graphics pipeline and the rest.
            freerdp_client_OnChannelConnectedEventHandler(context, e);
        }
    }

    static void channelDisconnected(void *context, const ChannelDisconnectedEventArgs *e) {
        auto *c = static_cast<StarRdpContext *>(context);
        if (std::strcmp(e->name, CLIPRDR_SVC_CHANNEL_NAME) == 0) {
            c->clip = nullptr;
            return;
        }
        if (std::strcmp(e->name, DISP_DVC_CHANNEL_NAME) == 0) {
            c->disp = nullptr;
            c->dispReady = false;
        }
        freerdp_client_OnChannelDisconnectedEventHandler(context, e);
    }

    // ---- connection ----------------------------------------------------
    static BOOL preConnect(freerdp *instance) {
        rdpContext *c = instance->context;
        return PubSub_SubscribeChannelConnected(c->pubSub, channelConnected) >= 0
            && PubSub_SubscribeChannelDisconnected(c->pubSub, channelDisconnected) >= 0;
    }

    static BOOL postConnect(freerdp *instance) {
        if (!gdi_init(instance, PIXEL_FORMAT_BGRX32)) return FALSE;
        rdpContext *c = instance->context;

        rdpPointer pointer = {};
        pointer.size = sizeof(StarPointer);
        pointer.New = pointerNew;
        pointer.Free = pointerFree;
        pointer.Set = pointerSet;
        pointer.SetNull = pointerHide;
        pointer.SetDefault = pointerDefault;
        pointer.SetPosition = pointerPosition;
        graphics_register_pointer(c->graphics, &pointer);

        c->update->BeginPaint = beginPaint;
        c->update->EndPaint = endPaint;
        c->update->DesktopResize = desktopResize;
        resizeFrame(c);
        return TRUE;
    }

    static void postDisconnect(freerdp *instance) {
        if (!instance->context) return;
        PubSub_UnsubscribeChannelConnected(instance->context->pubSub, channelConnected);
        PubSub_UnsubscribeChannelDisconnected(instance->context->pubSub, channelDisconnected);
        gdi_free(instance);
    }

    // Credentials come from Star Term's own dialog; never prompt on a terminal.
    static BOOL authenticate(freerdp *, char **, char **, char **, rdp_auth_reason) {
        return FALSE;
    }

    // Trust a host the first time, never a certificate that has changed.
    static DWORD newCertificate(freerdp *, const char *, UINT16, const char *, const char *,
                                const char *, const char *, DWORD) {
        return 1;
    }

    static DWORD changedCertificate(freerdp *instance, const char *, UINT16, const char *,
                                    const char *, const char *, const char *, const char *,
                                    const char *, const char *, DWORD) {
        ctx(instance->context)->session->m_certChanged = true;
        return 0;
    }

    static BOOL clientNew(freerdp *instance, rdpContext *) {
        instance->PreConnect = preConnect;
        instance->PostConnect = postConnect;
        instance->PostDisconnect = postDisconnect;
        instance->AuthenticateEx = authenticate;
        instance->VerifyCertificateEx = newCertificate;
        instance->VerifyChangedCertificateEx = changedCertificate;
        return TRUE;
    }
};

RdpSession::RdpSession(const Options &o, QObject *parent)
    : QThread(parent), m_wantedSize(o.size), m_wantedScale(o.scale)
{
    RDP_CLIENT_ENTRY_POINTS entry = {};
    entry.Version = RDP_CLIENT_INTERFACE_VERSION;
    entry.Size = sizeof(RDP_CLIENT_ENTRY_POINTS_V1);
    entry.ContextSize = sizeof(StarRdpContext);
    entry.ClientNew = RdpCallbacks::clientNew;

    m_wake = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    rdpContext *c = freerdp_client_context_new(&entry);
    if (!c) return;
    m_context = ctx(c);
    m_context->session = this;

    rdpSettings *s = c->settings;
    auto text = [s](FreeRDP_Settings_Keys_String key, const QString &value) {
        freerdp_settings_set_string(s, key, value.toUtf8().constData());
    };
    text(FreeRDP_ServerHostname, o.host);
    text(FreeRDP_Username, o.user);
    text(FreeRDP_Domain, o.domain);
    text(FreeRDP_Password, o.password);
    freerdp_settings_set_uint32(s, FreeRDP_ServerPort, UINT32(o.port));
    freerdp_settings_set_uint32(s, FreeRDP_DesktopWidth, UINT32(o.size.width()));
    freerdp_settings_set_uint32(s, FreeRDP_DesktopHeight, UINT32(o.size.height()));
    freerdp_settings_set_uint32(s, FreeRDP_DesktopScaleFactor, UINT32(o.scale));
    freerdp_settings_set_uint32(s, FreeRDP_DeviceScaleFactor, 100);
    freerdp_settings_set_uint32(s, FreeRDP_ColorDepth, 32);
    freerdp_settings_set_bool(s, FreeRDP_SupportGraphicsPipeline, TRUE);
    freerdp_settings_set_bool(s, FreeRDP_SupportDisplayControl, TRUE);
    freerdp_settings_set_bool(s, FreeRDP_DynamicResolutionUpdate, TRUE);
    freerdp_settings_set_bool(s, FreeRDP_RedirectClipboard, TRUE);
}

RdpSession::~RdpSession() {
    if (m_context) freerdp_abort_connect_context(&m_context->common.context);
    post([]() {});
    wait();
    if (m_context) freerdp_client_context_free(&m_context->common.context);
    CloseHandle(m_wake);
}

void RdpSession::run() {
    if (!m_context) {
        emit ended("Could not start the Remote Desktop client.");
        return;
    }
    rdpContext *c = &m_context->common.context;
    freerdp *instance = c->instance;

    if (freerdp_connect(instance)) {
        m_connected = true;
        emit established();
        while (!freerdp_shall_disconnect_context(c)) {
            HANDLE handles[MAXIMUM_WAIT_OBJECTS] = {};
            const DWORD n = freerdp_get_event_handles(c, handles, MAXIMUM_WAIT_OBJECTS - 1);
            if (n == 0) break;
            handles[n] = m_wake;
            if (WaitForMultipleObjects(n + 1, handles, FALSE, INFINITE) == WAIT_FAILED) break;
            runJobs();
            if (!freerdp_check_event_handles(c)) break;
        }
    }

    const UINT32 error = freerdp_get_last_error(c);
    const UINT32 info = freerdp_error_info(instance);
    QString message;
    if (m_certChanged)
        message = "The server's certificate has changed, so the connection was refused.\n"
                  "If you expected this, delete its file in ~/.config/freerdp/server.";
    else if (error == FREERDP_ERROR_CONNECT_LOGON_FAILURE
             || error == FREERDP_ERROR_AUTHENTICATION_FAILED)
        message = "Logon failed. Check the username and password.";
    else if (info != 0)
        message = QString::fromUtf8(freerdp_get_error_info_string(info));
    else if (error != FREERDP_ERROR_SUCCESS)
        message = QString::fromUtf8(freerdp_get_last_error_string(error));
    debugLog(QString("RDP: session ended, error 0x%1, info 0x%2")
                 .arg(error, 0, 16).arg(info, 0, 16));
    freerdp_disconnect(instance);
    emit ended(message);
}

void RdpSession::withFrame(const std::function<void(const QImage &)> &use) {
    QMutexLocker lock(&m_frameMutex);
    use(m_frame);
}

void RdpSession::post(std::function<void()> job) {
    QMutexLocker lock(&m_jobMutex);
    m_jobs.push_back(std::move(job));
    SetEvent(m_wake);
}

void RdpSession::runJobs() {
    std::vector<std::function<void()>> jobs;
    {
        QMutexLocker lock(&m_jobMutex);
        jobs.swap(m_jobs);
        ResetEvent(m_wake);
    }
    for (const auto &job : jobs) job();
}

void RdpSession::sendKey(quint32 scancode, bool down) {
    post([this, scancode, down]() {
        freerdp_input_send_keyboard_event_ex(m_context->common.context.input,
                                             down, FALSE, scancode);
    });
}

void RdpSession::sendMouse(quint16 flags, int x, int y) {
    post([this, flags, x, y]() {
        freerdp_input_send_mouse_event(m_context->common.context.input, flags,
                                       UINT16(qMax(0, x)), UINT16(qMax(0, y)));
    });
}

void RdpSession::sendFocusIn(quint16 lockFlags) {
    post([this, lockFlags]() {
        freerdp_input_send_focus_in_event(m_context->common.context.input, lockFlags);
    });
}

void RdpSession::requestSize(const QSize &size, int scale) {
    post([this, size, scale]() {
        if (size == m_wantedSize && scale == m_wantedScale) return;
        m_wantedSize = size;
        m_wantedScale = scale;
        RdpCallbacks::sendSize(m_context);
    });
}

void RdpSession::setLocalClipboard(const QString &text) {
    {
        QMutexLocker lock(&m_clipMutex);
        if (text == m_localClip) return;
        m_localClip = text;
    }
    post([this]() {
        if (m_context->clip) RdpCallbacks::announceClipboard(m_context->clip);
    });
}
