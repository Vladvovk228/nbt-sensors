// Что плагин берёт у iDrive: классы bmw:: из libCoreFramework.A.so и libAppFramework.A.so (NBT, x86).
// Описание интерфейса восстановлено авторами nbt-aacp и nbt-drivestats и проверено ими в машинах; здесь только нужное.
#ifndef NBTS_HMI_HPP
#define NBTS_HMI_HPP

#include <stddef.h>
#include <stdint.h>

namespace bmw {

class IDispatcher;
class Bundle;

template <class T> class BasicString {   // одно поле: указатель на текст
public:
    BasicString(const T*);
    BasicString(const BasicString&);
    ~BasicString();
private:
    T* data_;
};
class BufferStream {
public:
    ~BufferStream();
private:
    uint32_t storage_[6];
};
class Image {   // копирует переданный PNG к себе
public:
    Image(const unsigned char*, unsigned);
private:
    BasicString<char> filename_;
    BufferStream stream_;
    bool loaded_;
};
class Runnable {
public:
    virtual ~Runnable() {}
    virtual void run() = 0;
};
class Parcel {
public:
    bool readBool(bool&) const;
private:
    uint32_t storage_[5];
};
template <class R, class A1, class A2, class A3, class A4> struct Delegate {
    void* object;   // не ноль, иначе iDrive вызов пропустит
    R (*stub)(void*, A1);
};
typedef Delegate<bool, const Parcel&, void, void, void> ActionDelegate;
typedef Delegate<bool, const BasicString<unsigned short>&, void, void, void> CdsDelegate;

class PluginApp {
public:
    PluginApp(IDispatcher&, BasicString<char>, const Bundle&, const Bundle&);
    ~PluginApp();
    bool start();
    void stop();
    void post(Runnable*, unsigned delayMs);
    void addHandler(unsigned action, const ActionDelegate&);
    void addHandler(unsigned state, unsigned event, const ActionDelegate&);
    void updateModel(unsigned model, const Image&);
    void cdsAddPropertyChangedEventHandler(BasicString<char>&, unsigned, const CdsDelegate&);
    void cdsRemovePropertyChangedEventHandler(BasicString<char>&);
private:
    uint32_t opaque_[1024];
};

typedef char SizeOfImage[sizeof(Image) == 32 ? 1 : -1];
typedef char SizeOfString[sizeof(BasicString<char>) == 4 ? 1 : -1];

}   // namespace bmw

struct PluginAppInfo {   // этот символ ищет iDrive
    uint16_t major, minor;
    const char *name, *vendor;
    bmw::PluginApp* (*create)(bmw::IDispatcher&, const char*, const bmw::Bundle&, const bmw::Bundle&);
    void (*destroy)(bmw::PluginApp*);
};
typedef char SizeOfInfo[sizeof(PluginAppInfo) == 20 ? 1 : -1];

#endif
