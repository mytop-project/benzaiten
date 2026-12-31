// SPDX-License-Identifier: GPL-3.0-or-later
#include "browserview.h"

#include "enginehost.h"
#include "testlog.h"

#include <QDateTime>
#include <QPainter>
#include <QQuickWindow>

namespace {
uint32_t reiModifiers(Qt::KeyboardModifiers m)
{
    uint32_t r = 0;
    if (m & Qt::ControlModifier) r |= REI_MOD_CONTROL;
    if (m & Qt::ShiftModifier) r |= REI_MOD_SHIFT;
    if (m & Qt::AltModifier) r |= REI_MOD_ALT;
    if (m & Qt::MetaModifier) r |= REI_MOD_META;
    return r;
}

uint32_t reiButton(Qt::MouseButton b)
{
    switch (b) {
    case Qt::LeftButton: return 1;
    case Qt::MiddleButton: return 2;
    case Qt::RightButton: return 3;
    default: return 0;
    }
}
} // namespace

BrowserView::BrowserView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setAcceptTouchEvents(true);
    setFlag(ItemAcceptsInputMethod, true);
    setActiveFocusOnTab(true);
    setFillColor(Qt::white);

    EngineHost *host = EngineHost::instance();
    if (!host->available()) {
        setState(NoEngine, host->errorText());
        return;
    }
    m_vt = host->vtable();
    rei_view_callbacks cb {};
    cb.struct_size = sizeof cb;
    cb.user_data = this;
    cb.frame = cbFrame;
    cb.uri_changed = cbUri;
    cb.title_changed = cbTitle;
    cb.load_event = cbLoad;
    cb.progress = cbProgress;
    cb.history_changed = cbHistory;
    cb.navigation_policy = cbPolicy;
    cb.crashed = cbCrashed;
    cb.tls_error = cbTlsError;
    m_view = m_vt->view_create(host->engine(), &cb, 800, 600, 1.0);
    if (!m_view)
        setState(NoEngine, tr("The engine could not open a page."));
}

BrowserView::~BrowserView()
{
    if (m_vt && m_view)
        m_vt->view_destroy(m_view);
}

// ---- address field ---------------------------------------------------------

bool BrowserView::routeUserNavigation(const QString &uri)
{
    const QByteArray u = uri.toUtf8();
    switch (bz_policy_route(u.constData(), 1)) {
    case BZ_ROUTE_ONION_DIALOG:
        TestLog::write(QStringLiteral("ROUTE onion %1").arg(uri));
        if (bz_dialog_limiter_allow(&m_limiter, quint64(QDateTime::currentMSecsSinceEpoch())))
            Q_EMIT onionRequested(uri);
        return false;
    case BZ_ROUTE_I2P_HANDOFF:
        TestLog::write(QStringLiteral("ROUTE i2p %1").arg(uri));
        Q_EMIT i2pRequested(uri);
        return false;
    case BZ_ROUTE_BLOCK:
        return false;
    case BZ_ROUTE_LOAD:
        break;
    }
    return true;
}

bool BrowserView::openText(const QString &text)
{
    const QByteArray t = text.toUtf8();
    switch (bz_input_classify(t.constData())) {
    case BZ_INPUT_EMPTY:
        return false;
    case BZ_INPUT_SEARCH:
        return search(text);
    case BZ_INPUT_ADDRESS:
        break;
    }
    char *u = bz_input_to_uri(t.constData());
    const QString uri = QString::fromUtf8(u);
    bz_free(u);
    if (uri.isEmpty() || !routeUserNavigation(uri))
        return false;
    if (!m_view)
        return false;
    m_pendingUserUri = uri;
    const QByteArray ub = uri.toUtf8();
    m_vt->load_uri(m_view, ub.constData());
    return true;
}

bool BrowserView::search(const QString &text)
{
    const QByteArray t = text.toUtf8(), tpl = m_searchTemplate.toUtf8();
    char *u = bz_search_uri(tpl.constData(), t.constData());
    if (!u)
        return false;
    const QString uri = QString::fromUtf8(u);
    bz_free(u);
    if (!m_view || !routeUserNavigation(uri))
        return false;
    m_pendingUserUri = uri;
    const QByteArray ub = uri.toUtf8();
    m_vt->load_uri(m_view, ub.constData());
    return true;
}

