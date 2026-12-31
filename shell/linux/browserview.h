// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QQuickPaintedItem>

extern "C" {
#include <benzaiten/core.h>
}

// One tab's page: owns an REI view, draws its frames and forwards input.
class BrowserView : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QString uri READ uri NOTIFY uriChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY historyChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY historyChanged)
    Q_PROPERTY(PageState pageState READ pageState NOTIFY pageStateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY pageStateChanged)
    Q_PROPERTY(QString failedUri READ failedUri NOTIFY pageStateChanged)
    Q_PROPERTY(QString emphasisPrefix READ emphasisPrefix NOTIFY uriChanged)
    Q_PROPERTY(QString emphasisDomain READ emphasisDomain NOTIFY uriChanged)
    Q_PROPERTY(QString emphasisSuffix READ emphasisSuffix NOTIFY uriChanged)
    Q_PROPERTY(QString host READ host NOTIFY uriChanged)
    Q_PROPERTY(QString searchTemplate MEMBER m_searchTemplate NOTIFY searchTemplateChanged)

public:
    enum PageState { Blank, Loading, Loaded, Failed, TlsError, Crashed, NoEngine };
    Q_ENUM(PageState)

    explicit BrowserView(QQuickItem *parent = nullptr);
    ~BrowserView() override;

    QString uri() const { return m_uri; }
    QString title() const { return m_title; }
    bool loading() const { return m_loading; }
    double progress() const { return m_progress; }
    bool canGoBack() const { return m_canBack; }
    bool canGoForward() const { return m_canForward; }
    PageState pageState() const { return m_state; }
    QString errorText() const { return m_errorText; }
    QString failedUri() const { return m_failedUri; }
    QString emphasisPrefix() const;
    QString emphasisDomain() const;
    QString emphasisSuffix() const;
    QString host() const;

    // Address field: an address goes through the navigation policy first;
    // anything else becomes a search. Returns false if nothing happened.
    Q_INVOKABLE bool openText(const QString &text);
    Q_INVOKABLE bool search(const QString &text);
    // Loads a URI the shell itself chose (start page, Tor Browser link).
    Q_INVOKABLE void loadTrusted(const QString &uri);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void uriChanged();
    void titleChanged();
    void loadingChanged();
    void progressChanged();
    void historyChanged();
    void pageStateChanged();
    void searchTemplateChanged();
    // The navigation policy's outcomes for Tor and I2P addresses.
    void onionRequested(const QString &uri);
    void i2pRequested(const QString &uri);
    void newTabRequested(const QString &uri);

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void touchEvent(QTouchEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    static void cbFrame(void *ud, const rei_frame *frame);
    static void cbUri(void *ud, const char *uri);
    static void cbTitle(void *ud, const char *title);
    static void cbLoad(void *ud, rei_load_event event, const char *uri, int code, const char *text);
    static void cbProgress(void *ud, double fraction);
    static void cbHistory(void *ud, int back, int forward);
    static rei_policy cbPolicy(void *ud, const char *uri, rei_nav_kind kind, rei_nav_cause cause);
    static void cbCrashed(void *ud, rei_crash_reason reason);
    static void cbTlsError(void *ud, const char *uri, uint32_t flags);

    bool routeUserNavigation(const QString &uri);
    void setState(PageState state, const QString &error = QString(), const QString &failed = QString());
    void setLoading(bool loading);
    void sendPointer(rei_input_type type, const QPointF &pos, Qt::MouseButton button, Qt::KeyboardModifiers mods, ulong time);
    void sendKey(rei_input_type type, QKeyEvent *event);

    const rei_engine_vtable *m_vt = nullptr;
    rei_view *m_view = nullptr;
    QImage m_frame;
    QString m_uri, m_title, m_errorText, m_failedUri;
    QString m_searchTemplate = QStringLiteral("https://duckduckgo.com/?q=%s");
    bool m_loading = false, m_canBack = false, m_canForward = false;
    double m_progress = 0;
    PageState m_state = Blank;
    bz_dialog_limiter m_limiter {};
    // The next top-level navigation the shell itself started counts as
    // user-initiated (typed, bookmark, external link).
    QString m_pendingUserUri;
};
