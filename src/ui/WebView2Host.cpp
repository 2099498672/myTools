#include "ui/WebView2Host.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QList>
#include <QPainter>
#include <QPointer>
#include <QResizeEvent>
#include <QStandardPaths>
#include <QUrl>

#include <atomic>
#include <string>

#ifndef NOMINMAX
#  define NOMINMAX
#endif

#include <windows.h>
#include <WebView2.h>

namespace {

using CreateEnvironmentFn = HRESULT(STDMETHODCALLTYPE *)(
    PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);

CreateEnvironmentFn createEnvironmentFunction()
{
    static HMODULE module = LoadLibraryW(L"WebView2Loader.dll");
    if (!module)
        return nullptr;
    return reinterpret_cast<CreateEnvironmentFn>(
        GetProcAddress(module, "CreateCoreWebView2EnvironmentWithOptions"));
}

ICoreWebView2Environment *g_environment = nullptr;
bool g_environmentCreating = false;
bool g_comInitialized = false;
QList<QPointer<WebView2Host>> g_pendingHosts;

template <typename Derived, typename Interface>
class ComBase : public Interface {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **object) override
    {
        if (!object)
            return E_POINTER;
        *object = static_cast<Derived *>(this);
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG value = --m_ref;
        if (value == 0)
            delete this;
        return value;
    }

private:
    std::atomic<ULONG> m_ref{1};
};

class EnvironmentHandler
    : public ComBase<EnvironmentHandler,
                     ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> {
public:
    EnvironmentHandler() = default;

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result,
                                     ICoreWebView2Environment *environment) override
    {
        g_environmentCreating = false;
        if (SUCCEEDED(result) && environment) {
            g_environment = environment;
            g_environment->AddRef();
        }

        const QList<QPointer<WebView2Host>> pending = g_pendingHosts;
        g_pendingHosts.clear();
        for (const QPointer<WebView2Host> &host : pending) {
            if (host)
                host->onEnvironmentCreated(result, environment);
        }
        return S_OK;
    }
};