void BrowserView::loadTrusted(const QString &uri)
{
    if (!m_view || !routeUserNavigation(uri))
        return;
    m_pendingUserUri = uri;
    const QByteArray ub = uri.toUtf8();
    m_vt->load_uri(m_view, ub.constData());
}

void BrowserView::reload()
{
    if (!m_view)
        return;
    if (m_state == Failed || m_state == Crashed || m_state == TlsError) {
        const QString target = m_failedUri.isEmpty() ? m_uri : m_failedUri;
        if (!target.isEmpty()) {
            loadTrusted(target);
            return;
        }
    }
    m_vt->reload(m_view);
}

void BrowserView::stop() { if (m_view) m_vt->stop(m_view); }
void BrowserView::goBack() { if (m_view) m_vt->go_back(m_view); }
void BrowserView::goForward() { if (m_view) m_vt->go_forward(m_view); }

// ---- emphasis for the address field ---------------------------------------

static bool emphasis(const QString &uri, int *start, int *length)
{
    const QByteArray u = uri.toUtf8();
    size_t s = 0, l = 0;
    if (!bz_uri_emphasis(u.constData(), &s, &l))
        return false;
    *start = QString::fromUtf8(u.left(int(s))).size();
    *length = QString::fromUtf8(u.mid(int(s), int(l))).size();
    return true;
}

QString BrowserView::emphasisPrefix() const
{
    int s, l;
    return emphasis(m_uri, &s, &l) ? m_uri.left(s) : m_uri;
}

QString BrowserView::emphasisDomain() const
{
    int s, l;
    return emphasis(m_uri, &s, &l) ? m_uri.mid(s, l) : QString();
}

QString BrowserView::emphasisSuffix() const
{
    int s, l;
    return emphasis(m_uri, &s, &l) ? m_uri.mid(s + l) : QString();
}

QString BrowserView::host() const
{
    char h[512];
    const QByteArray u = m_uri.toUtf8();
    return bz_uri_host(u.constData(), h, sizeof h) ? QString::fromUtf8(h) : QString();
}

// ---- engine callbacks -------------------------------------------------------

void BrowserView::cbFrame(void *ud, const rei_frame *f)
{
    auto *self = static_cast<BrowserView *>(ud);
    if (f->format != REI_PIXEL_ARGB32_PREMULTIPLIED)
        return;
    // Pixels are only valid during the call: copy them.
    self->m_frame = QImage(f->pixels, int(f->width), int(f->height), int(f->stride), QImage::Format_ARGB32_Premultiplied).copy();
    self->update();
    TestLog::frame(self);
}

void BrowserView::cbUri(void *ud, const char *uri)
{
    auto *self = static_cast<BrowserView *>(ud);
    self->m_uri = qstrcmp(uri, "about:blank") == 0 ? QString() : QString::fromUtf8(uri);
    TestLog::write(QStringLiteral("URI %1").arg(self->m_uri));
    Q_EMIT self->uriChanged();
}

void BrowserView::cbTitle(void *ud, const char *title)
{
    auto *self = static_cast<BrowserView *>(ud);
    self->m_title = qstrcmp(title, "about:blank") == 0 ? QString() : QString::fromUtf8(title);
    TestLog::write(QStringLiteral("TITLE %1").arg(self->m_title));
    Q_EMIT self->titleChanged();
}

void BrowserView::cbLoad(void *ud, rei_load_event e, const char *uri, int code, const char *text)
{
    Q_UNUSED(code);
    auto *self = static_cast<BrowserView *>(ud);
    switch (e) {
    case REI_LOAD_STARTED:
        self->setLoading(true);
        self->setState(Loading);
        break;
    case REI_LOAD_COMMITTED:
        break;
    case REI_LOAD_FINISHED:
        self->setLoading(false);
        // The engine's empty page is the shell's New tab state.
        if (qstrcmp(uri, "about:blank") == 0)
            self->setState(Blank);
        else if (self->m_state == Loading)
            self->setState(Loaded);
        TestLog::write(QStringLiteral("LOADED %1").arg(QString::fromUtf8(uri)));
        break;
    case REI_LOAD_FAILED:
        self->setLoading(false);
        self->setState(Failed, QString::fromUtf8(text ? text : ""), QString::fromUtf8(uri));
        TestLog::write(QStringLiteral("FAILED %1").arg(QString::fromUtf8(uri)));
        break;
    }
}

