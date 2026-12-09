#include "core/ConPtySession.h"

#include <QMutexLocker>
#include <QThread>

#include <vector>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  ifndef PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
#    define PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE 0x00020016
#  endif
#endif

#ifdef Q_OS_WIN
namespace {

using CreatePseudoConsoleFn = HRESULT(WINAPI *)(COORD, HANDLE, HANDLE, DWORD, HPCON *);
using ResizePseudoConsoleFn = HRESULT(WINAPI *)(HPCON, COORD);
using ClosePseudoConsoleFn = void(WINAPI *)(HPCON);

CreatePseudoConsoleFn createPseudoConsoleFn()
{
    static CreatePseudoConsoleFn function = reinterpret_cast<CreatePseudoConsoleFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreatePseudoConsole"));
    return function;
}

ResizePseudoConsoleFn resizePseudoConsoleFn()
{
    static ResizePseudoConsoleFn function = reinterpret_cast<ResizePseudoConsoleFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "ResizePseudoConsole"));
    return function;
}

ClosePseudoConsoleFn closePseudoConsoleFn()
{
    static ClosePseudoConsoleFn function = reinterpret_cast<ClosePseudoConsoleFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "ClosePseudoConsole"));
    return function;
}

} // namespace
#endif

ConPtySession::ConPtySession(QObject *parent)
    : QObject(parent)
{
}

ConPtySession::~ConPtySession()
{
    stop();
}

bool ConPtySession::start(int cols, int rows, const QString &command,
                          const QString &workingDirectory)
{
#ifdef Q_OS_WIN
    stop();
    FreeConsole();
    SetStdHandle(STD_INPUT_HANDLE, nullptr);
    SetStdHandle(STD_OUTPUT_HANDLE, nullptr);
    SetStdHandle(STD_ERROR_HANDLE, nullptr);

    auto createPseudoConsole = createPseudoConsoleFn();
    if (!createPseudoConsole)
        return false;

    SECURITY_ATTRIBUTES attributes;
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = nullptr;
    attributes.bInheritHandle = FALSE;

    HANDLE inputRead = nullptr;
    HANDLE inputWrite = nullptr;
    HANDLE outputRead = nullptr;
    HANDLE outputWrite = nullptr;
    if (!CreatePipe(&inputRead, &inputWrite, nullptr, 0)
        || !CreatePipe(&outputRead, &outputWrite, nullptr, 0)) {
        if (inputRead) CloseHandle(inputRead);
        if (inputWrite) CloseHandle(inputWrite);
        if (outputRead) CloseHandle(outputRead);
        if (outputWrite) CloseHandle(outputWrite);
        return false;
    }

    HPCON pseudoConsole = nullptr;
    const COORD size = {static_cast<SHORT>(cols), static_cast<SHORT>(rows)};
    const HRESULT createdConsole = createPseudoConsole(size, inputRead, outputWrite, 0,
                                                       &pseudoConsole);
    if (FAILED(createdConsole)) {
        CloseHandle(inputRead);
        CloseHandle(inputWrite);
        CloseHandle(outputRead);
        CloseHandle(outputWrite);
        return false;
    }

    SIZE_T attributeSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeSize);
    auto *attributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
        HeapAlloc(GetProcessHeap(), 0, attributeSize));
    if (!attributeList) {
        CloseHandle(inputRead);
        CloseHandle(inputWrite);
        CloseHandle(outputRead);
        CloseHandle(outputWrite);
        closePseudoConsoleFn()(pseudoConsole);
        return false;
    }
    const BOOL listInitialized =
        InitializeProcThreadAttributeList(attributeList, 1, 0, &attributeSize);
    const BOOL attributeUpdated =
        listInitialized
        && UpdateProcThreadAttribute(attributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                     pseudoConsole, sizeof(pseudoConsole), nullptr, nullptr);

    if (!attributeUpdated) {
        DeleteProcThreadAttributeList(attributeList);
        HeapFree(GetProcessHeap(), 0, attributeList);
        CloseHandle(inputRead);
        CloseHandle(inputWrite);
        CloseHandle(outputRead);
        CloseHandle(outputWrite);
        closePseudoConsoleFn()(pseudoConsole);
        return false;
    }

    std::wstring commandLine = command.toStdWString();
    std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
    mutableCommand.push_back(L'\0');
    const std::wstring workingDirectoryW = workingDirectory.toStdWString();

    STARTUPINFOEXW startupInfo;
    ZeroMemory(&startupInfo, sizeof(startupInfo));
    startupInfo.StartupInfo.cb = sizeof(startupInfo);
    startupInfo.lpAttributeList = attributeList;

    PROCESS_INFORMATION processInfo;
    ZeroMemory(&processInfo, sizeof(processInfo));
    const BOOL created = CreateProcessW(
        nullptr, mutableCommand.data(), nullptr, nullptr, FALSE,
        EXTENDED_STARTUPINFO_PRESENT, nullptr,
        workingDirectoryW.empty() ? nullptr : workingDirectoryW.c_str(),
        &startupInfo.StartupInfo, &processInfo);

    // Keep the pseudoconsole-side handles alive for the lifetime of the session.
    m_ptyInputRead = reinterpret_cast<quintptr>(inputRead);
    m_ptyOutputWrite = reinterpret_cast<quintptr>(outputWrite);

    DeleteProcThreadAttributeList(attributeList);
    HeapFree(GetProcessHeap(), 0, attributeList);

    if (!created) {
        CloseHandle(inputWrite);
        CloseHandle(outputRead);
        closePseudoConsoleFn()(pseudoConsole);
        return false;
    }

    CloseHandle(processInfo.hThread);

    m_hpc = reinterpret_cast<quintptr>(pseudoConsole);
    m_inputWrite = reinterpret_cast<quintptr>(inputWrite);
    m_outputRead = reinterpret_cast<quintptr>(outputRead);
    m_process = reinterpret_cast<quintptr>(processInfo.hProcess);
    m_running = true;

    m_reader = QThread::create([this] {
        char buffer[8192];
        HANDLE output = reinterpret_cast<HANDLE>(m_outputRead);
        while (m_running.load()) {
            DWORD available = 0;
            if (!PeekNamedPipe(output, nullptr, 0, nullptr, &available, nullptr))
                break;
            if (available == 0) {
                QThread::msleep(10);
                continue;
            }
            DWORD read = 0;
            if (!ReadFile(output, buffer, sizeof(buffer), &read, nullptr) || read == 0)
                break;
            emit dataReceived(QByteArray(buffer, int(read)));
        }
        if (m_running.exchange(false))
            emit exited(0);
    });
    m_reader->start();
    return true;