class ControllerHandler
    : public ComBase<ControllerHandler,
                     ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> {
public:
    explicit ControllerHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result,
                                     ICoreWebView2Controller *controller) override
    {
        if (m_host)
            m_host->onControllerCreated(result, controller);
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class SourceChangedHandler
    : public ComBase<SourceChangedHandler, ICoreWebView2SourceChangedEventHandler> {
public:
    explicit SourceChangedHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *,
                                     ICoreWebView2SourceChangedEventArgs *) override
    {
        if (m_host)
            m_host->refreshSource();
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class TitleChangedHandler
    : public ComBase<TitleChangedHandler,
                     ICoreWebView2DocumentTitleChangedEventHandler> {
public:
    explicit TitleChangedHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *, IUnknown *) override
    {
        if (m_host)
            m_host->refreshTitle();
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class PrintToPdfHandler
    : public ComBase<PrintToPdfHandler, ICoreWebView2PrintToPdfCompletedHandler> {
public:
    PrintToPdfHandler(WebView2Host *host, const QString &path)
        : m_host(host)
        , m_path(path)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, BOOL success) override
    {
        if (m_host) {
            const bool ok = SUCCEEDED(result) && success;
            const QString error = ok
                ? QString()
                : QStringLiteral("PDF 导出失败（0x%1）")
                      .arg(quint32(result), 8, 16, QLatin1Char('0'));
            m_host->reportPdfExport(ok, m_path, error);
        }
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
    QString m_path;
};

class WebMessageReceivedHandler
    : public ComBase<WebMessageReceivedHandler,
                     ICoreWebView2WebMessageReceivedEventHandler> {
public:
    explicit WebMessageReceivedHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(
        ICoreWebView2 *,
        ICoreWebView2WebMessageReceivedEventArgs *args) override
    {
        if (!m_host)
            return S_OK;
        LPWSTR json = nullptr;
        if (SUCCEEDED(args->get_WebMessageAsJson(&json)) && json) {
            m_host->handleWebMessage(QString::fromWCharArray(json));
            CoTaskMemFree(json);
        }
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class NavigationStartingHandler
    : public ComBase<NavigationStartingHandler,
                     ICoreWebView2NavigationStartingEventHandler> {
public:
    explicit NavigationStartingHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *,
                                     ICoreWebView2NavigationStartingEventArgs *) override
    {
        if (m_host)
            m_host->setLoading(true);
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class NavigationCompletedHandler
    : public ComBase<NavigationCompletedHandler,
                     ICoreWebView2NavigationCompletedEventHandler> {
public:
    explicit NavigationCompletedHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *,
                                     ICoreWebView2NavigationCompletedEventArgs *) override
    {
        if (m_host)
            m_host->setLoading(false);
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class NewWindowHandler
    : public ComBase<NewWindowHandler, ICoreWebView2NewWindowRequestedEventHandler> {
public:
    explicit NewWindowHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *,
                                     ICoreWebView2NewWindowRequestedEventArgs *args) override
    {
        args->put_Handled(TRUE);
        LPWSTR uri = nullptr;
        if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
            const QUrl url(QString::fromWCharArray(uri));
            CoTaskMemFree(uri);
            if (m_host)
                emit m_host->newWindowRequested(url);
        }
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class AcceleratorHandler
    : public ComBase<AcceleratorHandler,
                     ICoreWebView2AcceleratorKeyPressedEventHandler> {
public:
    explicit AcceleratorHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(
        ICoreWebView2Controller *,
        ICoreWebView2AcceleratorKeyPressedEventArgs *args) override
    {
        COREWEBVIEW2_KEY_EVENT_KIND kind;
        args->get_KeyEventKind(&kind);
        if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN
            && kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) {
            return S_OK;
        }

        if (m_host && !m_host->interceptsShortcuts())
            return S_OK;

        UINT key = 0;
        args->get_VirtualKey(&key);
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (control && key == 'D') {
            args->put_Handled(TRUE);
            if (m_host)
                emit m_host->bookmarkRequested();
        } else if (control && key == 'F') {
            args->put_Handled(TRUE);
            if (m_host)
                emit m_host->findRequested();
        } else if (control && (key == VK_OEM_PLUS || key == VK_ADD || key == '=')) {
            args->put_Handled(TRUE);
            if (m_host)
                m_host->zoomIn();
        } else if (control && (key == VK_OEM_MINUS || key == VK_SUBTRACT || key == '-')) {
            args->put_Handled(TRUE);
            if (m_host)
                m_host->zoomOut();
        } else if (control && key == '0') {
            args->put_Handled(TRUE);
            if (m_host)
                m_host->resetZoom();
        }
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

QString downloadPath(ICoreWebView2DownloadOperation *operation)
{
    if (!operation)
        return {};
    LPWSTR resultPath = nullptr;
    QString result;
    if (SUCCEEDED(operation->get_ResultFilePath(&resultPath)) && resultPath) {
        result = QString::fromWCharArray(resultPath);
        CoTaskMemFree(resultPath);
    }
    if (result.isEmpty()) {
        LPWSTR uri = nullptr;
        if (SUCCEEDED(operation->get_Uri(&uri)) && uri) {
            result = QUrl(QString::fromWCharArray(uri)).fileName();
            CoTaskMemFree(uri);
        }
    }
    return result;
}

class DownloadStartingHandler
    : public ComBase<DownloadStartingHandler,
                     ICoreWebView2DownloadStartingEventHandler> {
public:
    explicit DownloadStartingHandler(WebView2Host *host)
        : m_host(host)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(
        ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) override
    {
        ICoreWebView2DownloadOperation *operation = nullptr;
        if (SUCCEEDED(args->get_DownloadOperation(&operation)) && operation) {
            if (m_host)
                m_host->attachDownload(operation);
            operation->Release();
        }
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
};

class DownloadBytesHandler
    : public ComBase<DownloadBytesHandler,
                     ICoreWebView2BytesReceivedChangedEventHandler> {
public:
    DownloadBytesHandler(WebView2Host *host, int id)
        : m_host(host)
        , m_id(id)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2DownloadOperation *operation,
                                     IUnknown *) override
    {
        INT64 received = 0;
        INT64 total = 0;
        operation->get_BytesReceived(&received);
        operation->get_TotalBytesToReceive(&total);
        if (m_host)
            m_host->reportDownloadProgress(m_id,
                                           static_cast<qint64>(received),
                                           static_cast<qint64>(total));
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
    int m_id = 0;
};

class DownloadStateHandler
    : public ComBase<DownloadStateHandler,
                     ICoreWebView2StateChangedEventHandler> {
public:
    DownloadStateHandler(WebView2Host *host, int id)
        : m_host(host)
        , m_id(id)
    {
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2DownloadOperation *operation,
                                     IUnknown *) override
    {
        COREWEBVIEW2_DOWNLOAD_STATE state;
        if (FAILED(operation->get_State(&state)))
            return S_OK;
        if (state == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED
            || state == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED) {
            if (m_host)
                m_host->reportDownloadFinished(
                    m_id,
                    downloadPath(operation),
                    state == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED);
        }
        return S_OK;
    }

private:
    QPointer<WebView2Host> m_host;
    int m_id = 0;
};

} // namespace

WebView2Host::WebView2Host(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("WebView2Host"));
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_StyledBackground, true);
    setFocusPolicy(Qt::StrongFocus);
}

WebView2Host::~WebView2Host()
{
    g_pendingHosts.removeAll(this);
    for (ICoreWebView2DownloadOperation *operation : m_downloads)
        operation->Release();
    m_downloads.clear();
    m_cancelledDownloads.clear();
    if (m_controller)
        m_controller->Close();
    if (m_webview)
        m_webview->Release();
    if (m_controller)
        m_controller->Release();
}

void WebView2Host::initialize(const QUrl &initialUrl)
{
    if (m_controller || m_initializing)
        return;

    m_initializing = true;
    m_pendingUrl = initialUrl;
    winId();

    if (!g_comInitialized) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        g_comInitialized = true;
    }

    if (!createEnvironmentFunction()) {
        m_initializing = false;
        emit errorOccurred(QStringLiteral("找不到 WebView2Loader.dll"));
        return;
    }

    if (g_environment) {
        onEnvironmentCreated(S_OK, g_environment);
        return;
    }

    g_pendingHosts.append(this);
    if (g_environmentCreating)
        return;
    g_environmentCreating = true;

    QString userData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    userData += QStringLiteral("/WebView2");
    QDir().mkpath(userData);
    const std::wstring folder = userData.toStdWString();

    const HRESULT result = createEnvironmentFunction()(
        nullptr, folder.c_str(), nullptr, new EnvironmentHandler());
    if (FAILED(result)) {
        g_environmentCreating = false;
        const QList<QPointer<WebView2Host>> pending = g_pendingHosts;
        g_pendingHosts.clear();
        for (const QPointer<WebView2Host> &host : pending) {
            if (host)
                host->onEnvironmentCreated(result, nullptr);
        }
    }
}

void WebView2Host::onEnvironmentCreated(long result, ICoreWebView2Environment *environment)
{
    if (FAILED(result) || !environment) {
        m_initializing = false;
        emit errorOccurred(QStringLiteral("WebView2 环境初始化失败"));
        return;
    }

    const HRESULT createResult = environment->CreateCoreWebView2Controller(
        reinterpret_cast<HWND>(winId()), new ControllerHandler(this));
    if (FAILED(createResult)) {
        m_initializing = false;
        emit errorOccurred(QStringLiteral("无法创建 WebView2 控制器"));
    }
}

void WebView2Host::onControllerCreated(long result, ICoreWebView2Controller *controller)
{
    m_initializing = false;
    if (FAILED(result) || !controller) {
        emit errorOccurred(QStringLiteral("WebView2 控制器初始化失败"));
        return;
    }

    m_controller = controller;
    m_controller->AddRef();
    m_controller->put_IsVisible(TRUE);

    if (ICoreWebView2Controller4 *controller4 = nullptr;
        SUCCEEDED(m_controller->QueryInterface(
            IID_ICoreWebView2Controller4, reinterpret_cast<void **>(&controller4)))
        && controller4) {
        controller4->put_AllowExternalDrop(m_allowExternalDrop ? TRUE : FALSE);
        controller4->Release();
    }

    if (m_hasBackgroundColor) {
        ICoreWebView2Controller2 *controller2 = nullptr;
        if (SUCCEEDED(m_controller->QueryInterface(
                IID_ICoreWebView2Controller2, reinterpret_cast<void **>(&controller2)))
            && controller2) {
            COREWEBVIEW2_COLOR background{};
            background.A = m_backgroundColor.alpha();
            background.R = m_backgroundColor.red();
            background.G = m_backgroundColor.green();
            background.B = m_backgroundColor.blue();
            controller2->put_DefaultBackgroundColor(background);
            controller2->Release();
        }
    }

    if (FAILED(m_controller->get_CoreWebView2(&m_webview)) || !m_webview) {
        emit errorOccurred(QStringLiteral("无法获取 WebView2 页面"));
        return;
    }

    updateBounds();

    EventRegistrationToken token;
    auto *sourceHandler = new SourceChangedHandler(this);
    m_webview->add_SourceChanged(sourceHandler, &token);
    sourceHandler->Release();

    auto *titleHandler = new TitleChangedHandler(this);
    m_webview->add_DocumentTitleChanged(titleHandler, &token);
    titleHandler->Release();

    auto *startingHandler = new NavigationStartingHandler(this);
    m_webview->add_NavigationStarting(startingHandler, &token);
    startingHandler->Release();

    auto *completedHandler = new NavigationCompletedHandler(this);
    m_webview->add_NavigationCompleted(completedHandler, &token);
    completedHandler->Release();

    auto *newWindowHandler = new NewWindowHandler(this);
    m_webview->add_NewWindowRequested(newWindowHandler, &token);
    newWindowHandler->Release();

    auto *messageHandler = new WebMessageReceivedHandler(this);
    m_webview->add_WebMessageReceived(messageHandler, &token);
    messageHandler->Release();

    auto *acceleratorHandler = new AcceleratorHandler(this);
    m_controller->add_AcceleratorKeyPressed(acceleratorHandler, &token);
    acceleratorHandler->Release();

    ICoreWebView2_4 *downloadWebView = nullptr;
    if (SUCCEEDED(m_webview->QueryInterface(IID_ICoreWebView2_4,
                                            reinterpret_cast<void **>(&downloadWebView)))
        && downloadWebView) {
        auto *downloadHandler = new DownloadStartingHandler(this);
        downloadWebView->add_DownloadStarting(downloadHandler, &token);
        downloadHandler->Release();
        downloadWebView->Release();
    }

    if (m_pendingUrl.isValid())
        navigate(m_pendingUrl);

    emit ready();
}

void WebView2Host::navigate(const QUrl &url)
{
    m_pendingUrl = url;
    if (!m_webview)
        return;

    const std::wstring address = url.toString().toStdWString();
    m_webview->Navigate(address.c_str());
}

void WebView2Host::setBackgroundColor(const QColor &color)
{
    m_backgroundColor = color;
    m_hasBackgroundColor = color.isValid();
}

void WebView2Host::executeScript(const QString &script)
{
    if (!m_webview)
        return;

    const std::wstring code = script.toStdWString();
    m_webview->ExecuteScript(code.c_str(), nullptr);
}

void WebView2Host::goBack()
{
    if (m_webview)
        m_webview->GoBack();
}

void WebView2Host::goForward()
{
    if (m_webview)
        m_webview->GoForward();
}

void WebView2Host::reload()
{
    if (m_webview)
        m_webview->Reload();
}

void WebView2Host::printToPdf(const QString &path)
{
    if (!m_webview) {
        emit pdfExportFinished(false, path, QStringLiteral("预览尚未就绪"));
        return;
    }

    ICoreWebView2_7 *webview7 = nullptr;
    if (FAILED(m_webview->QueryInterface(IID_ICoreWebView2_7,
                                         reinterpret_cast<void **>(&webview7)))
        || !webview7) {
        emit pdfExportFinished(false, path, QStringLiteral("当前 WebView2 不支持 PDF 导出"));
        return;
    }

    ICoreWebView2PrintSettings *settings = nullptr;
    if (g_environment) {
        ICoreWebView2Environment6 *environment6 = nullptr;
        if (SUCCEEDED(g_environment->QueryInterface(
                IID_ICoreWebView2Environment6,
                reinterpret_cast<void **>(&environment6)))
            && environment6) {
            environment6->CreatePrintSettings(&settings);
            environment6->Release();
        }
    }
    if (settings) {
        settings->put_Orientation(COREWEBVIEW2_PRINT_ORIENTATION_PORTRAIT);
        settings->put_ShouldPrintBackgrounds(TRUE);
        settings->put_ShouldPrintHeaderAndFooter(FALSE);
        settings->put_MarginTop(0.4);
        settings->put_MarginBottom(0.4);
        settings->put_MarginLeft(0.4);
        settings->put_MarginRight(0.4);
    }

    auto *handler = new PrintToPdfHandler(this, path);
    const std::wstring file = path.toStdWString();
    const HRESULT result = webview7->PrintToPdf(file.c_str(), settings, handler);
    handler->Release();
    if (settings)
        settings->Release();
    webview7->Release();

    if (FAILED(result))
        emit pdfExportFinished(false, path, QStringLiteral("无法开始 PDF 导出"));
}

bool WebView2Host::showPrintUi(QString *error)
{
    if (!m_webview) {
        if (error)
            *error = QStringLiteral("预览尚未就绪");
        return false;
    }

    ICoreWebView2_16 *webview16 = nullptr;
    if (FAILED(m_webview->QueryInterface(IID_ICoreWebView2_16,
                                         reinterpret_cast<void **>(&webview16)))
        || !webview16) {
        if (error)
            *error = QStringLiteral("当前 WebView2 不支持打印");
        return false;
    }

    const HRESULT result =
        webview16->ShowPrintUI(COREWEBVIEW2_PRINT_DIALOG_KIND_SYSTEM);
    webview16->Release();
    if (FAILED(result)) {
        if (error)
            *error = QStringLiteral("无法打开打印对话框");
        return false;
    }
    return true;
}

void WebView2Host::reportPdfExport(bool success, const QString &path,
                                   const QString &error)
{
    emit pdfExportFinished(success, path, error);
}

void WebView2Host::findText(const QString &text, bool forward)
{
    if (!m_webview)
        return;

    QJsonArray arguments;
    arguments.append(text);
    arguments.append(forward);
    const QString json = QString::fromUtf8(
        QJsonDocument(arguments).toJson(QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(function(a){var t=a[0],f=a[1];"
        "if(!t){window.getSelection().removeAllRanges();return;}"
        "window.find(t,false,!f,true);})(%1);").arg(json);

    const std::wstring source = script.toStdWString();
    m_webview->ExecuteScript(source.c_str(), nullptr);
}

void WebView2Host::zoomIn()
{
    setZoom(m_zoom + 0.1);
}

void WebView2Host::zoomOut()
{
    setZoom(m_zoom - 0.1);
}

void WebView2Host::resetZoom()
{
    setZoom(1.0);
}

void WebView2Host::setInterceptShortcuts(bool intercept)
{
    m_interceptShortcuts = intercept;
}

void WebView2Host::setAllowExternalDrop(bool allow)
{
    m_allowExternalDrop = allow;
    if (!m_controller)
        return;
    ICoreWebView2Controller4 *controller4 = nullptr;
    if (SUCCEEDED(m_controller->QueryInterface(
            IID_ICoreWebView2Controller4, reinterpret_cast<void **>(&controller4)))
        && controller4) {
        controller4->put_AllowExternalDrop(allow ? TRUE : FALSE);
        controller4->Release();
    }
}

void WebView2Host::setZoom(double factor)
{
    const double clamped = qBound(0.25, qRound(factor * 100.0) / 100.0, 5.0);
    if (qFuzzyCompare(clamped, m_zoom))
        return;
    m_zoom = clamped;
    if (m_controller)
        m_controller->put_ZoomFactor(m_zoom);
    emit zoomChanged(m_zoom);
}

void WebView2Host::attachDownload(ICoreWebView2DownloadOperation *operation)
{
    if (!operation)
        return;

    const int id = m_nextDownloadId++;
    m_downloads.insert(id, operation);
    operation->AddRef();

    qint64 total = 0;
    INT64 totalBytes = 0;
    operation->get_TotalBytesToReceive(&totalBytes);
    total = static_cast<qint64>(totalBytes);
    const QString path = downloadPath(operation);
    emit downloadStarted(id,
                         QFileInfo(path).fileName().isEmpty() ? path
                                                              : QFileInfo(path).fileName(),
                         total);

    EventRegistrationToken token;
    auto *bytesHandler = new DownloadBytesHandler(this, id);
    operation->add_BytesReceivedChanged(bytesHandler, &token);
    bytesHandler->Release();

    auto *stateHandler = new DownloadStateHandler(this, id);
    operation->add_StateChanged(stateHandler, &token);
    stateHandler->Release();
}

void WebView2Host::cancelDownload(int id)
{
    const auto it = m_downloads.find(id);
    if (it == m_downloads.end())
        return;
    m_cancelledDownloads.insert(id);
    (*it)->Cancel();
}

void WebView2Host::reportDownloadProgress(int id, qint64 received, qint64 total)
{
    if (!m_downloads.contains(id))
        return;
    emit downloadProgress(id, received, total);
}

void WebView2Host::reportDownloadFinished(int id, const QString &path, bool success)
{
    ICoreWebView2DownloadOperation *operation = m_downloads.take(id);
    if (!operation)
        return;
    operation->Release();
    const bool cancelled = m_cancelledDownloads.remove(id);
    emit downloadFinished(id, path, success, cancelled);
}

void WebView2Host::refreshSource()
{
    if (!m_webview)
        return;
    LPWSTR source = nullptr;
    if (SUCCEEDED(m_webview->get_Source(&source)) && source) {
        m_source = QString::fromWCharArray(source);
        CoTaskMemFree(source);
        emit urlChanged(QUrl(m_source));
    }
}

void WebView2Host::refreshTitle()
{
    if (!m_webview)
        return;
    LPWSTR title = nullptr;
    if (SUCCEEDED(m_webview->get_DocumentTitle(&title)) && title) {
        m_title = QString::fromWCharArray(title);
        CoTaskMemFree(title);
        emit titleChanged(m_title);
    }
}

void WebView2Host::setLoading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged(loading);
    if (!loading) {
        refreshSource();
        refreshTitle();
    }
}

void WebView2Host::handleWebMessage(const QString &json)
{
    emit webMessageReceived(json);
}

void WebView2Host::updateBounds()
{
    if (!m_controller)
        return;
    RECT rect;
    GetClientRect(reinterpret_cast<HWND>(winId()), &rect);
    m_controller->put_Bounds(rect);
}

void WebView2Host::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), m_hasBackgroundColor ? m_backgroundColor
                                                  : QColor(Qt::white));
}

void WebView2Host::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateBounds();
}