void BrowserView::cbProgress(void *ud, double fraction)
{
    auto *self = static_cast<BrowserView *>(ud);
    self->m_progress = fraction;
    Q_EMIT self->progressChanged();
}

void BrowserView::cbHistory(void *ud, int back, int forward)
{
    auto *self = static_cast<BrowserView *>(ud);
    if (self->m_canBack != bool(back) || self->m_canForward != bool(forward)) {
        self->m_canBack = back;
        self->m_canForward = forward;
        Q_EMIT self->historyChanged();
    }
}

rei_policy BrowserView::cbPolicy(void *ud, const char *uriC, rei_nav_kind kind, rei_nav_cause cause)
{
    auto *self = static_cast<BrowserView *>(ud);
    const QString uri = QString::fromUtf8(uriC);
    bool user = cause == REI_NAV_CAUSE_USER;
    if (!self->m_pendingUserUri.isEmpty()) {
        // The shell's own navigation (already routed in openText).
        if (kind == REI_NAV_TOP_LEVEL)
            user = true;
        self->m_pendingUserUri.clear();
    }
    const bz_route route = bz_policy_route(uriC, user);
    if (route == BZ_ROUTE_ONION_DIALOG) {
        TestLog::write(QStringLiteral("ROUTE onion %1").arg(uri));
        if (bz_dialog_limiter_allow(&self->m_limiter, quint64(QDateTime::currentMSecsSinceEpoch())))
            Q_EMIT self->onionRequested(uri);
        return REI_POLICY_BLOCK;
    }
    if (route == BZ_ROUTE_I2P_HANDOFF) {
        TestLog::write(QStringLiteral("ROUTE i2p %1").arg(uri));
        Q_EMIT self->i2pRequested(uri);
        return REI_POLICY_BLOCK;
    }
    if (route == BZ_ROUTE_BLOCK) {
        TestLog::write(QStringLiteral("ROUTE blocked %1").arg(uri));
        return REI_POLICY_BLOCK;
    }
    if (kind == REI_NAV_NEW_WINDOW) {
        // Popups only with a user gesture; they open as tabs.
        if (cause == REI_NAV_CAUSE_USER)
            Q_EMIT self->newTabRequested(uri);
        return REI_POLICY_BLOCK;
    }
    return REI_POLICY_ALLOW;
}

void BrowserView::cbCrashed(void *ud, rei_crash_reason reason)
{
    Q_UNUSED(reason);
    auto *self = static_cast<BrowserView *>(ud);
    self->setLoading(false);
    self->setState(Crashed, QString(), self->m_uri);
    TestLog::write(QStringLiteral("CRASHED"));
}

void BrowserView::cbTlsError(void *ud, const char *uri, uint32_t flags)
{
    auto *self = static_cast<BrowserView *>(ud);
    self->setLoading(false);
    self->setState(TlsError, tr("Certificate problem (code %1)").arg(flags), QString::fromUtf8(uri));
    TestLog::write(QStringLiteral("TLSERROR %1").arg(QString::fromUtf8(uri)));
}

void BrowserView::setState(PageState state, const QString &error, const QString &failed)
{
    m_state = state;
    m_errorText = error;
    m_failedUri = failed;
    Q_EMIT pageStateChanged();
}

void BrowserView::setLoading(bool loading)
{
    if (m_loading != loading) {
        m_loading = loading;
        Q_EMIT loadingChanged();
    }
}

// ---- drawing and geometry ---------------------------------------------------

void BrowserView::paint(QPainter *painter)
{
    if (m_frame.isNull())
        return;
    painter->drawImage(QRectF(0, 0, width(), height()), m_frame);
}

void BrowserView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (m_view && newGeometry.size() != oldGeometry.size() && newGeometry.width() >= 1 && newGeometry.height() >= 1) {
        const double scale = window() ? window()->effectiveDevicePixelRatio() : 1.0;
        m_vt->resize(m_view, uint32_t(newGeometry.width()), uint32_t(newGeometry.height()), scale);
    }
}

void BrowserView::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickPaintedItem::itemChange(change, value);
    if (change == ItemVisibleHasChanged && m_view)
        m_vt->set_visible(m_view, value.boolValue);
}

// ---- input ------------------------------------------------------------------