#else
    Q_UNUSED(cols);
    Q_UNUSED(rows);
    Q_UNUSED(command);
    return false;
#endif
}

void ConPtySession::stop()
{
#ifdef Q_OS_WIN
    m_running = false;

    if (m_reader) {
        m_reader->wait(400);
        if (m_reader->isRunning()) {
            if (m_outputRead) {
                CloseHandle(reinterpret_cast<HANDLE>(m_outputRead));
                m_outputRead = 0;
            }
            m_reader->wait(400);
        }
        delete m_reader;
        m_reader = nullptr;
    }

    if (m_process) {
        TerminateProcess(reinterpret_cast<HANDLE>(m_process), 0);
        WaitForSingleObject(reinterpret_cast<HANDLE>(m_process), 500);
        CloseHandle(reinterpret_cast<HANDLE>(m_process));
        m_process = 0;
    }

    if (m_inputWrite) {
        CloseHandle(reinterpret_cast<HANDLE>(m_inputWrite));
        m_inputWrite = 0;
    }
    if (m_outputRead) {
        CloseHandle(reinterpret_cast<HANDLE>(m_outputRead));
        m_outputRead = 0;
    }
    if (m_ptyInputRead) {
        CloseHandle(reinterpret_cast<HANDLE>(m_ptyInputRead));
        m_ptyInputRead = 0;
    }
    if (m_ptyOutputWrite) {
        CloseHandle(reinterpret_cast<HANDLE>(m_ptyOutputWrite));
        m_ptyOutputWrite = 0;
    }
    if (m_hpc) {
        if (auto closePseudoConsole = closePseudoConsoleFn())
            closePseudoConsole(reinterpret_cast<HPCON>(m_hpc));
        m_hpc = 0;
    }
#endif
}

void ConPtySession::write(const QByteArray &data)
{
#ifdef Q_OS_WIN
    if (!m_inputWrite || data.isEmpty())
        return;
    QMutexLocker locker(&m_writeMutex);
    DWORD written = 0;
    WriteFile(reinterpret_cast<HANDLE>(m_inputWrite), data.constData(),
              static_cast<DWORD>(data.size()), &written, nullptr);
#else
    Q_UNUSED(data);
#endif
}

void ConPtySession::resize(int cols, int rows)
{
#ifdef Q_OS_WIN
    if (!m_hpc)
        return;
    if (auto resizePseudoConsole = resizePseudoConsoleFn()) {
        const COORD size = {static_cast<SHORT>(cols), static_cast<SHORT>(rows)};
        resizePseudoConsole(reinterpret_cast<HPCON>(m_hpc), size);
    }
#else
    Q_UNUSED(cols);
    Q_UNUSED(rows);
#endif
}
