/****************************************************************************
** Meta object code from reading C++ file 'WebView2Host.h'
**
** Created by: The Qt Meta Object Compiler version 69 (Qt 6.12.1)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "../../../src/ui/WebView2Host.h"
#include <QtCore/qmetatype.h>

#include <QtCore/qtmochelpers.h>

#include <memory>


#include <QtCore/qxptype_traits.h>
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'WebView2Host.h' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 69
#error "This file was generated using the moc from 6.12.1. It"
#error "cannot be used with the include files from this version of Qt."
#error "(The moc has changed too much.)"
#endif

#ifndef Q_CONSTINIT
#define Q_CONSTINIT
#endif

QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED
QT_WARNING_DISABLE_GCC("-Wuseless-cast")
namespace {
struct qt_meta_tag_ZN12WebView2HostE_t {};
} // unnamed namespace

template <> constexpr inline auto WebView2Host::qt_create_metaobjectdata<qt_meta_tag_ZN12WebView2HostE_t>()
{
    namespace QMC = QtMocConstants;
    QtMocHelpers::StringRefStorage qt_stringData {
        "WebView2Host",
        "ready",
        "",
        "urlChanged",
        "QUrl",
        "url",
        "titleChanged",
        "title",
        "loadingChanged",
        "loading",
        "errorOccurred",
        "message",
        "newWindowRequested",
        "webMessageReceived",
        "json",
        "pdfExportFinished",
        "success",
        "path",
        "error",
        "findRequested",
        "bookmarkRequested",
        "downloadStarted",
        "id",
        "fileName",
        "totalBytes",
        "downloadProgress",
        "receivedBytes",
        "downloadFinished",
        "filePath",
        "cancelled",
        "zoomChanged",
        "factor"
    };

    QtMocHelpers::UintData qt_methods {
        // Signal 'ready'
        QtMocHelpers::SignalData<void()>(1, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'urlChanged'
        QtMocHelpers::SignalData<void(const QUrl &)>(3, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 4, 5 },
        }}),
        // Signal 'titleChanged'
        QtMocHelpers::SignalData<void(const QString &)>(6, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 7 },
        }}),
        // Signal 'loadingChanged'
        QtMocHelpers::SignalData<void(bool)>(8, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Bool, 9 },
        }}),
        // Signal 'errorOccurred'
        QtMocHelpers::SignalData<void(const QString &)>(10, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 11 },
        }}),
        // Signal 'newWindowRequested'
        QtMocHelpers::SignalData<void(const QUrl &)>(12, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 4, 5 },
        }}),
        // Signal 'webMessageReceived'
        QtMocHelpers::SignalData<void(const QString &)>(13, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::QString, 14 },
        }}),
        // Signal 'pdfExportFinished'
        QtMocHelpers::SignalData<void(bool, const QString &, const QString &)>(15, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Bool, 16 }, { QMetaType::QString, 17 }, { QMetaType::QString, 18 },
        }}),
        // Signal 'findRequested'
        QtMocHelpers::SignalData<void()>(19, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'bookmarkRequested'
        QtMocHelpers::SignalData<void()>(20, 2, QMC::AccessPublic, QMetaType::Void),
        // Signal 'downloadStarted'
        QtMocHelpers::SignalData<void(int, const QString &, qint64)>(21, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 22 }, { QMetaType::QString, 23 }, { QMetaType::LongLong, 24 },
        }}),
        // Signal 'downloadProgress'
        QtMocHelpers::SignalData<void(int, qint64, qint64)>(25, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 22 }, { QMetaType::LongLong, 26 }, { QMetaType::LongLong, 24 },
        }}),
        // Signal 'downloadFinished'
        QtMocHelpers::SignalData<void(int, const QString &, bool, bool)>(27, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 22 }, { QMetaType::QString, 28 }, { QMetaType::Bool, 16 }, { QMetaType::Bool, 29 },
        }}),
        // Signal 'zoomChanged'
        QtMocHelpers::SignalData<void(double)>(30, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Double, 31 },
        }}),
    };
    QtMocHelpers::UintData qt_properties {
    };
    QtMocHelpers::UintData qt_enums {
    };
    return QtMocHelpers::metaObjectData<WebView2Host, qt_meta_tag_ZN12WebView2HostE_t>(QMC::MetaObjectFlag{}, qt_stringData,
            qt_methods, qt_properties, qt_enums);
}
Q_CONSTINIT const QMetaObject WebView2Host::staticMetaObject = { {
    QMetaObject::SuperData::link<QWidget::staticMetaObject>(),
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN12WebView2HostE_t>.stringdata,
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN12WebView2HostE_t>.data,
    qt_static_metacall,
    nullptr,
    qt_staticMetaObjectRelocatingContent<qt_meta_tag_ZN12WebView2HostE_t>.metaTypes,
    nullptr
} };

void WebView2Host::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    auto *_t = static_cast<WebView2Host *>(_o);
    if (_c == QMetaObject::InvokeMetaMethod) {
        switch (_id) {
        case 0: _t->ready(); break;
        case 1: _t->urlChanged((*reinterpret_cast<std::add_pointer_t<QUrl>>(_a[1]))); break;
        case 2: _t->titleChanged((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1]))); break;
        case 3: _t->loadingChanged((*reinterpret_cast<std::add_pointer_t<bool>>(_a[1]))); break;
        case 4: _t->errorOccurred((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1]))); break;
        case 5: _t->newWindowRequested((*reinterpret_cast<std::add_pointer_t<QUrl>>(_a[1]))); break;
        case 6: _t->webMessageReceived((*reinterpret_cast<std::add_pointer_t<QString>>(_a[1]))); break;
        case 7: _t->pdfExportFinished((*reinterpret_cast<std::add_pointer_t<bool>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[3]))); break;
        case 8: _t->findRequested(); break;
        case 9: _t->bookmarkRequested(); break;
        case 10: _t->downloadStarted((*reinterpret_cast<std::add_pointer_t<int>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<qint64>>(_a[3]))); break;
        case 11: _t->downloadProgress((*reinterpret_cast<std::add_pointer_t<int>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<qint64>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<qint64>>(_a[3]))); break;
        case 12: _t->downloadFinished((*reinterpret_cast<std::add_pointer_t<int>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<QString>>(_a[2])),(*reinterpret_cast<std::add_pointer_t<bool>>(_a[3])),(*reinterpret_cast<std::add_pointer_t<bool>>(_a[4]))); break;
        case 13: _t->zoomChanged((*reinterpret_cast<std::add_pointer_t<double>>(_a[1]))); break;
        default: ;
        }
    }
    if (_c == QMetaObject::IndexOfMethod) {
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)()>(_a, &WebView2Host::ready, 0))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(const QUrl & )>(_a, &WebView2Host::urlChanged, 1))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(const QString & )>(_a, &WebView2Host::titleChanged, 2))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(bool )>(_a, &WebView2Host::loadingChanged, 3))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(const QString & )>(_a, &WebView2Host::errorOccurred, 4))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(const QUrl & )>(_a, &WebView2Host::newWindowRequested, 5))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(const QString & )>(_a, &WebView2Host::webMessageReceived, 6))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(bool , const QString & , const QString & )>(_a, &WebView2Host::pdfExportFinished, 7))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)()>(_a, &WebView2Host::findRequested, 8))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)()>(_a, &WebView2Host::bookmarkRequested, 9))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(int , const QString & , qint64 )>(_a, &WebView2Host::downloadStarted, 10))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(int , qint64 , qint64 )>(_a, &WebView2Host::downloadProgress, 11))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(int , const QString & , bool , bool )>(_a, &WebView2Host::downloadFinished, 12))
            return;
        if (QtMocHelpers::indexOfMethod<void (WebView2Host::*)(double )>(_a, &WebView2Host::zoomChanged, 13))
            return;
    }
}

const QMetaObject *WebView2Host::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *WebView2Host::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_staticMetaObjectStaticContent<qt_meta_tag_ZN12WebView2HostE_t>.strings))
        return static_cast<void*>(this);
    return QWidget::qt_metacast(_clname);
}

int WebView2Host::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QWidget::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 14)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 14;
    }
    if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 14)
            *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType();
        _id -= 14;
    }
    return _id;
}

// SIGNAL 0
void WebView2Host::ready()
{
    QMetaObject::activate(this, &staticMetaObject, 0, nullptr);
}

// SIGNAL 1
void WebView2Host::urlChanged(const QUrl & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 1, nullptr, _t1);
}

// SIGNAL 2
void WebView2Host::titleChanged(const QString & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 2, nullptr, _t1);
}

// SIGNAL 3
void WebView2Host::loadingChanged(bool _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 3, nullptr, _t1);
}

// SIGNAL 4
void WebView2Host::errorOccurred(const QString & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 4, nullptr, _t1);
}

// SIGNAL 5
void WebView2Host::newWindowRequested(const QUrl & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 5, nullptr, _t1);
}

// SIGNAL 6
void WebView2Host::webMessageReceived(const QString & _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 6, nullptr, _t1);
}

// SIGNAL 7
void WebView2Host::pdfExportFinished(bool _t1, const QString & _t2, const QString & _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 7, nullptr, _t1, _t2, _t3);
}

// SIGNAL 8
void WebView2Host::findRequested()
{
    QMetaObject::activate(this, &staticMetaObject, 8, nullptr);
}

// SIGNAL 9
void WebView2Host::bookmarkRequested()
{
    QMetaObject::activate(this, &staticMetaObject, 9, nullptr);
}

// SIGNAL 10
void WebView2Host::downloadStarted(int _t1, const QString & _t2, qint64 _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 10, nullptr, _t1, _t2, _t3);
}

// SIGNAL 11
void WebView2Host::downloadProgress(int _t1, qint64 _t2, qint64 _t3)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 11, nullptr, _t1, _t2, _t3);
}

// SIGNAL 12
void WebView2Host::downloadFinished(int _t1, const QString & _t2, bool _t3, bool _t4)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 12, nullptr, _t1, _t2, _t3, _t4);
}

// SIGNAL 13
void WebView2Host::zoomChanged(double _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 13, nullptr, _t1);
}
QT_WARNING_POP