void BrowserView::sendPointer(rei_input_type type, const QPointF &pos, Qt::MouseButton button, Qt::KeyboardModifiers mods, ulong time)
{
    if (!m_view)
        return;
    rei_input_event ev {};
    ev.struct_size = sizeof ev;
    ev.type = type;
    ev.time_ms = uint32_t(time);
    ev.modifiers = reiModifiers(mods);
    ev.x = pos.x();
    ev.y = pos.y();
    ev.button = reiButton(button);
    ev.press_count = 1;
    m_vt->input(m_view, &ev);
}

void BrowserView::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    sendPointer(REI_INPUT_POINTER_DOWN, e->position(), e->button(), e->modifiers(), e->timestamp());
    e->accept();
}

void BrowserView::mouseReleaseEvent(QMouseEvent *e)
{
    sendPointer(REI_INPUT_POINTER_UP, e->position(), e->button(), e->modifiers(), e->timestamp());
    e->accept();
}

void BrowserView::mouseMoveEvent(QMouseEvent *e)
{
    sendPointer(REI_INPUT_POINTER_MOVE, e->position(), Qt::NoButton, e->modifiers(), e->timestamp());
}

void BrowserView::hoverMoveEvent(QHoverEvent *e)
{
    sendPointer(REI_INPUT_POINTER_MOVE, e->position(), Qt::NoButton, e->modifiers(), e->timestamp());
}

void BrowserView::wheelEvent(QWheelEvent *e)
{
    if (!m_view)
        return;
    rei_input_event ev {};
    ev.struct_size = sizeof ev;
    ev.type = REI_INPUT_SCROLL;
    ev.time_ms = uint32_t(e->timestamp());
    ev.modifiers = reiModifiers(e->modifiers());
    ev.x = e->position().x();
    ev.y = e->position().y();
    QPointF d = e->pixelDelta().isNull() ? QPointF(e->angleDelta()) / 8.0 * 2.0 : QPointF(e->pixelDelta());
    ev.delta_x = d.x();
    ev.delta_y = d.y();
    m_vt->input(m_view, &ev);
    e->accept();
}

void BrowserView::sendKey(rei_input_type type, QKeyEvent *e)
{
    if (!m_view)
        return;
    rei_input_event ev {};
    ev.struct_size = sizeof ev;
    ev.type = type;
    ev.time_ms = uint32_t(e->timestamp());
    ev.modifiers = reiModifiers(e->modifiers());
    ev.keyval = e->nativeVirtualKey();   // XKB keysym on Wayland and X11
    ev.keycode = e->nativeScanCode();
    const QString text = e->text();
    if (!text.isEmpty() && text.at(0).isPrint())
        ev.unicode = text.toUcs4().value(0);
    m_vt->input(m_view, &ev);
}

void BrowserView::keyPressEvent(QKeyEvent *e)
{
    // Leave window shortcuts (Ctrl+L, Ctrl+T, ...) to the shell.
    if ((e->modifiers() & Qt::ControlModifier) && (e->key() == Qt::Key_L || e->key() == Qt::Key_T || e->key() == Qt::Key_W || e->key() == Qt::Key_K)) {
        e->ignore();
        return;
    }
    sendKey(REI_INPUT_KEY_DOWN, e);
    e->accept();
}

void BrowserView::keyReleaseEvent(QKeyEvent *e)
{
    sendKey(REI_INPUT_KEY_UP, e);
    e->accept();
}

void BrowserView::touchEvent(QTouchEvent *e)
{
    if (!m_view)
        return;
    for (const QEventPoint &p : e->points()) {
        rei_input_event ev {};
        ev.struct_size = sizeof ev;
        ev.time_ms = uint32_t(e->timestamp());
        ev.x = p.position().x();
        ev.y = p.position().y();
        ev.touch_id = uint32_t(p.id());
        switch (p.state()) {
        case QEventPoint::Pressed: ev.type = REI_INPUT_TOUCH_DOWN; break;
        case QEventPoint::Updated: ev.type = REI_INPUT_TOUCH_MOVE; break;
        case QEventPoint::Released: ev.type = REI_INPUT_TOUCH_UP; break;
        default: continue;
        }
        m_vt->input(m_view, &ev);
    }
    e->accept();
}

void BrowserView::focusInEvent(QFocusEvent *e)
{
    QQuickPaintedItem::focusInEvent(e);
    if (m_view)
        m_vt->set_focus(m_view, 1);
}

void BrowserView::focusOutEvent(QFocusEvent *e)
{
    QQuickPaintedItem::focusOutEvent(e);
    if (m_view)
        m_vt->set_focus(m_view, 0);
}
